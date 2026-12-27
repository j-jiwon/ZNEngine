#ifdef _WIN32
#include "GBufferPreview.h"
#include "ZNFramework.h"
#include "ZNFramework/UI/ImGuiAnchor.h"
#include "ZNFramework/Graphics/Platform/Direct3D12/CommandQueue.h"
#include "ZNFramework/Graphics/Platform/Direct3D12/GBufferManager.h"
#include "ZNFramework/Graphics/Platform/Direct3D12/ShadowMap.h"
#include "imgui.h"
#include <algorithm>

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

    // A strip along the bottom, as wide as the window. The app keeps its panels above it, and
    // finds it by its name.
    constexpr float kMargin = 10.0f, kCount = 7.0f;
    const ImGuiStyle& style = ImGui::GetStyle();
    const float room = ImGui::GetMainViewport()->WorkSize.x - 2.0f * (kMargin + style.WindowPadding.x) - (kCount - 1.0f) * style.ItemSpacing.x;
    const float width = std::clamp(room / kCount, 40.0f, 240.0f);
    const ImVec2 thumbSize(width, width * 9.0f / 16.0f);
    AnchorNextWindow(UICorner::BottomLeft, ImVec2(0.0f, 0.0f), kMargin);
    ImGui::Begin("G-buffer", nullptr, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings
        | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoFocusOnAppearing);
    bool first = true;
    auto thumb = [&](const char* label, ImTextureID tex) {
        if (!first)
            ImGui::SameLine();
        first = false;
        ImGui::BeginGroup();
        ImGui::TextDisabled("%s", label);
        ImGui::Image(tex, thumbSize);
        ImGui::EndGroup();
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
