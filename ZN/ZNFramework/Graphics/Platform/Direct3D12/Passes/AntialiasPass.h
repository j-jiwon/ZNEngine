#pragma once
#include "PostProcessPass.h"
#include "../RenderTexture.h"
#include "../ScreenEffect.h"
#include "../SwapChain.h"

namespace ZNFramework {

// Smooths edges of the finished picture, on its way to the back buffer. Before the UI, whose text is
// smooth already.
class AntialiasPass : public PostProcessPass {
public:
    AntialiasPass(RenderTexture* picture, SwapChain* swapChain)
        : PostProcessPass("Antialias", { "Picture" }, "BackBuffer")
        , picture(picture), swapChain(swapChain), effect(L"antialias.hlsli", DXGI_FORMAT_R8G8B8A8_UNORM)
    {}

protected:
    void Draw(ID3D12GraphicsCommandList* cmd, RenderGraph&, const std::vector<RGResource*>&, RGResource*) override {
        effect.Draw(cmd, swapChain->GetBackRTV(), swapChain->Width(), swapChain->Height(), { picture->GetSRVCpuHandle() });
    }

private:
    RenderTexture* picture;
    SwapChain*     swapChain;
    ScreenEffect   effect;
};

} // namespace ZNFramework
