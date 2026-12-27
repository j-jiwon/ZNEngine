#pragma once
#include "ZNFramework/Graphics/ZNCommandQueue.h"
#include "D3D12Utils.h"
#include "RenderCommands.h"
#include "RenderGraph.h"
#include "RenderTexture.h"
#include "CubeRenderTexture.h"
#include <functional>
#include <memory>
#include <vector>
#include <string>

namespace ZNFramework {

class GraphicsDevice;
class SwapChain;
class GBufferManager;
class DeferredLightingPass;
class ShadowMap;
class LampShadows;
class ZNBloom;
class ZNOcclusion;
class ZNToneMapping;
class ZNAntialias;
class IBLBaker;
class SkyboxRenderer;
class ZNCamera;
class ZNMatrix4;
namespace Platform::Direct3D { class ImGuiLayer; }

// Window-sized textures between the passes.
struct ScreenTargets
{
    RenderTexture* sceneCopy    = nullptr;   // SceneColor before water is drawn into it
    RenderTexture* picture      = nullptr;   // tone mapped, before ZNAntialias
};

class CommandQueue : public ZNCommandQueue
{
public:
    CommandQueue() = default;
    ~CommandQueue() noexcept = default;

    void Init(class ZNSwapChain* inSwapChain) override;
    void RenderBegin() override;
    void RenderEnd() override;
    void FlushResourceQueue() override;
    void WaitSync() override;

    ID3D12CommandQueue*        Queue()               const { return queue.Get(); }
    ID3D12GraphicsCommandList* CommandList()               { return commandList.Get(); }
    ID3D12GraphicsCommandList* ResourceCommandList()       { return resourceCommandList.Get(); }

    float GetGpuFrameTimeMs() const override { return gpuFrameTimeMs; }
    const std::vector<GpuPassTiming>& GetGpuPassTimings() const override { return passGpuTimings; }

    GBufferManager*       GetGBufferManager()    { return gbufferManager; }
    ShadowMap*            GetShadowMap()         { return shadowMap; }
    LampShadows*          GetLampShadows()       { return lampShadows; }
    RenderTexture*        GetSceneColorRT()      { return sceneColorRT; }
    ZNBloom*              GetBloom()             { return bloom; }
    ZNOcclusion*          GetOcclusion()         { return occlusion; }
    IBLBaker*             GetIBLBaker()          { return iblBaker; }
    SkyboxRenderer*       GetSkyboxRenderer()    { return skyboxRenderer; }

    void SetGBufferManager(GBufferManager* manager)            { gbufferManager = manager; }
    void SetDeferredLightingPass(DeferredLightingPass* pass)   { deferredLightingPass = pass; }
    void SetShadowMap(ShadowMap* shadow)                       { shadowMap = shadow; }
    void SetLampShadows(LampShadows* shadows)                  { lampShadows = shadows; }
    void SetSceneColorRT(RenderTexture* rt)                    { sceneColorRT = rt; }
    void SetScreenTargets(const ScreenTargets& targets)        { screenTargets = targets; }
    const ScreenTargets& GetScreenTargets() const              { return screenTargets; }
    void SetBloom(ZNBloom* inBloom)                            { bloom = inBloom; }
    void SetOcclusion(ZNOcclusion* effect)                     { occlusion = effect; }
    void SetToneMapping(ZNToneMapping* effect)                 { toneMapping = effect; }
    void SetAntialias(ZNAntialias* effect)                     { antialias = effect; }
    void SetIBLBaker(IBLBaker* baker)                          { iblBaker = baker; }
    void SetSkyboxRenderer(SkyboxRenderer* renderer)           { skyboxRenderer = renderer; }
    // How bright something has to be to glow, and how much of the glow is added.
    bool  HasBloomControls() const  override { return bloom != nullptr; }
    float GetBloomThreshold() const override;
    void  SetBloomThreshold(float t) override;
    float GetBloomIntensity() const override;
    void  SetBloomIntensity(float i) override;

    void SetShadowRenderCallback(std::function<void()> cb)     { shadowRenderCallback = std::move(cb); }
    void SetLampShadowRenderCallback(std::function<void()> cb) { lampShadowRenderCallback = std::move(cb); }
    void SetGBufferRenderCallback(std::function<void()> cb)    { gbufferRenderCallback = std::move(cb); }

