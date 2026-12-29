#include "GBufferPreview.h"
#include "ImGuiAnchor.h"
#include "ZNFramework/Graphics/Effects/ZNLighting.h"
#include "ZNFramework/Graphics/Platform/GraphicsAPI.h"
#include "ZNFramework/Scene/ZNSceneDrawer.h"
#include <imgui.h>
#include <algorithm>

using namespace ZNFramework;

void ZNFramework::DrawGBufferPreview(const ZNSceneDrawer& drawer)
{
	const SurfaceTextures surfaces = drawer.GetSurfaces();
	const struct { const char* name; ZNRenderTexture& texture; } pictures[] = {
		{ "BaseColor", surfaces.baseColor },
		{ "Normal",    surfaces.normal },
		{ "WorldPos",  surfaces.worldPosition },
		{ "ARM",       surfaces.arm },
		{ "Emissive",  surfaces.emissive },
		{ "Depth",     surfaces.depth },
		{ "Shadow",    drawer.GetShadowMap() } };
	const int count = static_cast<int>(std::size(pictures));

	// Along the bottom, as wide as the window. The app keeps its panels above it, and finds it by its name.
	constexpr float kMargin = 10.0f;
	const ImGuiStyle& style = ImGui::GetStyle();
	const float room = ImGui::GetMainViewport()->WorkSize.x - 2.0f * (kMargin + style.WindowPadding.x) - (count - 1) * style.ItemSpacing.x;
	const float width = std::clamp(room / count, 40.0f, 240.0f);
	AnchorNextWindow(UICorner::BottomLeft, ImVec2(0.0f, 0.0f), kMargin);
	ImGui::Begin("G-buffer", nullptr, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings
		| ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoFocusOnAppearing);
	for (int i = 0; i < count; ++i)
	{
		if (i > 0)
			ImGui::SameLine();
		ImGui::BeginGroup();
		ImGui::TextDisabled("%s", pictures[i].name);
		ImGui::Image(static_cast<ImTextureID>(Platform::GetUIImage(pictures[i].texture, i + 1)), ImVec2(width, width * 9.0f / 16.0f));   // places 1 to 7 are the engine's
		ImGui::EndGroup();
	}
	ImGui::End();
}
