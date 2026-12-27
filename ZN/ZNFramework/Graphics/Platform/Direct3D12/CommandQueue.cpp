#include "CommandQueue.h"
#include "SwapChain.h"
#include "RootSignature.h"
#include "ConstantBuffer.h"
#include "GraphicsDevice.h"
#include "TableDescriptorHeap.h"
#include "DepthStencilBuffer.h"
#include "GBufferManager.h"
#include "DeferredLightingPass.h"
#include "ShadowMap.h"
#include "BloomChain.h"
#include "IBLBaker.h"
#include "SkyboxRenderer.h"
#include "Passes/ShadowPass.h"
#include "Passes/LampShadowPass.h"
#include "Passes/GBufferPass.h"
#include "Passes/DeferredLightingRenderPass.h"
#include "Passes/ForwardRenderPass.h"
#include "Passes/BloomPass.h"
#include "Passes/ToneMappingPass.h"
#include "Passes/AntialiasPass.h"
#include "Passes/OcclusionPass.h"
#include "Passes/ImGuiRenderPass.h"
#include "Passes/OffscreenCameraPass.h"
#include "Passes/CubeCapturePass.h"
#include "Passes/IBLBakePass.h"
#include "Passes/SkyboxPass.h"
#include "ZNFramework/UI/Platform/Win32_DX12/ImGuiLayer.h"
#include "ZNFramework.h"
#include "ZNLog.h"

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

    cubemapCaptures.push_back({ cameras, cube, name, [this, target, sky = std::move(sky), draw = std::move(draw)](uint32 side)
    {
        const D3D12_CPU_DESCRIPTOR_HANDLE rtv = target->GetRTV(side);
        if (skyboxRenderer)
        {
            const auto* behind = static_cast<const CubeTexture*>(sky());
            skyboxRenderer->DrawBackground(commandList.Get(), side, behind != nullptr,
                                           behind ? behind->GetSRVCpuHandle() : D3D12_CPU_DESCRIPTOR_HANDLE{},
                                           rtv, target->GetSize());

            // DrawBackground bound the side without a depth buffer, which the scene needs.
            const D3D12_CPU_DESCRIPTOR_HANDLE dsv = target->GetDSV();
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
        renderGraph.Import("ShadowMap", shadowMap->GetResource(), D3D12_RESOURCE_STATE_DEPTH_WRITE);

    if (gbufferManager) {
        renderGraph.Import("GBuf_BaseColor", gbufferManager->GetBaseColorResource(), D3D12_RESOURCE_STATE_RENDER_TARGET);
        renderGraph.Import("GBuf_Normal",    gbufferManager->GetNormalResource(),    D3D12_RESOURCE_STATE_RENDER_TARGET);
        renderGraph.Import("GBuf_DepthCopy", gbufferManager->GetDepthCopyResource(), D3D12_RESOURCE_STATE_RENDER_TARGET);
        renderGraph.Import("GBuf_WorldPos",  gbufferManager->GetWorldPosResource(),  D3D12_RESOURCE_STATE_RENDER_TARGET);
        renderGraph.Import("GBuf_ARM",       gbufferManager->GetARMResource(),       D3D12_RESOURCE_STATE_RENDER_TARGET);
        renderGraph.Import("GBuf_Emissive",  gbufferManager->GetEmissiveResource(),  D3D12_RESOURCE_STATE_RENDER_TARGET);
    }

    renderGraph.Import("BackBuffer", swapChain->GetBackRTVBuffer().Get(), D3D12_RESOURCE_STATE_PRESENT);

    if (sceneColorRT)
        renderGraph.Import("SceneColor", sceneColorRT->GetResource(), D3D12_RESOURCE_STATE_RENDER_TARGET);

    if (bloomChain)
        renderGraph.Import("Bloom", bloomChain->GetOutputResource(), D3D12_RESOURCE_STATE_RENDER_TARGET);

    ImportScreenTargets();

    // Get concrete types needed by the passes
    auto* rootSig  = ZNGraphicsContext::GetInstance().GetAs<RootSignature>();
    auto* tdh      = ZNGraphicsContext::GetInstance().GetAs<TableDescriptorHeap>();
    auto* dsBuffer = ZNGraphicsContext::GetInstance().GetAs<DepthStencilBuffer>();
    ZNShader* gbufShader = ZNGraphicsContext::GetInstance().GetGBufferShader();

    // --- Shadow pass (runs first so offscreen cameras can sample the shadow map) ---
    if (shadowMap) {
        renderGraph.AddPass(std::make_unique<ShadowPass>(
            shadowMap,
            [this]() { if (shadowRenderCallback) shadowRenderCallback(); }));
    }

    if (lampShadows) {
        renderGraph.AddPass(std::make_unique<LampShadowPass>(
            [this]() { if (lampShadowRenderCallback) lampShadowRenderCallback(); }));
    }

    // --- Offscreen camera passes (shadow map is now in PIXEL_SHADER_RESOURCE state) ---
    for (auto& entry : offscreenCameras) {
        // Start as RENDER_TARGET (the resource is created in that state)
        renderGraph.Import(entry.resourceName, entry.output->GetResource(),
                           D3D12_RESOURCE_STATE_RENDER_TARGET);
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
        renderGraph.Import(entry.resourceName, entry.output->GetResource(),
                           D3D12_RESOURCE_STATE_RENDER_TARGET);
        renderGraph.AddPass(std::make_unique<CubeCapturePass>(
            entry.resourceName,
            entry.cams,
            entry.output.get(),
            rootSig->GetSignature().Get(),
            tdh->GetDescriptorHeap().Get(),
            isForwardPass,
            entry.renderCb));
    }

    // --- IBL bake (BRDF LUT always; irradiance/prefiltered once an env cubemap is
    // active) — runs before GBuffer/DeferredLighting so this frame's lighting already
    // sees fresh data, same as CubeCapturePass above it. ---
    if (iblBaker) {
        renderGraph.AddPass(std::make_unique<IBLBakePass>(iblBaker, this));
    }

    // --- GBuffer pass (scene geometry) ---
    if (gbufferManager) {
        renderGraph.AddPass(std::make_unique<GBufferPass>(
            gbufferManager, gbufShader, dsBuffer, swapChain,
            rootSig->GetSignature().Get(), tdh->GetDescriptorHeap().Get(),
            [this]() { if (gbufferRenderCallback) gbufferRenderCallback(); }));
    }

    // --- Occlusion pass (corners and the shadow of the sun, for the lighting pass) ---
    if (gbufferManager && screenTargets.occlusion) {
        renderGraph.AddPass(std::make_unique<OcclusionPass>(
            gbufferManager, shadowMap, screenTargets.occlusionRaw, screenTargets.occlusion));
    }

    // --- Deferred lighting pass (writes HDR SceneColor) ---
    if (deferredLightingPass && gbufferManager && sceneColorRT) {
        renderGraph.AddPass(std::make_unique<DeferredLightingRenderPass>(
            deferredLightingPass, gbufferManager, shadowMap, swapChain, sceneColorRT));
    }

    // --- Skybox pass (fills SceneColor's background pixels, depth == far) ---
    if (sceneColorRT && gbufferManager && skyboxRenderer) {
        renderGraph.AddPass(std::make_unique<SkyboxPass>(
            skyboxRenderer, gbufferManager, sceneColorRT, this));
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

    // --- Bloom pass (bright-pass extract + downsample/upsample chain from SceneColor) ---
    if (sceneColorRT && bloomChain) {
        renderGraph.AddPass(std::make_unique<BloomPass>(sceneColorRT, bloomChain));
    }

    // --- Tone mapping pass (HDR SceneColor + Bloom -> LDR picture, ACES + gamma) ---
    if (sceneColorRT && bloomChain && gbufferManager && screenTargets.picture) {
        auto pass = std::make_unique<ToneMappingPass>(
            sceneColorRT, bloomChain->GetOutputRT(), gbufferManager, screenTargets.picture);
        toneMappingPass = pass.get(); // borrowed for the Debug panel's bloom sliders
        // The active scene pushed its bloom grade during SetScene(), before this pass existed.
        toneMappingPass->SetBloomIntensity(bloomIntensity);
        renderGraph.AddPass(std::move(pass));
        renderGraph.AddPass(std::make_unique<AntialiasPass>(screenTargets.picture, swapChain));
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
    if (instanceWorldCursor >= kInstanceWorldCapacity)
    {
        static bool warned = false;
        if (!warned)
        {
            ZNLOG_WARN(LogChannel::Render,
                "Instance world buffer capacity (%u) reached - clamping. Increase kInstanceWorldCapacity.",
                kInstanceWorldCapacity);
            warned = true;
        }
        count = 0;
    }
    else if (instanceWorldCursor + count > kInstanceWorldCapacity)
    {
        count = kInstanceWorldCapacity - instanceWorldCursor;
    }

    const uint32 offset = instanceWorldCursor;
    if (count > 0)
    {
        memcpy(static_cast<uint8_t*>(instanceWorldMapped) + offset * sizeof(ZNMatrix4),
               worlds, count * sizeof(ZNMatrix4));
        instanceWorldCursor += count;
    }

    const uint32 srvIndex = instanceWorldSrvIndex % kMaxInstanceBatchesPerFrame;
    instanceWorldSrvIndex++;

    const UINT incSize = device->Device()->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
    D3D12_CPU_DESCRIPTOR_HANDLE handle = instanceWorldSrvHeap->GetCPUDescriptorHandleForHeapStart();
    handle.ptr += static_cast<SIZE_T>(srvIndex) * incSize;

    D3D12_SHADER_RESOURCE_VIEW_DESC srvDesc = {};
    srvDesc.Format                     = DXGI_FORMAT_UNKNOWN;
    srvDesc.ViewDimension               = D3D12_SRV_DIMENSION_BUFFER;
    srvDesc.Shader4ComponentMapping     = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
    srvDesc.Buffer.FirstElement         = offset;
    srvDesc.Buffer.NumElements          = count;
    srvDesc.Buffer.StructureByteStride  = sizeof(ZNMatrix4);
    device->Device()->CreateShaderResourceView(instanceWorldBuffer.Get(), &srvDesc, handle);

    return handle;
}

void CommandQueue::RefreshGBufferResources()
{
    if (!gbufferManager || !renderGraphBuilt) return;

    // After GBufferManager::Resize() the old D3D12 resources are released and new ones created.
    // Re-import so the RenderGraph state tracker points at the new resources.
    renderGraph.Import("GBuf_BaseColor", gbufferManager->GetBaseColorResource(), D3D12_RESOURCE_STATE_RENDER_TARGET);
    renderGraph.Import("GBuf_Normal",    gbufferManager->GetNormalResource(),    D3D12_RESOURCE_STATE_RENDER_TARGET);
    renderGraph.Import("GBuf_DepthCopy", gbufferManager->GetDepthCopyResource(), D3D12_RESOURCE_STATE_RENDER_TARGET);
    renderGraph.Import("GBuf_WorldPos",  gbufferManager->GetWorldPosResource(),  D3D12_RESOURCE_STATE_RENDER_TARGET);
    renderGraph.Import("GBuf_ARM",       gbufferManager->GetARMResource(),       D3D12_RESOURCE_STATE_RENDER_TARGET);
    renderGraph.Import("GBuf_Emissive",  gbufferManager->GetEmissiveResource(),  D3D12_RESOURCE_STATE_RENDER_TARGET);
}

void CommandQueue::RefreshSceneColorResource()
{
    if (!sceneColorRT || !renderGraphBuilt) return;

    // After RenderTexture::Resize() the old D3D12 resource is released and a new one created.
    renderGraph.Import("SceneColor", sceneColorRT->GetResource(), D3D12_RESOURCE_STATE_RENDER_TARGET);
}

void CommandQueue::ImportScreenTargets()
{
    if (!screenTargets.picture)
        return;
    renderGraph.Import("OcclusionRaw", screenTargets.occlusionRaw->GetResource(), D3D12_RESOURCE_STATE_RENDER_TARGET);
    renderGraph.Import("Occlusion", screenTargets.occlusion->GetResource(), D3D12_RESOURCE_STATE_RENDER_TARGET);
    renderGraph.Import("SceneCopy", screenTargets.sceneCopy->GetResource(), D3D12_RESOURCE_STATE_RENDER_TARGET);
    renderGraph.Import("Picture", screenTargets.picture->GetResource(), D3D12_RESOURCE_STATE_RENDER_TARGET);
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

void CommandQueue::RefreshBloomChainResource()
{
    if (!bloomChain || !renderGraphBuilt) return;

    // After BloomChain::Resize() mip0's old D3D12 resource is released and a new one created.
    renderGraph.Import("Bloom", bloomChain->GetOutputResource(), D3D12_RESOURCE_STATE_RENDER_TARGET);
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

    instanceWorldCursor   = 0;
    instanceWorldSrvIndex = 0;

    // Update back buffer pointer — it changes every frame after SwapIndex()
    renderGraph.UpdateResource("BackBuffer", swapChain->GetBackRTVBuffer().Get());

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
    return bloomChain ? bloomChain->GetThreshold() : 0.0f;
}

void CommandQueue::SetBloomThreshold(float t)
{
    if (bloomChain) bloomChain->SetThreshold(t);
}

float CommandQueue::GetBloomIntensity() const
{
    return bloomIntensity;
}

void CommandQueue::SetBloomIntensity(float i)
{
    bloomIntensity = i;
    if (toneMappingPass) toneMappingPass->SetBloomIntensity(i);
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
