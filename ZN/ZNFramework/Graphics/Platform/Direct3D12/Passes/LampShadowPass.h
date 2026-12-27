#pragma once
#include "ZNFramework/Graphics/Platform/Direct3D12/RenderGraph.h"
#include <functional>

namespace ZNFramework {

// Draws the shadows of the lamps that need new ones (LampShadows, which also keeps track of its texture).
class LampShadowPass : public RenderPass {
public:
    explicit LampShadowPass(std::function<void()> cb) : RenderPass("LampShadow"), renderCb(std::move(cb)) {}

    void Execute(ID3D12GraphicsCommandList*, RenderGraph&) override { renderCb(); }

private:
    std::function<void()> renderCb;
};

} // namespace ZNFramework
