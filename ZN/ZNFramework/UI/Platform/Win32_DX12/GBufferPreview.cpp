#ifdef _WIN32
#include "GBufferPreview.h"
#include "ZNFramework.h"
#include "ZNFramework/UI/ImGuiAnchor.h"
#include "ZNFramework/Graphics/Platform/Direct3D12/CommandQueue.h"
#include "ZNFramework/Graphics/Platform/Direct3D12/GBufferManager.h"
#include "ZNFramework/Graphics/Platform/Direct3D12/ShadowMap.h"
#include "imgui.h"

using namespace ZNFramework;

void Platform::Direct3D::DrawGBufferPreview(ImGuiLayer& layer, ID3D12Device* device, CommandQueue& queue)
{
    GBufferManager* gbufferMgr = queue.GetGBufferManager();
    ShadowMap* shadowMapPtr    = queue.GetShadowMap();

    // Refresh descriptors every frame so GBuffer resize is automatically reflected
    ImTextureID baseColorTexId = layer.SetTexture(device, gbufferMgr->GetBaseColorSRV(), 1);
    ImTextureID normalTexId    = layer.SetTexture(device, gbufferMgr->GetNormalSRV(), 2);
    ImTextureID worldPosTexId  = layer.SetTexture(device, gbufferMgr->GetWorldPosSRV(), 3);
    ImTextureID armTexId       = layer.SetTexture(device, gbufferMgr->GetARMSRV(), 4);
    ImTextureID depthTexId     = layer.SetGrayscaleTexture(device, gbufferMgr->GetDepthCopyResource(), DXGI_FORMAT_R32_FLOAT, 5);
    ImTextureID shadowTexId    = shadowMapPtr ? layer.SetGrayscaleTexture(device, shadowMapPtr->GetResource(), DXGI_FORMAT_R32_FLOAT, 6) : 0;
    ImTextureID emissiveTexId  = layer.SetTexture(device, gbufferMgr->GetEmissiveSRV(), 7);

    // Pinned to the top-right corner (re-computed every frame, so it hugs the corner
    // across window resize / maximize). Width matches the app's uniform panel width
    // (UILayout::PanelWidth = 240; kept in sync by hand since this window is engine-drawn).
    const float panelW = 240.0f;
    AnchorNextWindow(UICorner::TopRight, ImVec2(panelW, 0.0f), 10.0f);
    ImVec2 thumbSize(panelW - 40.0f, (panelW - 40.0f) * 9.0f / 16.0f);
    ImGui::Begin("GBuffer Preview");
    auto thumb = [&](const char* label, ImTextureID tex) {
        ImGui::Text("%s", label);
        ImGui::Image(tex, thumbSize);
    };
    thumb("BaseColor", baseColorTexId);
    thumb("Normal",    normalTexId);
    thumb("WorldPos",  worldPosTexId);
    thumb("ARM",       armTexId);
    thumb("Emissive",  emissiveTexId);
    thumb("Depth",     depthTexId);
    if (shadowTexId != 0)
        thumb("Shadow", shadowTexId);
    ImGui::End();
}
#endif
