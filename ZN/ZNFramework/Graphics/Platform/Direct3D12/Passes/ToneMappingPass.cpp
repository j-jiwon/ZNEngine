#include "ToneMappingPass.h"
#include "../GBufferManager.h"
#include "../RenderTexture.h"
#include "ZNFramework.h"

using namespace ZNFramework;

namespace
{
    // Must match cbToneMapping in tonemap.hlsli.
    struct ToneMapCB
    {
        float bloomIntensity;
        float time;
        float halfView[2];
        float waterColor[3];
        float waterDensity;
        float cameraPosition[3];
        float waterSurface;
        float cameraRight[3];
        float waterLight;
        float cameraUp[3];
        float padding0;
        float cameraForward[3];
        float padding1;
    };
    static_assert(sizeof(ToneMapCB) == 96);

    void Put(float (&to)[3], const ZNVector3& from)
    {
        to[0] = from.x;
        to[1] = from.y;
        to[2] = from.z;
    }
}

ToneMappingPass::ToneMappingPass(RenderTexture* sceneColor, RenderTexture* bloom, GBufferManager* gbuffer, RenderTexture* picture)
    : PostProcessPass("ToneMapping", { "SceneColor", "Bloom" }, "Picture")
    , sceneColor(sceneColor), bloom(bloom), gbuffer(gbuffer), picture(picture)
    , effect(L"tonemap.hlsli", picture->GetColorFormat(), sizeof(ToneMapCB))
{}

void ToneMappingPass::Draw(ID3D12GraphicsCommandList* cmd, RenderGraph& rg,
                          const std::vector<RGResource*>& inputs, RGResource* output)
{
    const ZNGraphicsContext& context = ZNGraphicsContext::GetInstance();
    ToneMapCB cb = {};
    cb.bloomIntensity = bloomIntensity;
    cb.time = context.GetWaterTime();

    const UnderWater& water = context.GetUnderWater();
    if (ZNCamera* camera = context.GetCamera(); camera && water.density > 0.0f)
    {
        const ZNMatrix4 projection = camera->ProjectionMatrix();
        cb.halfView[0] = 1.0f / projection.value[0];
        cb.halfView[1] = 1.0f / projection.value[5];
        Put(cb.waterColor, water.color);
        cb.waterDensity = water.density;
        cb.waterSurface = water.surface;
        Put(cb.cameraPosition, camera->GetPosition());
        Put(cb.cameraRight, camera->GetRight());
        Put(cb.cameraUp, camera->GetUp());
        Put(cb.cameraForward, camera->GetForward());
        if (ZNDirectionalLight* sun = context.GetDirectionalLight())
            cb.waterLight = 0.6f * sun->GetAmbientIntensity() + 0.3183f * sun->GetIntensity() * (std::max)(0.0f, -sun->GetDirection().y);
    }
    effect.Draw(cmd, picture->GetRTV(), picture->GetWidth(), picture->GetHeight(),
                { sceneColor->GetSRVCpuHandle(), bloom->GetSRVCpuHandle(), gbuffer->GetWorldPosSRV() }, &cb);
}