    // Re-import SceneColor's resource pointer after a resize (resource is recreated)
    void RefreshSceneColorResource();

    // The same for the screen targets.
    void ImportScreenTargets();

    // For shaders that read the scene they are drawn into (ZNShader::ReadScene). Copies it at the first
    // call of a frame, so scenes without such a shader do not pay for it.
    D3D12_CPU_DESCRIPTOR_HANDLE CopySceneForReading();

    // The same for the results of the effects.
    void ImportEffects();

    bool IsForwardPass() const { return isForwardPass; }

    // Dedicated per-frame upload buffer for forward-pass point lights.
    // Called from Material::Bind() during forward pass rendering.
    D3D12_CPU_DESCRIPTOR_HANDLE UpdateFwdPointLightBuffer(const void* data, uint32 size);

    // Per-frame ring buffer for GBuffer instanced-draw world matrices (see Mesh::RenderInstanced).
    // Writes `count` row-major float4x4s at the next free offset and returns an SRV over just that
    // range; offsets never overlap within a frame since the whole command list is recorded before
    // any of it executes (no frame pipelining), so an earlier batch's region must stay untouched
    // until the GPU actually reads it.
    D3D12_CPU_DESCRIPTOR_HANDLE PushInstanceWorlds(const ZNMatrix4* worlds, uint32 count);
    // The same for structs of any size.
    D3D12_CPU_DESCRIPTOR_HANDLE PushBuffer(const void* data, uint32 stride, uint32 count);
    // Sized for the Stress-mode worst case (VehicleScene at x50 density): every batch is pushed
    // once per pass and all 7 passes -- shadow, 5 surround views, GBuffer -- now instance, so the
    // per-frame instance total is roughly 7x the on-screen instance count.
    static constexpr uint32 kInstanceWorldCapacity        = 65536; // total instances/frame, all batches
    static constexpr uint32 kMaxInstanceBatchesPerFrame    = 256;  // distinct (mesh, pass) batches/frame

    void ImportGBuffer();

    // Re-import GBuffer resource pointers after a resize (resources are recreated)
    void RefreshGBufferResources();

    // Kept for backwards compatibility; calls RefreshGBufferResources() internally
    void NotifyGBufferResized() { RefreshGBufferResources(); }

    RenderGraph& GetRenderGraph() { return renderGraph; }

    static constexpr uint32 kFwdPLBufSize = 512; // 256-aligned; fits 8 × 48B lights + 16B header

    // The passes for these are made by BuildRenderGraph, at the first frame.
    void AddOffscreenCamera(ZNCamera* camera, ZNRenderTexture* target, const std::string& name,
                            std::function<void()> draw) override;
    std::shared_ptr<ZNCubeTexture> AddCubemapCapture(const std::vector<ZNCamera*>& cameras, uint32 resolution,
                                                     const std::string& name, std::function<ZNCubeTexture*()> sky,
                                                     std::function<void(uint32 side)> draw) override;

    void   SetImGuiLayer(Platform::Direct3D::ImGuiLayer* layer);
    uint64 GetUIImage(const ZNRenderTexture& texture, int slot) override;

    // Used by the deferred lighting pass for reflections and IBL. Falls back to a black cube (no
    // reflection) when the scene has none.
    void SetEnvironment(const ZNCubeTexture* cube) override { environment = static_cast<const CubeTexture*>(cube); }
    bool HasEnvCubemap() const { return environment != nullptr; }
    D3D12_CPU_DESCRIPTOR_HANDLE GetEnvCubemapSRV() const { return environment ? environment->GetSRVCpuHandle() : D3D12_CPU_DESCRIPTOR_HANDLE{}; }

    // Visible background, separate from the reflections above: drawn where the depth buffer has no
    // geometry (see skybox_resolve.hlsli).
    void SetSkybox(const ZNCubeTexture* cube) override { skybox = static_cast<const CubeTexture*>(cube); }
    bool HasSkybox() const { return skybox != nullptr; }
    D3D12_CPU_DESCRIPTOR_HANDLE GetSkyboxSRV() const { return skybox ? skybox->GetSRVCpuHandle() : D3D12_CPU_DESCRIPTOR_HANDLE{}; }

private:
    void BuildRenderGraph();

