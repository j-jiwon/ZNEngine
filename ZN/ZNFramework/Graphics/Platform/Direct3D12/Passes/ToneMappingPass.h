#pragma once
#include "PostProcessPass.h"
#include "../ScreenEffect.h"

namespace ZNFramework {

class GBufferManager;
class RenderTexture;

// Turns the lit HDR SceneColor into the picture of the display: the water when the camera is in it, the
// bloom mip chain, ACES filmic tone mapping and gamma correction.
class ToneMappingPass : public PostProcessPass {
public:
    ToneMappingPass(RenderTexture* sceneColor, RenderTexture* bloom, GBufferManager* gbuffer, RenderTexture* picture);

    void  SetBloomIntensity(float intensity) { bloomIntensity = intensity; }
    float GetBloomIntensity() const          { return bloomIntensity; }

protected:
    void Draw(ID3D12GraphicsCommandList* cmd, RenderGraph& rg,
             const std::vector<RGResource*>& inputs, RGResource* output) override;

private:
    RenderTexture*  sceneColor;
    RenderTexture*  bloom;
    GBufferManager* gbuffer;
    RenderTexture*  picture;
    ScreenEffect    effect;

    // How much of the bloom chain is added back before ACES. Overridden per scene by
    // ZNScene::ApplyBloom, and tunable live from the Debug panel's Bloom section.
    float bloomIntensity = 0.35f;
};

} // namespace ZNFramework
