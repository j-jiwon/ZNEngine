#ifdef _WIN32
#include <Windows.h>
#include <objbase.h>
#include <iostream>
#include "ApplicationContext.h"
#include "ZNFramework/Application/Platform/ApplicationPlatform.h"
#include "ZNFramework.h"
#include "ZNFramework/UI/Platform/Win32_DX12/ImGuiLayer.h"
#include "ZNFramework/UI/GBufferPreview.h"
#include "ZNFramework/Core/ZNLog.h"
#include "imgui.h"
#include "ZNFramework/Graphics/Platform/GraphicsAPI.h"
#include "ZNFramework/Graphics/Platform/Direct3D12/CommandQueue.h"
#include "ZNFramework/Graphics/Platform/Direct3D12/GraphicsDevice.h"
#include "ZNFramework/Graphics/Platform/Direct3D12/SwapChain.h"
#include "ZNFramework/Scene/ZNFrameDrawer.h"
#include "ZNFramework/Scene/ZNScene.h"
#include "ZNFramework/Scene/ZNGameObject.h"
#include "ZNFramework/Scene/ZNCamera.h"
#include "ZNFramework/Math/ZNMatrix4.h"

using namespace ZNFramework;
using namespace ZNFramework::Platform::Direct3D;
using namespace std;

ZNApplicationContext* ZNFramework::CreateContext()
{
	return new ApplicationContext();
}

ApplicationContext::ApplicationContext()
{
	// Images are read with WIC, which is COM. Without this it only works for as long as a thread of
	// somebody else (a driver, for instance) happens to keep COM alive, and loading then fails now and
	// then. Never undone: DirectXTex keeps its WIC factory until the process ends.
	ThrowIfFailed(::CoInitializeEx(nullptr, COINIT_MULTITHREADED));
}

ApplicationContext::~ApplicationContext()
{
	if (imguiLayer)
	{
		imguiLayer->Shutdown();
		delete imguiLayer;
		imguiLayer = nullptr;
	}
}

int ApplicationContext::MessageLoop()
{
    MSG msg = {};
    timer = new ZNTimer();
    timer->Reset();

    // Main message loop
    while (true)
    {
        // Process all pending messages
        if (PeekMessage(&msg, NULL, 0, 0, PM_REMOVE))
        {
            if (msg.message == WM_QUIT)
                break;

            TranslateMessage(&msg);
            DispatchMessage(&msg);
        }
        else
        {
            // Skip rendering while minimized: nothing is visible and the swap chain has no
            // valid surface to present to. Keep the loop spinning (lightly) so we resume as
            // soon as the window is restored, and reset the timer so the first live frame
            // after restore doesn't see a huge accumulated deltaTime.
            ZNWindow* win = ZNWindowContext::GetInstance().GetWindow();
            if (win && win->IsMinimized())
            {
                timer->Reset();
                ::Sleep(10);
                continue;
            }

            // No messages to process, update and render
            timer->Tick();
            UpdateScene(timer->DeltaTime());
            Render();
        }
    }

    return static_cast<int>(msg.wParam);
}

void ApplicationContext::Initialize(ZNWindow* inWindow, ZNGraphicsDevice* inDevice)
{
    if (inWindow == nullptr || inDevice == nullptr)
    {
        return;
    }

    ZNGraphicsContext::GetInstance().SetDevice(inDevice);
    //ZNWindowContext::GetInstance().SetWindow(inWindow);

    CreateCoreResources(inDevice);
    RegisterWindowEvents(inWindow);
    OnResize(inWindow->Width(), inWindow->Height());

    drawer = std::make_unique<ZNFrameDrawer>(inWindow->Width(), inWindow->Height());
    commandQueue->WaitSync();

    InitializeImGui(inWindow);
}

void ApplicationContext::CreateCoreResources(ZNGraphicsDevice* inDevice)
{
    device = inDevice;
    commandQueue = ZNFramework::Platform::CreateCommandQueue();
    ZNGraphicsContext::GetInstance().SetCommandQueue(commandQueue);

    swapChain = ZNFramework::Platform::CreateSwapChain();
    rootSignature = ZNFramework::Platform::CreateRootSignature();
    ZNGraphicsContext::GetInstance().SetRootSignature(rootSignature);

    constantBuffer = ZNFramework::Platform::CreateConstantBuffer();
    ZNGraphicsContext::GetInstance().SetConstantBuffer(constantBuffer);
    
    tableDescriptorHeap = ZNFramework::Platform::CreateTableDescriptorHeap();
    ZNGraphicsContext::GetInstance().SetTableDescriptorHeap(tableDescriptorHeap);

    // Initialize graphics resources
    commandQueue->Init(swapChain);
    swapChain->Init(commandQueue);
    rootSignature->Init();
    // A place for the textures of each draw, and three for its constants. Enough for VehicleScene at x50
    // with instancing off, about 25 000 draws, so that the comparison with it is right.
    constantBuffer->Init(256, 98304);   // the most that SetConstants takes
    tableDescriptorHeap->Init(32768);
}

void ApplicationContext::RegisterWindowEvents(ZNWindow* inWindow)
{
    void* handler = static_cast<void*>(swapChain);
    auto HandlerResizeEvent = [=](uint32 width, uint32 height) {
        OnResize(width, height);
    };
    auto HandlerMouseEvent = [=](MouseEvent event) {
        OnMouseEvent(event);
    };
    auto HandlerKeyboardEvent = [=](KeyboardEvent event) {
        OnKeyboardEvent(event);
    };
    inWindow->AddEventHandler(handler, HandlerResizeEvent, HandlerMouseEvent, HandlerKeyboardEvent);
}

void ApplicationContext::InitializeImGui(ZNWindow* inWindow)
{
    ImGuiLayer* guiLayer = new ImGuiLayer();
    HWND hwnd = (HWND)inWindow->PlatformHandle();
    GraphicsDevice* gfxDevice = dynamic_cast<GraphicsDevice*>(device);
    CommandQueue* d3dCmdQueue = dynamic_cast<CommandQueue*>(commandQueue);
    guiLayer->Init(hwnd, gfxDevice->Device().Get(), d3dCmdQueue->Queue(), SWAP_CHAIN_BUFFER_COUNT, DXGI_FORMAT_R8G8B8A8_UNORM);
    imguiLayer = guiLayer;

    d3dCmdQueue->SetImGuiLayer(guiLayer);
}

void ApplicationContext::OnResize(uint32 width, uint32 height)
{
    if (width == 0 || height == 0)
        return;

    swapChain->Resize(width, height);
    if (drawer)
        drawer->Resize(width, height);
    FitCamera(width, height);
}

void ApplicationContext::Render()
{
    static uint64 frameIndex = 0;
    ZNLog::Get().SetFrame(++frameIndex);   // stamp all logs this frame with the frame number

    ZNGameObject::FlushDrawCalls();

    imguiLayer->BeginFrame();
    commandQueue->RenderBegin();

    ZNRenderCommands& commands = static_cast<CommandQueue*>(commandQueue)->GetCommands();
    RenderTexture&    screen   = static_cast<SwapChain*>(swapChain)->GetBackBuffer();
    drawer->Draw(commands, currentScene, screen);

    commands.StartPart("Panels");
    if (drawUI)
        drawUI();
    if (ZNGraphicsContext::GetInstance().IsGBufferShown())
        DrawGBufferPreview(drawer->GetSceneDrawer());
    commands.Begin(screen);
    imguiLayer->EndFrame();
    commands.End();

    commandQueue->RenderEnd();
}

#endif
