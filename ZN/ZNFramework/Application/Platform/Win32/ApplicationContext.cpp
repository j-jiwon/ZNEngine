#ifdef _WIN32
#include <Windows.h>
#include <objbase.h>
#include <iostream>
#include "ApplicationContext.h"
#include "ZNFramework/Application/Platform/ApplicationPlatform.h"
#include "ZNFramework.h"
#include "ZNFramework/UI/Platform/Win32_DX12/ImGuiLayer.h"
#include "ZNFramework/UI/Platform/Win32_DX12/GBufferPreview.h"
#include "ZNFramework/Core/ZNLog.h"
#include "imgui.h"
#include "ZNFramework/Graphics/Platform/GraphicsAPI.h"
#include "ZNFramework/Graphics/Platform/Direct3D12/CommandQueue.h"
#include "ZNFramework/Graphics/Effects/ZNLampShadows.h"
#include "ZNFramework/Graphics/Platform/Direct3D12/Mesh.h"
#include "ZNFramework/Graphics/Platform/Direct3D12/GraphicsDevice.h"
#include "ZNFramework/Graphics/Platform/Direct3D12/RendererSetup.h"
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

    // After OnResize, so the window-sized targets get their final dimensions
    shadowDepthShader = RendererSetup::LoadShaders();
    if (CommandQueue* cmdQueue = dynamic_cast<CommandQueue*>(commandQueue))
        RendererSetup::CreateResources(*cmdQueue, inWindow->Width(), inWindow->Height());

    commandQueue->WaitSync();

    InitializeImGui(inWindow);
    RegisterRenderCallbacks();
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

    depthStencilBuffer = ZNFramework::Platform::CreateDepthStencilBuffer();
    ZNGraphicsContext::GetInstance().SetDepthStencilBuffer(depthStencilBuffer);

    // Initialize graphics resources
    commandQueue->Init(swapChain);
    swapChain->Init(commandQueue);
    rootSignature->Init();
    // Sized for ~90+ objects/scene across GBuffer + shadow + multiple offscreen forward
    // passes (each object can push several PushData()/CommitTable() calls per frame).
    // One descriptor group + up to three constant-buffer slots (b0 transform, b2 forward light,
    // b1 material) per draw call. Sized for the un-instanced Stress-mode worst case -- VehicleScene
    // at x50 density with instancing toggled OFF is ~25k draws/frame across all passes -- so the
    // "before" half of a before/after measurement renders correctly instead of clamping.
    constantBuffer->Init(sizeof(TransformMatrices), 98304);
    tableDescriptorHeap->Init(32768);
    depthStencilBuffer->Init();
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

    commandQueue->SetImGuiRenderCallback([guiLayer, gfxDevice, d3dCmdQueue]()
    {
        // Drawn here because it needs the engine's textures; the app's Tools menu says whether.
        if (ZNGraphicsContext::GetInstance().IsGBufferShown())
            DrawGBufferPreview(*guiLayer, gfxDevice->Device().Get(), *d3dCmdQueue);

        guiLayer->EndFrame();
    });
}

// The passes know when to draw, the scene knows what.
void ApplicationContext::RegisterRenderCallbacks()
{
    // Forward pass: transparent objects, then the panels
    commandQueue->SetForwardRenderCallback([this]() {
        if (currentScene) currentScene->RenderForward();
        if (drawUI) drawUI();
    });

    CommandQueue* cmdQueue = dynamic_cast<CommandQueue*>(commandQueue);
    if (!cmdQueue)
        return;

    // GBuffer pass: opaque scene geometry
    cmdQueue->SetGBufferRenderCallback([this]() {
        if (currentScene) currentScene->Render();
    });

    cmdQueue->SetSceneryCallback([this](ZNRenderCommands& commands, ZNRenderTexture& target) {
        if (currentScene) currentScene->DrawScenery(commands, target);
    });

    // Shadow pass: scene depth from directional light POV
    cmdQueue->SetShadowRenderCallback([this]() {
        if (!currentScene || !shadowDepthShader) return;
        ZNDirectionalLight* dirLight = currentScene->GetDirectionalLight();
        if (!dirLight) return;
        currentScene->RenderShadow(dirLight->GetLightViewProjectionMatrix(), shadowDepthShader);
    });

    // The same for the lamps, only where something changed
    cmdQueue->SetLampShadowRenderCallback([this, cmdQueue]() {
        if (!currentScene || !shadowDepthShader) return;
        const auto& lights = currentScene->GetPointLights();
        const bool any = std::any_of(lights.begin(), lights.end(), [](const ZNPointLight* light) {
            return light && light->GetCastShadow() && light->GetIntensity() > 0.0f; });
        if (any)
            currentScene->FindLampCasters();
        cmdQueue->GetEffects().lampShadows->Update(cmdQueue->GetCommands(), lights, {
            [this](const ZNPointLight& light) { return currentScene->GetLampShadowVersion(light); },
            [this](const ZNMatrix4& viewProj) { return currentScene->GetLampShadowVersion(viewProj); },
            [this](const ZNMatrix4& viewProj) { currentScene->RenderShadow(viewProj, shadowDepthShader, true); } });
    });
}

void ApplicationContext::OnResize(uint32 width, uint32 height)
{
    if (width == 0 || height == 0)
        return;

    swapChain->Resize(width, height);
    depthStencilBuffer->Init();

    if (CommandQueue* cmdQueue = dynamic_cast<CommandQueue*>(commandQueue))
        RendererSetup::ResizeResources(*cmdQueue, width, height);

    FitCamera(width, height);
}

void ApplicationContext::Render()
{
    static uint64 frameIndex = 0;
    ZNLog::Get().SetFrame(++frameIndex);   // stamp all logs this frame with the frame number

    ZNGameObject::FlushDrawCalls();

    if (imguiLayer)
        imguiLayer->BeginFrame();

    // RenderBegin() now runs the full RenderGraph (all passes in order)
    RenderBegin();
    RenderEnd();
}

void ApplicationContext::RenderBegin()
{
    // CommandQueue handles all render target setup
    commandQueue->RenderBegin();
}

void ApplicationContext::RenderEnd()
{
    commandQueue->RenderEnd();
}

#endif