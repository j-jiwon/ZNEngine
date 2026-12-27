#pragma once
#include "../RenderGraph.h"
#include "Graphics/Effects/ZNBloom.h"

namespace ZNFramework {

// Puts ZNBloom into the render graph: from "SceneColor" to "Bloom", for ToneMappingPass.
class BloomPass : public RenderPass {
public:
    BloomPass(ZNRenderCommands& commands, ZNRenderTexture& sceneColor, ZNBloom& bloom)
        : RenderPass("Bloom"), commands(commands), sceneColor(sceneColor), bloom(bloom) {}

    void Execute(ID3D12GraphicsCommandList*, RenderGraph&) override { bloom.Draw(commands, sceneColor); }

private:
    ZNRenderCommands& commands;
    ZNRenderTexture&  sceneColor;
    ZNBloom&          bloom;
};

} // namespace ZNFramework
