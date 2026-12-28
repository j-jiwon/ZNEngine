#include "RendererSetup.h"
#include "ZNFramework.h"
#include "ZNFramework/Graphics/Platform/GraphicsAPI.h"
#include "Shader.h"
#include "CommandQueue.h"
#include "GBufferManager.h"
#include "RenderTexture.h"
#include "ZNFramework/Graphics/Effects/ZNAntialias.h"
#include "ZNFramework/Graphics/Effects/ZNBloom.h"
#include "ZNFramework/Graphics/Effects/ZNDrawing.h"
#include "ZNFramework/Graphics/Effects/ZNImageLight.h"
#include "ZNFramework/Graphics/Effects/ZNLampShadows.h"
#include "ZNFramework/Graphics/Effects/ZNLighting.h"
#include "ZNFramework/Graphics/Effects/ZNOcclusion.h"
#include "ZNFramework/Graphics/Effects/ZNSky.h"
#include "ZNFramework/Graphics/Effects/ZNToneMapping.h"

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

    RenderTexture* shadowMap = new RenderTexture();
    shadowMap->Init(2048, 2048, DXGI_FORMAT_UNKNOWN);   // only depth
    queue.SetShadowMap(shadowMap);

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
    targets.drawnPicture = createTarget(DXGI_FORMAT_R8G8B8A8_UNORM);
    queue.SetScreenTargets(targets);

    Effects effects;
    effects.lampShadows = new ZNLampShadows();
    effects.imageLight = new ZNImageLight();
    effects.occlusion = new ZNOcclusion(width, height);
    effects.lighting = new ZNLighting();
    effects.sky = new ZNSky();
    effects.bloom = new ZNBloom(width, height);
    effects.toneMapping = new ZNToneMapping();
    effects.drawing = new ZNDrawing();
    effects.antialias = new ZNAntialias();
    queue.SetEffects(effects);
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
        for (RenderTexture* target : { targets.sceneCopy, targets.picture, targets.drawnPicture })
            target->Resize(width, height);
        queue.ImportScreenTargets();
    }

    if (ZNBloom* bloom = queue.GetEffects().bloom)
        bloom->Resize(width, height);
    if (ZNOcclusion* occlusion = queue.GetEffects().occlusion)
        occlusion->Resize(width, height);
    queue.ImportEffects();
}
