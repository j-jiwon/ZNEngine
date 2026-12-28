#include "CommandQueue.h"
#include "SwapChain.h"
#include "RootSignature.h"
#include "ConstantBuffer.h"
#include "GraphicsDevice.h"
#include "TableDescriptorHeap.h"
#include "DepthStencilBuffer.h"
#include "GBufferManager.h"
#include "ZNFramework/Graphics/Effects/ZNAntialias.h"
#include "ZNFramework/Graphics/Effects/ZNBloom.h"
#include "ZNFramework/Graphics/Effects/ZNDrawing.h"
#include "ZNFramework/Graphics/Effects/ZNImageLight.h"
#include "ZNFramework/Graphics/Effects/ZNLampShadows.h"
#include "ZNFramework/Graphics/Effects/ZNLighting.h"
#include "ZNFramework/Graphics/Effects/ZNOcclusion.h"
#include "ZNFramework/Graphics/Effects/ZNSky.h"
#include "ZNFramework/Graphics/Effects/ZNToneMapping.h"
#include "ZNFramework/Graphics/Platform/Direct3D12/Passes/GBufferPass.h"
#include "ZNFramework/Graphics/Platform/Direct3D12/Passes/ForwardRenderPass.h"
#include "ZNFramework/Graphics/Platform/Direct3D12/Passes/EffectPass.h"
#include "ZNFramework/Graphics/Platform/Direct3D12/Passes/ImGuiRenderPass.h"
#include "ZNFramework/Graphics/Platform/Direct3D12/Passes/OffscreenCameraPass.h"
#include "ZNFramework/Graphics/Platform/Direct3D12/Passes/CubeCapturePass.h"
#include "ZNFramework/UI/Platform/Win32_DX12/ImGuiLayer.h"
#include "ZNFramework.h"
#include "ZNFramework/Core/ZNLog.h"

using namespace ZNFramework;

namespace ZNFramework::Platform::Direct3D {
    ZNCommandQueue* CreateCommandQueue() { return new CommandQueue(); }
}

