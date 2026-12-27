#pragma once
#include "../RenderGraph.h"
#include "../ScreenEffect.h"

namespace ZNFramework {

class GBufferManager;
class RenderTexture;
class ShadowMap;

// Finds what darkens each pixel, for the lighting pass: how closed in it is, and how much of the sun
// reaches it (occlusion.hlsli). Then evens out the noise of the few samples (occlusion_blur.hlsli).
class OcclusionPass : public RenderPass {
public:
    OcclusionPass(GBufferManager* gbuffer, ShadowMap* shadowMap, RenderTexture* raw, RenderTexture* smooth);
    void Execute(ID3D12GraphicsCommandList* cmd, RenderGraph& rg) override;

private:
    GBufferManager* gbuffer;
    ShadowMap*      shadowMap;
    RenderTexture*  raw;      // "OcclusionRaw" in the graph
    RenderTexture*  smooth;   // "Occlusion"
    ScreenEffect    find;
    ScreenEffect    blur;
};

} // namespace ZNFramework
