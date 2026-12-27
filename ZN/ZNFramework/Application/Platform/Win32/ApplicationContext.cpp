#ifdef _WIN32
#include <Windows.h>
#include <objbase.h>
#include <iostream>
#include "ApplicationContext.h"
#include "ZNFramework.h"
#include "ZNFramework/UI/Platform/Win32_DX12/ImGuiLayer.h"
#include "ZNFramework/UI/Platform/Win32_DX12/GBufferPreview.h"
#include "ZNFramework/ZNLog.h"
#include "imgui.h"
#include "ZNFramework/Graphics/Platform/GraphicsAPI.h"
#include "ZNFramework/Graphics/Platform/Direct3D12/CommandQueue.h"
#include "ZNFramework/Graphics/Platform/Direct3D12/LampShadows.h"
#include "ZNFramework/Graphics/Platform/Direct3D12/GraphicsDevice.h"
#include "ZNFramework/Graphics/Platform/Direct3D12/RendererSetup.h"
#include "ZNFramework/Graphics/Platform/Direct3D12/DirectionalLight.h"
#include "ZNFramework/Scene/ZNScene.h"
#include "ZNFramework/Scene/ZNGameObject.h"
#include "ZNFramework/ZNCamera.h"
#include "ZNFramework/Math/ZNMatrix4.h"

using namespace ZNFramework;
using namespace ZNFramework::Platform::Direct3D;
using namespace std;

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
            Update();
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

    commandQueue->SetImGuiDescriptorHeap(guiLayer->GetSrvHeap());
    d3dCmdQueue->SetImGuiLayer(guiLayer); // let scenes turn RT SRVs into ImGui thumbnails

    commandQueue->SetImGuiRenderCallback([guiLayer, gfxDevice, d3dCmdQueue]()
    {
        // Drawn here because it needs the engine's textures; the app's Tools menu says whether.
        if (ZNGraphicsContext::GetInstance().IsGBufferShown())
            DrawGBufferPreview(*guiLayer, gfxDevice->Device().Get(), *d3dCmdQueue);

        guiLayer->EndFrame();
    });
}

void ApplicationContext::SetScene(ZNScene* scene)
{
    currentScene = scene;
    ZNScene::SetActiveScene(scene); // inactive scenes' offscreen passes skip their geometry work

    // Re-apply (or clear) this scene's own env cubemap / skybox / bloom grade — every scene is
    // eagerly Initialize()'d up front (see App.cpp), so without this the single global
    // CommandQueue slots would just be whatever the last-initialized scene happened to
    // register, for every scene.
    if (currentScene)
    {
        currentScene->ApplyEnvCubemap();
        currentScene->ApplySkybox();
        currentScene->ApplyBloom();
        ZNGraphicsContext::GetInstance().SetUnderWater({});
    }

    if (commandQueue && currentScene)
    {
        // Forward pass: scene UI + transparent objects
        commandQueue->SetForwardRenderCallback([this]() {
            if (currentScene) currentScene->RenderForward();
        });

        CommandQueue* cmdQueue = dynamic_cast<CommandQueue*>(commandQueue);
        if (cmdQueue)
        {
            // GBuffer pass: opaque scene geometry
            cmdQueue->SetGBufferRenderCallback([this]() {
                if (currentScene) currentScene->Render();
            });

            // Shadow pass: scene depth from directional light POV
            cmdQueue->SetShadowRenderCallback([this]() {
                if (!currentScene || !shadowDepthShader) return;
                ZNDirectionalLight* dirLight = currentScene->GetDirectionalLight();
                if (!dirLight) return;
                auto* d3dLight = dynamic_cast<Platform::Direct3D::DirectionalLight*>(dirLight);
                if (d3dLight)
                {
                    ZNMatrix4 lightVP = d3dLight->GetLightViewProjectionMatrix();
                    currentScene->RenderShadow(lightVP, shadowDepthShader);
                }
            });

            // The same for the lamps, only where something changed
            cmdQueue->SetLampShadowRenderCallback([this, cmdQueue]() {
                if (!currentScene || !shadowDepthShader) return;
                const auto& lights = currentScene->GetPointLights();
                const bool any = std::any_of(lights.begin(), lights.end(), [](const ZNPointLight* light) {
                    return light && light->GetCastShadow() && light->GetIntensity() > 0.0f; });
                cmdQueue->GetLampShadows()->Update(cmdQueue->CommandList(), lights, any ? currentScene->GetLampShadowVersion() : 0,
                    [this](const ZNMatrix4& viewProj) { currentScene->RenderShadow(viewProj, shadowDepthShader, true); });
            });
        }
    }

    // Initialize camera projection when scene is set
    if (currentScene && currentScene->GetCamera() && swapChain)
    {
        ZNCamera* camera = currentScene->GetCamera();
        float aspect = static_cast<float>(swapChain->Width()) / static_cast<float>(swapChain->Height());
        camera->SetPerspective(camera->GetFieldOfView(), aspect, 0.1f, 100.0f);
    }
}