void CommandQueue::Init(ZNSwapChain* inSwapChain)
{
    device    = ZNGraphicsContext::GetInstance().GetAs<GraphicsDevice>();
    swapChain = dynamic_cast<SwapChain*>(inSwapChain);

    D3D12_COMMAND_QUEUE_DESC queueDesc = {};
    queueDesc.Type  = D3D12_COMMAND_LIST_TYPE_DIRECT;
    queueDesc.Flags = D3D12_COMMAND_QUEUE_FLAG_NONE;

    device->Device()->CreateCommandQueue(&queueDesc, IID_PPV_ARGS(&queue));
    device->Device()->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&commandAllocator));
    device->Device()->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, commandAllocator.Get(), nullptr, IID_PPV_ARGS(&commandList));
    commands.Init(commandList.Get());
    commandList->Close();

    device->Device()->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&resourceCommandAllocator));
    device->Device()->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, resourceCommandAllocator.Get(), nullptr, IID_PPV_ARGS(&resourceCommandList));

    device->Device()->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&fence));
    fenceEvent = ::CreateEvent(nullptr, FALSE, FALSE, nullptr);

    D3D12_QUERY_HEAP_DESC queryHeapDesc = {};
    queryHeapDesc.Type  = D3D12_QUERY_HEAP_TYPE_TIMESTAMP;
    queryHeapDesc.Count = 2;
    device->Device()->CreateQueryHeap(&queryHeapDesc, IID_PPV_ARGS(&timestampQueryHeap));

    D3D12_HEAP_PROPERTIES readbackHeap = CD3DX12_HEAP_PROPERTIES(D3D12_HEAP_TYPE_READBACK);
    D3D12_RESOURCE_DESC   readbackDesc = CD3DX12_RESOURCE_DESC::Buffer(2 * sizeof(UINT64));
    device->Device()->CreateCommittedResource(
        &readbackHeap, D3D12_HEAP_FLAG_NONE, &readbackDesc,
        D3D12_RESOURCE_STATE_COPY_DEST, nullptr,
        IID_PPV_ARGS(&timestampReadbackBuffer));

    queue->GetTimestampFrequency(&timestampFrequency);

    // Dedicated forward-pass point light buffer — 512B, permanently mapped
    {
        D3D12_HEAP_PROPERTIES heapProps = CD3DX12_HEAP_PROPERTIES(D3D12_HEAP_TYPE_UPLOAD);
        D3D12_RESOURCE_DESC   bufDesc   = CD3DX12_RESOURCE_DESC::Buffer(kFwdPLBufSize);
        device->Device()->CreateCommittedResource(
            &heapProps, D3D12_HEAP_FLAG_NONE, &bufDesc,
            D3D12_RESOURCE_STATE_GENERIC_READ, nullptr,
            IID_PPV_ARGS(&fwdPointLightBuffer));
        fwdPointLightBuffer->Map(0, nullptr, &fwdPointLightMapped);

        D3D12_DESCRIPTOR_HEAP_DESC heapDesc = {};
        heapDesc.Type           = D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV;
        heapDesc.NumDescriptors = 1;
        heapDesc.Flags          = D3D12_DESCRIPTOR_HEAP_FLAG_NONE; // CPU-only, gets copied to table heap
        device->Device()->CreateDescriptorHeap(&heapDesc, IID_PPV_ARGS(&fwdPointLightCBVHeap));

        D3D12_CONSTANT_BUFFER_VIEW_DESC cbvDesc = {};
        cbvDesc.BufferLocation = fwdPointLightBuffer->GetGPUVirtualAddress();
        cbvDesc.SizeInBytes    = kFwdPLBufSize; // 512 is a multiple of 256 ✓
        fwdPointLightCBVHandle = fwdPointLightCBVHeap->GetCPUDescriptorHandleForHeapStart();
        device->Device()->CreateConstantBufferView(&cbvDesc, fwdPointLightCBVHandle);
    }

    // GBuffer instanced-draw world matrix ring buffer (see PushInstanceWorlds)
    {
        D3D12_HEAP_PROPERTIES heapProps = CD3DX12_HEAP_PROPERTIES(D3D12_HEAP_TYPE_UPLOAD);
        D3D12_RESOURCE_DESC   bufDesc   = CD3DX12_RESOURCE_DESC::Buffer(kInstanceWorldCapacity * sizeof(ZNMatrix4));
        device->Device()->CreateCommittedResource(
            &heapProps, D3D12_HEAP_FLAG_NONE, &bufDesc,
            D3D12_RESOURCE_STATE_GENERIC_READ, nullptr,
            IID_PPV_ARGS(&instanceWorldBuffer));
        instanceWorldBuffer->Map(0, nullptr, &instanceWorldMapped);

        D3D12_DESCRIPTOR_HEAP_DESC heapDesc = {};
        heapDesc.Type           = D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV;
        heapDesc.NumDescriptors = kMaxInstanceBatchesPerFrame;
        heapDesc.Flags          = D3D12_DESCRIPTOR_HEAP_FLAG_NONE; // CPU-only, gets copied to table heap
        device->Device()->CreateDescriptorHeap(&heapDesc, IID_PPV_ARGS(&instanceWorldSrvHeap));
    }
}

void CommandQueue::AddOffscreenCamera(ZNCamera* camera, ZNRenderTexture* target, const std::string& name,
                                      std::function<void()> draw)
{
    offscreenCameras.push_back({ camera, static_cast<RenderTexture*>(target), name, std::move(draw) });
}

std::shared_ptr<ZNCubeTexture> CommandQueue::AddCubemapCapture(const std::vector<ZNCamera*>& cameras, uint32 resolution,
                                                               const std::string& name, std::function<ZNCubeTexture*()> sky,
                                                               std::function<void(uint32 side)> draw)
{
    auto cube = std::make_shared<CubeRenderTexture>();
    cube->Init(resolution);
    CubeRenderTexture* target = cube.get();   // the entry keeps it alive

    cubemapCaptures.push_back({ cameras, cube, name, [this, target, name, sky = std::move(sky), draw = std::move(draw)](uint32 side)
    {
        if (effects.sky)
        {
            effects.sky->DrawSide(commands, sky(), *target, side);

            // That drew without the depth buffer, which the scene needs, and left the cube to be read.
            renderGraph.Transition(commandList.Get(), renderGraph.GetResource(name), D3D12_RESOURCE_STATE_RENDER_TARGET);
            const D3D12_CPU_DESCRIPTOR_HANDLE rtv = target->GetRTV(side), dsv = target->GetDSV();
            commandList->OMSetRenderTargets(1, &rtv, FALSE, &dsv);
        }
        draw(side);
    } });
    return cube;
}