    ComPtr<ID3D12CommandQueue>        queue;
    ComPtr<ID3D12CommandAllocator>    commandAllocator;
    ComPtr<ID3D12GraphicsCommandList> commandList;

    ComPtr<ID3D12CommandAllocator>    resourceCommandAllocator;
    ComPtr<ID3D12GraphicsCommandList> resourceCommandList;

    ComPtr<ID3D12Fence> fence;
    uint32              fenceValue = 0;
    HANDLE              fenceEvent = INVALID_HANDLE_VALUE;

    GraphicsDevice* device    = nullptr;
    SwapChain*      swapChain = nullptr;

    GBufferManager*        gbufferManager       = nullptr;
    DeferredLightingPass*  deferredLightingPass  = nullptr;
    ShadowMap*             shadowMap             = nullptr;
    LampShadows*           lampShadows           = nullptr;
    RenderTexture*         sceneColorRT          = nullptr;
    ScreenTargets          screenTargets;
    bool                   sceneCopied           = false;   // in this frame
    ZNBloom*               bloom                 = nullptr;
    ZNOcclusion*           occlusion             = nullptr;
    ZNToneMapping*         toneMapping           = nullptr;
    ZNAntialias*           antialias             = nullptr;
    IBLBaker*              iblBaker              = nullptr;
    SkyboxRenderer*        skyboxRenderer        = nullptr;

    struct OffscreenCameraEntry {
        ZNCamera*       camera;
        RenderTexture*  output;
        std::string     resourceName;
        std::function<void()> renderCb;
    };

    struct CubemapCaptureEntry {
        std::vector<ZNCamera*>      cams;
        std::shared_ptr<CubeRenderTexture> output;
        std::string                 resourceName;
        std::function<void(uint32)> renderCb;
    };

    Platform::Direct3D::ImGuiLayer* imguiLayer   = nullptr;
    ID3D12DescriptorHeap*           imguiSrvHeap = nullptr;

    std::function<void()> shadowRenderCallback;
    std::function<void()> lampShadowRenderCallback;
    std::function<void()> gbufferRenderCallback;
    std::vector<OffscreenCameraEntry> offscreenCameras;
    std::vector<CubemapCaptureEntry>  cubemapCaptures;

    const CubeTexture* environment = nullptr;
    const CubeTexture* skybox      = nullptr;

    // Dedicated forward-pass point light upload buffer (not shared with transform/material CB)
    ComPtr<ID3D12Resource>       fwdPointLightBuffer;
    void*                        fwdPointLightMapped    = nullptr;
    ComPtr<ID3D12DescriptorHeap> fwdPointLightCBVHeap;
    D3D12_CPU_DESCRIPTOR_HANDLE  fwdPointLightCBVHandle = {};

    bool isForwardPass    = false;
    bool renderGraphBuilt = false;
    bool isFirstFrame     = true;

    RenderCommands commands;
    RenderGraph renderGraph;

    // GPU timestamp query (whole frame)
    ComPtr<ID3D12QueryHeap> timestampQueryHeap;
    ComPtr<ID3D12Resource>  timestampReadbackBuffer;
    UINT64 timestampFrequency = 0;
    float  gpuFrameTimeMs     = 0.0f;

    // GPU timestamp query (per RenderGraph pass). Sized once passes are known — right after
    // BuildRenderGraph() on the first frame — since pass count/order is fixed after that.
    ComPtr<ID3D12QueryHeap>    passTimestampQueryHeap;
    ComPtr<ID3D12Resource>     passTimestampReadbackBuffer;
    std::vector<GpuPassTiming> passGpuTimings;

    // GBuffer instanced-draw world matrix ring buffer (see PushInstanceWorlds).
    ComPtr<ID3D12Resource>       instanceWorldBuffer;
    void*                        instanceWorldMapped   = nullptr;
    ComPtr<ID3D12DescriptorHeap> instanceWorldSrvHeap;  // non-shader-visible; copied via TableDescriptorHeap::SetSRV
    uint32                       instanceBytesUsed      = 0;
    uint32                       instanceWorldSrvIndex  = 0;
};

} // namespace ZNFramework
