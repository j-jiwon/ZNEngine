#pragma once
#include "ZNFramework/Graphics/Platform/Direct3D12/RenderGraph.h"
#include <functional>

namespace ZNFramework {

// Puts an effect of Graphics/Effects into the render graph. RenderCommands looks after the states of the
// textures itself.
class EffectPass : public RenderPass {
public:
    EffectPass(std::string name, std::function<void()> draw)
        : RenderPass(std::move(name)), draw(std::move(draw)) {}

    void Execute(ID3D12GraphicsCommandList*, RenderGraph&) override { draw(); }

private:
    std::function<void()> draw;
};

} // namespace ZNFramework
