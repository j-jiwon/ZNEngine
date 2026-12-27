#include "RendererSetup.h"
#include "ZNFramework.h"
#include "ZNFramework/Graphics/Platform/GraphicsAPI.h"
#include "Shader.h"
#include "CommandQueue.h"
#include "GBufferManager.h"
#include "RenderTexture.h"
#include "ZNFramework/Graphics/Effects/ZNAntialias.h"
#include "ZNFramework/Graphics/Effects/ZNBloom.h"
#include "ZNFramework/Graphics/Effects/ZNOcclusion.h"
#include "ZNFramework/Graphics/Effects/ZNToneMapping.h"
#include "IBLBaker.h"
#include "SkyboxRenderer.h"
#include "DeferredLightingPass.h"
#include "ShadowMap.h"
#include "LampShadows.h"

using namespace ZNFramework;

namespace
{
    // Must match GBufferManager's targets exactly, or the PSO leaves trailing slots as UNKNOWN while
    // GBufferPass binds 6 RTVs and gbuffer.hlsli writes 6 SV_Targets. That mismatch floods the debug
    // layer ("render target format in slot N does not match") and makes those writes unreliable
    // (spec: writes past the PSO's RTV count are discarded).
    const DXGI_FORMAT kGBufferFormats[] = {
        DXGI_FORMAT_R8G8B8A8_UNORM,      // 0 Base Color
        DXGI_FORMAT_R16G16B16A16_FLOAT,  // 1 World Normal
        DXGI_FORMAT_R32_FLOAT,           // 2 Depth copy
        DXGI_FORMAT_R16G16B16A16_FLOAT,  // 3 World Position
        DXGI_FORMAT_R8G8B8A8_UNORM,      // 4 ARM (AO / Roughness / Metallic)
        DXGI_FORMAT_R11G11B10_FLOAT      // 5 Emissive
    };

    ZNShader* LoadShader(const wchar_t* fileName)
    {
        ZNShader* shader = Platform::CreateShader();
        shader->Load(GetResourcePath() / L"Shaders" / fileName);
        return shader;
    }

    ZNShader* LoadShader(const wchar_t* fileName, uint32 targetCount, const DXGI_FORMAT* formats)
    {
        ZNShader* shader = LoadShader(fileName);
        if (Shader* d3dShader = dynamic_cast<Shader*>(shader))
            d3dShader->SetRenderTargetFormats(targetCount, formats);
        return shader;
    }
}

ZNShader* RendererSetup::LoadShaders()
{
    ZNGraphicsContext& context = ZNGraphicsContext::GetInstance();

    // The *_instanced variants read the world matrix from a per-instance StructuredBuffer instead of
    // a constant buffer (see ZNScene::BuildMeshBatches). Shadow shaders write depth only.
    ZNShader* shadowDepth = LoadShader(L"shadow_depth.hlsli", 0, nullptr);
    context.SetShadowInstancedShader(LoadShader(L"shadow_depth_instanced.hlsli", 0, nullptr));

    context.SetGBufferShader(LoadShader(L"gbuffer.hlsli", _countof(kGBufferFormats), kGBufferFormats));
    context.SetGBufferInstancedShader(LoadShader(L"gbuffer_instanced.hlsli", _countof(kGBufferFormats), kGBufferFormats));

    ZNShader* front = LoadShader(L"gbuffer.hlsli", _countof(kGBufferFormats), kGBufferFormats);
    ZNShader* frontInstanced = LoadShader(L"gbuffer_instanced.hlsli", _countof(kGBufferFormats), kGBufferFormats);
    front->HideBackFaces();
    frontInstanced->HideBackFaces();
    context.SetGBufferFrontShaders(front, frontInstanced);

    return shadowDepth;
}

void RendererSetup::CreateResources(CommandQueue& queue, uint32 width, uint32 height)
{
    GBufferManager* gbuffer = new GBufferManager();
    gbuffer->Init(width, height);
    queue.SetGBufferManager(gbuffer);

    DeferredLightingPass* lighting = new DeferredLightingPass();
    lighting->Init();
    queue.SetDeferredLightingPass(lighting);

    ShadowMap* shadowMap = new ShadowMap();
    shadowMap->Init(2048, 2048);
    queue.SetShadowMap(shadowMap);

    LampShadows* lampShadows = new LampShadows();
    lampShadows->Init();
    queue.SetLampShadows(lampShadows);

    // Deferred lighting output, tone-mapped later
    RenderTexture* sceneColor = new RenderTexture();
    sceneColor->Init(width, height, DXGI_FORMAT_R16G16B16A16_FLOAT);
    queue.SetSceneColorRT(sceneColor);

    const auto createTarget = [&](DXGI_FORMAT format) {
        RenderTexture* target = new RenderTexture();
        target->Init(width, height, format, DXGI_FORMAT_UNKNOWN);
        return target;
    };
    ScreenTargets targets;
    targets.sceneCopy = createTarget(DXGI_FORMAT_R16G16B16A16_FLOAT);
    targets.picture = createTarget(DXGI_FORMAT_R8G8B8A8_UNORM);
    queue.SetScreenTargets(targets);

    queue.SetOcclusion(new ZNOcclusion(width, height));
    queue.SetBloom(new ZNBloom(width, height));
    queue.SetToneMapping(new ZNToneMapping());
    queue.SetAntialias(new ZNAntialias());

    // Fixed small resolutions independent of window size, so no resize needed.
    IBLBaker* ibl = new IBLBaker();
    ibl->Init();
    queue.SetIBLBaker(ibl);

    // DrawResolve() takes width/height as call parameters, so no resize needed.
    SkyboxRenderer* skybox = new SkyboxRenderer();
    skybox->Init();
    queue.SetSkyboxRenderer(skybox);
}

void RendererSetup::ResizeResources(CommandQueue& queue, uint32 width, uint32 height)
{
    if (GBufferManager* gbuffer = queue.GetGBufferManager())
    {
        gbuffer->Resize(width, height);
        queue.NotifyGBufferResized();
    }

    if (RenderTexture* sceneColor = queue.GetSceneColorRT())
    {
        sceneColor->Resize(width, height);
        queue.RefreshSceneColorResource();
    }

    const ScreenTargets& targets = queue.GetScreenTargets();
    if (targets.picture)
    {
        for (RenderTexture* target : { targets.sceneCopy, targets.picture })
            target->Resize(width, height);
        queue.ImportScreenTargets();
    }

    if (ZNBloom* bloom = queue.GetBloom())
        bloom->Resize(width, height);
    if (ZNOcclusion* occlusion = queue.GetOcclusion())
        occlusion->Resize(width, height);
    queue.ImportEffects();
}