ZNScene* ApplicationContext::GetScene() const
{
    return currentScene;
}

void ApplicationContext::OnResize(uint32 width, uint32 height)
{
    if (width == 0 || height == 0)
        return;

    swapChain->Resize(width, height);
    depthStencilBuffer->Init();

    if (CommandQueue* cmdQueue = dynamic_cast<CommandQueue*>(commandQueue))
        RendererSetup::ResizeResources(*cmdQueue, width, height);

    // Update camera projection from scene
    if (currentScene && currentScene->GetCamera())
    {
        ZNCamera* camera = currentScene->GetCamera();
        float aspect = static_cast<float>(width) / static_cast<float>(height);
        camera->SetPerspective(camera->GetFieldOfView(), aspect, 0.1f, 100.0f);
    }
}

void ApplicationContext::OnMouseEvent(struct MouseEvent event)
{
    if (ImGui::GetIO().WantCaptureMouse)
        return;

    if (currentScene && currentScene->GetCamera())
    {
        currentScene->GetCamera()->ProcessMouse(event);
    }
    if (currentScene)
        currentScene->OnMouseEvent(event);
}

void ApplicationContext::OnKeyboardEvent(struct KeyboardEvent event)
{
    // Only typing blocks hotkeys. WantCaptureKeyboard is also set while any panel merely has focus,
    // which would leave them dead after every button click.
    if (ImGui::GetIO().WantTextInput)
        return;

    if (currentScene)
    {
        // Discrete key events go to the scene for hotkeys (F1/F2/T, etc.). Continuous camera
        // movement is handled by frame-based polling in Update() (ProcessMovement), not here.
        currentScene->OnKeyboardEvent(event);
    }
}

void ApplicationContext::Update()
{
    if (!currentScene)
        return;

    // Frame-based (held-state) camera movement — polled once per frame and decoupled from the OS
    // key-repeat stream, so holding a key moves smoothly + framerate-independently and diagonals
    // combine naturally. Skipped while ImGui owns the keyboard (typing in a field).
    ZNCamera* camera = currentScene->GetCamera();
    ZNWindow*  win    = ZNWindowContext::GetInstance().GetWindow();
    if (camera && win && currentScene->CameraMovesFreely() && !ImGui::GetIO().WantCaptureKeyboard)
    {
        ZNVector3 intent(0.0f, 0.0f, 0.0f);
        if (win->IsKeyDown('D')) intent.x += 1.0f;  // right
        if (win->IsKeyDown('A')) intent.x -= 1.0f;  // left
        if (win->IsKeyDown('E')) intent.y += 1.0f;  // up
        if (win->IsKeyDown('Q')) intent.y -= 1.0f;  // down
        if (win->IsKeyDown('W')) intent.z += 1.0f;  // forward
        if (win->IsKeyDown('S')) intent.z -= 1.0f;  // back
        camera->ProcessMovement(intent, timer->DeltaTime());
    }

    currentScene->Update(timer->DeltaTime());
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