void CommandQueue::SetImGuiLayer(Platform::Direct3D::ImGuiLayer* layer)
{
    imguiLayer   = layer;
    imguiSrvHeap = layer->GetSrvHeap();
}

uint64 CommandQueue::GetUIImage(const ZNRenderTexture& texture, int slot)
{
    if (!imguiLayer)
        return 0;
    return imguiLayer->SetTexture(device->Device().Get(), static_cast<const RenderTexture&>(texture).GetSRVCpuHandle(), slot);
}

void CommandQueue::BuildRenderGraph()
{
    // Import all tracked resources with their initial D3D12 resource states.
    // GBuffer textures start as RENDER_TARGET (just created / just resized).
    // Shadow map starts as DEPTH_WRITE (fresh depth buffer).
    // Back buffer starts as PRESENT (swap chain initialises it that way).
    if (shadowMap)
        renderGraph.Import("ShadowMap", *shadowMap);

    if (gbufferManager)
        ImportGBuffer();

    renderGraph.Import("BackBuffer", swapChain->GetBackBuffer());

    if (sceneColorRT)
        renderGraph.Import("SceneColor", *sceneColorRT);

    ImportEffects();
    ImportScreenTargets();

    // Get concrete types needed by the passes
    auto* rootSig  = ZNGraphicsContext::GetInstance().GetAs<RootSignature>();
    auto* tdh      = ZNGraphicsContext::GetInstance().GetAs<TableDescriptorHeap>();
    auto* dsBuffer = ZNGraphicsContext::GetInstance().GetAs<DepthStencilBuffer>();
    ZNShader* gbufShader = ZNGraphicsContext::GetInstance().GetGBufferShader();

    // --- Shadow pass (runs first so offscreen cameras can sample the shadow map) ---
    if (shadowMap) {
        renderGraph.AddPass(std::make_unique<EffectPass>("Shadow", [this]() {
            commands.Begin({}, shadowMap, true);
            if (shadowRenderCallback) shadowRenderCallback();
            commands.End();
            // Meshes read it without asking for its state.
            renderGraph.Transition(commandList.Get(), renderGraph.GetResource("ShadowMap"), D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
        }));
    }

    if (effects.lampShadows) {
        renderGraph.AddPass(std::make_unique<EffectPass>("LampShadow",
            [this]() { if (lampShadowRenderCallback) lampShadowRenderCallback(); }));
    }

    // --- Offscreen camera passes (shadow map is now in PIXEL_SHADER_RESOURCE state) ---
    for (auto& entry : offscreenCameras) {
        renderGraph.Import(entry.resourceName, *entry.output);
        renderGraph.AddPass(std::make_unique<OffscreenCameraPass>(
            entry.resourceName,
            entry.camera,
            entry.output,
            rootSig->GetSignature().Get(),
            tdh->GetDescriptorHeap().Get(),
            isForwardPass,
            entry.renderCb));
    }

    // --- Cubemap captures (static, one-shot on first frame) ---
    for (auto& entry : cubemapCaptures) {
        renderGraph.Import(entry.resourceName, *entry.output);
        renderGraph.AddPass(std::make_unique<CubeCapturePass>(
            entry.resourceName,
            entry.cams,
            entry.output.get(),
            rootSig->GetSignature().Get(),
            tdh->GetDescriptorHeap().Get(),
            isForwardPass,
            entry.renderCb));
    }

    // --- The light from around, once per environment. After the captures, which may be one. ---
    if (effects.imageLight) {
        renderGraph.AddPass(std::make_unique<EffectPass>("IBLBake", [this]() { effects.imageLight->Update(commands, environment); }));
    }

    // --- GBuffer pass (scene geometry) ---
    if (gbufferManager) {
        renderGraph.AddPass(std::make_unique<GBufferPass>(
            gbufferManager, gbufShader, dsBuffer, swapChain,
            rootSig->GetSignature().Get(), tdh->GetDescriptorHeap().Get(),
            [this]() { if (gbufferRenderCallback) gbufferRenderCallback(); }));
    }

    // --- Occlusion pass (corners and the shadow of the sun, for the lighting pass) ---
    if (gbufferManager && shadowMap) {
        renderGraph.AddPass(std::make_unique<EffectPass>("Occlusion", [this]() {
            effects.occlusion->Draw(commands, gbufferManager->Get(GBufferManager::WorldPos), gbufferManager->Get(GBufferManager::Normal), *shadowMap);
        }));
    }

    // --- Deferred lighting pass (writes HDR SceneColor) ---
    if (effects.lighting && gbufferManager && sceneColorRT) {
        renderGraph.AddPass(std::make_unique<EffectPass>("DeferredLighting", [this]() {
            effects.lighting->Draw(commands, gbufferManager->GetSurface(), effects.occlusion->GetResult(), *effects.imageLight,
                                   *effects.lampShadows, *sceneColorRT, GetViewMode() != ViewMode::Wireframe);
        }));
    }

    // --- Skybox pass (fills SceneColor's background pixels, depth == far) ---
    if (sceneColorRT && gbufferManager && effects.sky) {
        renderGraph.AddPass(std::make_unique<EffectPass>("Skybox", [this]() {
            if (ZNCamera* camera = ZNGraphicsContext::GetInstance().GetCamera())
                effects.sky->Draw(commands, *camera, gbufferManager->Get(GBufferManager::DepthCopy), skybox, *sceneColorRT);
        }));
    }

    // --- Forward pass (composites into HDR SceneColor before post-processing) ---
    if (sceneColorRT) {
        renderGraph.AddPass(std::make_unique<ForwardRenderPass>(
            sceneColorRT, dsBuffer,
            rootSig->GetSignature().Get(),
            tdh->GetDescriptorHeap().Get(),
            isForwardPass,
            [this]() { if (forwardRenderCallback) forwardRenderCallback(); }));
    }

    // --- Effects over the whole picture: SceneColor -> Bloom, both -> Picture -> back buffer ---
    if (sceneColorRT && gbufferManager && screenTargets.picture) {
        renderGraph.AddPass(std::make_unique<EffectPass>("Bloom", [this]() { effects.bloom->Draw(commands, *sceneColorRT); }));
        renderGraph.AddPass(std::make_unique<EffectPass>("ToneMapping", [this]() {
            effects.toneMapping->Draw(commands, *sceneColorRT, effects.bloom->GetResult(), gbufferManager->Get(GBufferManager::WorldPos), *screenTargets.picture);
        }));
        renderGraph.AddPass(std::make_unique<EffectPass>("Drawing", [this]() {
            if (ZNDrawing::IsNeeded())
                effects.drawing->Draw(commands, *screenTargets.picture, gbufferManager->Get(GBufferManager::BaseColor), gbufferManager->Get(GBufferManager::Normal),
                                    gbufferManager->Get(GBufferManager::WorldPos), *screenTargets.drawnPicture);
        }));
        renderGraph.AddPass(std::make_unique<EffectPass>("Antialias", [this]() {
            effects.antialias->Draw(commands, ZNDrawing::IsNeeded() ? *screenTargets.drawnPicture : *screenTargets.picture, swapChain->GetBackBuffer());
        }));
    }

    // --- ImGui pass ---
    // Pass &imguiSrvHeap so that a late SetImGuiLayer() call is picked up automatically
    renderGraph.AddPass(std::make_unique<ImGuiRenderPass>(
        &imguiSrvHeap,
        [this]() { if (imguiRenderCallback) imguiRenderCallback(); }));
}

D3D12_CPU_DESCRIPTOR_HANDLE CommandQueue::UpdateFwdPointLightBuffer(const void* data, uint32 size)
{
    if (fwdPointLightMapped && size <= kFwdPLBufSize)
        memcpy(fwdPointLightMapped, data, size);
    return fwdPointLightCBVHandle;
}

D3D12_CPU_DESCRIPTOR_HANDLE CommandQueue::PushInstanceWorlds(const ZNMatrix4* worlds, uint32 count)
{
    return PushBuffer(worlds, sizeof(ZNMatrix4), count);
}

D3D12_CPU_DESCRIPTOR_HANDLE CommandQueue::PushBuffer(const void* data, uint32 stride, uint32 count)
{
    constexpr uint32 kBytes = kInstanceWorldCapacity * sizeof(ZNMatrix4);
    const uint32 offset = (instanceBytesUsed + stride - 1) / stride;   // in elements, as the view wants it
    const uint32 room = kBytes / stride > offset ? kBytes / stride - offset : 0;
    if (count > room)
    {
        static bool warned = false;
        if (!warned)
        {
            ZNLOG_WARN(LogChannel::Render,
                "Instance buffer is full (%u bytes) - leaving instances out. Increase kInstanceWorldCapacity.", kBytes);
            warned = true;
        }
        count = room;
    }
    if (count > 0)
    {
        memcpy(static_cast<uint8_t*>(instanceWorldMapped) + static_cast<size_t>(offset) * stride, data, static_cast<size_t>(count) * stride);
        instanceBytesUsed = (offset + count) * stride;
    }

    // A view of nothing is an error, so a full buffer shows its last element.
    const uint32 srvIndex = instanceWorldSrvIndex % kMaxInstanceBatchesPerFrame;
    instanceWorldSrvIndex++;

    const UINT incSize = device->Device()->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
    D3D12_CPU_DESCRIPTOR_HANDLE handle = instanceWorldSrvHeap->GetCPUDescriptorHandleForHeapStart();
    handle.ptr += static_cast<SIZE_T>(srvIndex) * incSize;

    D3D12_SHADER_RESOURCE_VIEW_DESC srvDesc = {};
    srvDesc.Format                     = DXGI_FORMAT_UNKNOWN;
    srvDesc.ViewDimension               = D3D12_SRV_DIMENSION_BUFFER;
    srvDesc.Shader4ComponentMapping     = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
    srvDesc.Buffer.FirstElement         = count > 0 ? offset : kBytes / stride - 1;
    srvDesc.Buffer.NumElements          = count > 0 ? count : 1;
    srvDesc.Buffer.StructureByteStride  = stride;
    device->Device()->CreateShaderResourceView(instanceWorldBuffer.Get(), &srvDesc, handle);

    return handle;
}

void CommandQueue::ImportGBuffer()
{
    for (int i = 0; i < GBufferManager::Count; ++i) {
        const auto target = static_cast<GBufferManager::Target>(i);
        renderGraph.Import(GBufferManager::GetName(target), gbufferManager->Get(target));
    }
}

void CommandQueue::RefreshGBufferResources()
{
    if (!gbufferManager || !renderGraphBuilt) return;

    // After GBufferManager::Resize() the old D3D12 resources are released and new ones created.
    // Re-import so the RenderGraph state tracker points at the new resources.
    ImportGBuffer();
}

void CommandQueue::RefreshSceneColorResource()
{
    if (!sceneColorRT || !renderGraphBuilt) return;

    // After RenderTexture::Resize() the old D3D12 resource is released and a new one created.
    renderGraph.Import("SceneColor", *sceneColorRT);
}

void CommandQueue::ImportScreenTargets()
{
    if (!screenTargets.picture)
        return;
    renderGraph.Import("SceneCopy", *screenTargets.sceneCopy);
    renderGraph.Import("Picture", *screenTargets.picture);
    renderGraph.Import("DrawnPicture", *screenTargets.drawnPicture);
}

D3D12_CPU_DESCRIPTOR_HANDLE CommandQueue::CopySceneForReading()
{
    if (!sceneCopied)
    {
        ID3D12GraphicsCommandList* cmd = commandList.Get();
        RGResource* scene = renderGraph.GetResource("SceneColor");
        RGResource* copy  = renderGraph.GetResource("SceneCopy");
        renderGraph.Transition(cmd, scene, D3D12_RESOURCE_STATE_COPY_SOURCE);
        renderGraph.Transition(cmd, copy, D3D12_RESOURCE_STATE_COPY_DEST);
        cmd->CopyResource(copy->resource, scene->resource);
        renderGraph.Transition(cmd, scene, D3D12_RESOURCE_STATE_RENDER_TARGET);
        renderGraph.Transition(cmd, copy, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
        sceneCopied = true;
    }
    return screenTargets.sceneCopy->GetSRVCpuHandle();
}

void CommandQueue::ImportEffects()
{
    if (effects.occlusion)
        renderGraph.Import("Occlusion", static_cast<RenderTexture&>(effects.occlusion->GetResult()));
}

D3D12_CPU_DESCRIPTOR_HANDLE CommandQueue::GetReflectionSRV() const
{
    return skybox ? skybox->GetSRVCpuHandle() : static_cast<const CubeTexture&>(effects.imageLight->GetPrefiltered()).GetSRVCpuHandle();
}

D3D12_CPU_DESCRIPTOR_HANDLE CommandQueue::GetIrradianceSRV() const
{
    return static_cast<const CubeTexture&>(effects.imageLight->GetIrradiance()).GetSRVCpuHandle();
}

void CommandQueue::RenderBegin()
{
    sceneCopied = false;

    // Build the graph lazily on the first frame (all callbacks are set by then)
    if (!renderGraphBuilt) {
        BuildRenderGraph();
        renderGraphBuilt = true;

        // Pass count/order is fixed from here on, so size the per-pass timestamp query heap
        // (2 timestamps per pass: begin/end) now that it's known.
        const size_t passCount = renderGraph.GetPassCount();
        if (passCount > 0) {
            D3D12_QUERY_HEAP_DESC passQueryHeapDesc = {};
            passQueryHeapDesc.Type  = D3D12_QUERY_HEAP_TYPE_TIMESTAMP;
            passQueryHeapDesc.Count = static_cast<UINT>(passCount) * 2;
            device->Device()->CreateQueryHeap(&passQueryHeapDesc, IID_PPV_ARGS(&passTimestampQueryHeap));

            D3D12_HEAP_PROPERTIES passReadbackHeap = CD3DX12_HEAP_PROPERTIES(D3D12_HEAP_TYPE_READBACK);
            D3D12_RESOURCE_DESC   passReadbackDesc  = CD3DX12_RESOURCE_DESC::Buffer(passCount * 2 * sizeof(UINT64));
            device->Device()->CreateCommittedResource(
                &passReadbackHeap, D3D12_HEAP_FLAG_NONE, &passReadbackDesc,
                D3D12_RESOURCE_STATE_COPY_DEST, nullptr,
                IID_PPV_ARGS(&passTimestampReadbackBuffer));

            passGpuTimings.resize(passCount);
            for (size_t i = 0; i < passCount; ++i)
                passGpuTimings[i].name = renderGraph.GetPassName(i);
        }
    }

    commandAllocator->Reset();
    commandList->Reset(commandAllocator.Get(), nullptr);

    if (timestampQueryHeap)
        commandList->EndQuery(timestampQueryHeap.Get(), D3D12_QUERY_TYPE_TIMESTAMP, 0);

    // Global per-frame setup: root signature, constant buffer, table descriptor heap
    RootSignature* rootSignature = ZNGraphicsContext::GetInstance().GetAs<RootSignature>();
    commandList->SetGraphicsRootSignature(rootSignature->GetSignature().Get());

    ConstantBuffer* constantBuffer = ZNGraphicsContext::GetInstance().GetAs<ConstantBuffer>();
    constantBuffer->Clear();

    TableDescriptorHeap* tableDescHeap = ZNGraphicsContext::GetInstance().GetAs<TableDescriptorHeap>();
    tableDescHeap->Clear();
    ID3D12DescriptorHeap* descHeap = tableDescHeap->GetDescriptorHeap().Get();
    commandList->SetDescriptorHeaps(1, &descHeap);

    instanceBytesUsed     = 0;
    instanceWorldSrvIndex = 0;

    // What the first passes already read
    if (effects.imageLight)
        effects.imageLight->Prepare(commands);
    if (effects.lampShadows)
        effects.lampShadows->Prepare(commands);

    // Update back buffer pointer — it changes every frame after SwapIndex()
    renderGraph.Import("BackBuffer", swapChain->GetBackBuffer());

    // Execute all render passes (shadow → gbuffer → deferred lighting → forward → imgui)
    renderGraph.Execute(commandList.Get(), passTimestampQueryHeap.Get(), 0);
}

void CommandQueue::RenderEnd()
{
    if (timestampQueryHeap) {
        commandList->EndQuery(timestampQueryHeap.Get(), D3D12_QUERY_TYPE_TIMESTAMP, 1);
        commandList->ResolveQueryData(timestampQueryHeap.Get(), D3D12_QUERY_TYPE_TIMESTAMP,
            0, 2, timestampReadbackBuffer.Get(), 0);
    }

    if (passTimestampQueryHeap) {
        const UINT passQueryCount = static_cast<UINT>(passGpuTimings.size()) * 2;
        commandList->ResolveQueryData(passTimestampQueryHeap.Get(), D3D12_QUERY_TYPE_TIMESTAMP,
            0, passQueryCount, passTimestampReadbackBuffer.Get(), 0);
    }

    // Final transition: back buffer must be PRESENT before the swap
    RGResource* backBuffer = renderGraph.GetResource("BackBuffer");
    renderGraph.Transition(commandList.Get(), backBuffer, D3D12_RESOURCE_STATE_PRESENT);

    ThrowIfFailed(commandList->Close());

    ID3D12CommandList* cmdListArr[] = { commandList.Get() };
    queue->ExecuteCommandLists(_countof(cmdListArr), cmdListArr);

    swapChain->Present();
    WaitSync();
    // Back-buffer index is now queried live from DXGI (SwapChain::GetCurrentBackBufferIndex),
    // so no manual index advance is needed here anymore.

    if (!isFirstFrame && timestampQueryHeap && timestampFrequency > 0) {
        void* pData = nullptr;
        D3D12_RANGE readRange = { 0, 2 * sizeof(UINT64) };
        timestampReadbackBuffer->Map(0, &readRange, &pData);
        const UINT64* ts = reinterpret_cast<const UINT64*>(pData);
        gpuFrameTimeMs = static_cast<float>(ts[1] - ts[0]) / static_cast<float>(timestampFrequency) * 1000.0f;
        D3D12_RANGE writeRange = { 0, 0 };
        timestampReadbackBuffer->Unmap(0, &writeRange);
    }

    if (!isFirstFrame && passTimestampQueryHeap && timestampFrequency > 0) {
        const size_t passCount = passGpuTimings.size();
        void* pData = nullptr;
        D3D12_RANGE readRange = { 0, passCount * 2 * sizeof(UINT64) };
        passTimestampReadbackBuffer->Map(0, &readRange, &pData);
        const UINT64* ts = reinterpret_cast<const UINT64*>(pData);
        for (size_t i = 0; i < passCount; ++i)
            passGpuTimings[i].ms = static_cast<float>(ts[i * 2 + 1] - ts[i * 2]) / static_cast<float>(timestampFrequency) * 1000.0f;
        D3D12_RANGE writeRange = { 0, 0 };
        passTimestampReadbackBuffer->Unmap(0, &writeRange);
    }

    if (isFirstFrame) isFirstFrame = false;
}

void CommandQueue::FlushResourceQueue()
{
    resourceCommandList->Close();

    ID3D12CommandList* commandListArray[] = { resourceCommandList.Get() };
    queue->ExecuteCommandLists(_countof(commandListArray), commandListArray);

    WaitSync();

    resourceCommandAllocator->Reset();
    resourceCommandList->Reset(resourceCommandAllocator.Get(), nullptr);
}

float CommandQueue::GetBloomThreshold() const
{
    return effects.bloom ? effects.bloom->GetThreshold() : 0.0f;
}

void CommandQueue::SetBloomThreshold(float t)
{
    if (effects.bloom) effects.bloom->SetThreshold(t);
}

float CommandQueue::GetBloomIntensity() const
{
    return effects.toneMapping ? effects.toneMapping->GetBloomIntensity() : 0.0f;
}

void CommandQueue::SetBloomIntensity(float i)
{
    if (effects.toneMapping) effects.toneMapping->SetBloomIntensity(i);
}

void CommandQueue::WaitSync()
{
    fenceValue++;
    queue->Signal(fence.Get(), fenceValue);

    if (fence->GetCompletedValue() < fenceValue) {
        fence->SetEventOnCompletion(fenceValue, fenceEvent);
        ::WaitForSingleObject(fenceEvent, INFINITE);
    }
}
