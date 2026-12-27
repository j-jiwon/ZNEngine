#include "OcclusionPass.h"
#include "../DirectionalLight.h"
#include "../GBufferManager.h"
#include "../RenderTexture.h"
#include "../ShadowMap.h"
#include "ZNFramework.h"

using namespace ZNFramework;

namespace
{
    // Must match cbOcclusion in occlusion.hlsli.
    struct OcclusionCB
    {
        ZNMatrix4 view, projection, lightViewProj;
        float cameraPosition[3];
        float shadowMapSize;
        float toLight[3];
        float padding;
    };
    static_assert(sizeof(OcclusionCB) == 224);
}

OcclusionPass::OcclusionPass(GBufferManager* gbuffer, ShadowMap* shadowMap, RenderTexture* raw, RenderTexture* smooth)
    : RenderPass("Occlusion")
    , gbuffer(gbuffer), shadowMap(shadowMap), raw(raw), smooth(smooth)
    , find(L"occlusion.hlsli", raw->GetColorFormat(), sizeof(OcclusionCB))
    , blur(L"occlusion_blur.hlsli", smooth->GetColorFormat(), 4 * sizeof(float))
{}

void OcclusionPass::Execute(ID3D12GraphicsCommandList* cmd, RenderGraph& rg)
{
    const ZNGraphicsContext& context = ZNGraphicsContext::GetInstance();
    ZNCamera* camera = context.GetCamera();
    if (!camera)
        return;

    OcclusionCB cb = {};
    cb.view = camera->ViewMatrix();
    cb.projection = camera->ProjectionMatrix();
    const ZNVector3 position = camera->GetPosition();
    memcpy(cb.cameraPosition, &position, sizeof(cb.cameraPosition));
    if (auto* sun = dynamic_cast<Platform::Direct3D::DirectionalLight*>(context.GetDirectionalLight()))
    {
        const ZNVector3 direction = sun->GetDirection();
        cb.toLight[0] = -direction.x;
        cb.toLight[1] = -direction.y;
        cb.toLight[2] = -direction.z;
        cb.lightViewProj = sun->GetLightViewProjectionMatrix();
        cb.shadowMapSize = shadowMap ? static_cast<float>(shadowMap->GetWidth()) : 0.0f;
    }

    rg.Transition(cmd, rg.GetResource("OcclusionRaw"), D3D12_RESOURCE_STATE_RENDER_TARGET);
    find.Draw(cmd, raw->GetRTV(), raw->GetWidth(), raw->GetHeight(),
              { gbuffer->GetWorldPosSRV(), gbuffer->GetNormalSRV(), shadowMap ? shadowMap->GetSRV() : gbuffer->GetDepthCopySRV() }, &cb);

    rg.Transition(cmd, rg.GetResource("OcclusionRaw"), D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
    rg.Transition(cmd, rg.GetResource("Occlusion"), D3D12_RESOURCE_STATE_RENDER_TARGET);
    const float eye[4] = { position.x, position.y, position.z, 0.0f };
    blur.Draw(cmd, smooth->GetRTV(), smooth->GetWidth(), smooth->GetHeight(),
              { raw->GetSRVCpuHandle(), gbuffer->GetWorldPosSRV(), gbuffer->GetNormalSRV() }, eye);
    rg.Transition(cmd, rg.GetResource("Occlusion"), D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
}
