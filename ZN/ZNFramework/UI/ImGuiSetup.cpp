#include "ImGuiSetup.h"
#include <imgui.h>
#include <imgui_internal.h>

namespace
{
	// A hard shadow below and to the right of every window that has a border, and lines around scroll bars.
	void DrawEdges(ImGuiContext* context, ImGuiContextHook*)
	{
		constexpr float kDepth = 2.0f;
		for (ImGuiWindow* window : context->Windows)
		{
			if (!window->Active || window->Hidden)
				continue;
			const ImU32 black = IM_COL32(0, 0, 0, 255);
			window->DrawList->PushClipRectFullScreen();
			if (window->ScrollbarY && !(window->Flags & ImGuiWindowFlags_ChildWindow))   // a child may be scrolled out of sight
			{
				const ImRect track = ImGui::GetWindowScrollbarRect(window, ImGuiAxis_Y);
				window->DrawList->AddRectFilled(track.Min, ImVec2(track.Min.x + 1.0f, track.Max.y), black);
			}
			const bool inside = (window->Flags & ImGuiWindowFlags_ChildWindow) && !(window->Flags & ImGuiWindowFlags_Popup);
			if (!inside && window->WindowBorderSize > 0.0f)
			{
				const ImRect box = window->Rect();
				window->DrawList->AddRectFilled(ImVec2(box.Max.x, box.Min.y + kDepth), ImVec2(box.Max.x + kDepth, box.Max.y + kDepth), black);
				window->DrawList->AddRectFilled(ImVec2(box.Min.x + kDepth, box.Max.y), ImVec2(box.Max.x, box.Max.y + kDepth), black);
			}
			window->DrawList->PopClipRect();
		}
	}
}

void ZNFramework::SetUpImGui(const std::filesystem::path& font, float raise)
{
	IMGUI_CHECKVERSION();
	ImGui::CreateContext();
	ImGuiIO& io = ImGui::GetIO();
	io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
	io.ConfigWindowsMoveFromTitleBarOnly = true;

	ImGui::StyleColorsLight();
	ImGuiStyle& style = ImGui::GetStyle();
	style.WindowPadding = ImVec2(12.0f, 9.0f);
	style.FramePadding = ImVec2(8.0f, 2.0f);
	style.ItemSpacing = ImVec2(6.0f, 5.0f);
	style.CellPadding = ImVec2(4.0f, 2.0f);
	style.WindowRounding = style.PopupRounding = style.ChildRounding = style.ScrollbarRounding = style.GrabRounding = 0.0f;
	style.FrameRounding = 4.0f;
	style.WindowBorderSize = style.PopupBorderSize = style.FrameBorderSize = 1.0f;
	style.GrabMinSize = 4.0f;
	style.ScrollbarSize = 13.0f;
	style.AntiAliasedLines = style.AntiAliasedFill = false;   // corners made of dots too

	const auto gray = [](float value) { return ImVec4(value, value, value, 1.0f); };
	const ImVec4 none(0.0f, 0.0f, 0.0f, 0.0f), pale(0.80f, 0.80f, 1.0f, 1.0f), lavender(0.60f, 0.60f, 0.80f, 1.0f);
	ImVec4* color = style.Colors;
	color[ImGuiCol_Text] = color[ImGuiCol_Border] = color[ImGuiCol_CheckMark] = gray(0.0f);
	color[ImGuiCol_TextDisabled] = gray(0.30f);
	color[ImGuiCol_WindowBg] = gray(0.867f);
	color[ImGuiCol_TitleBg] = color[ImGuiCol_TitleBgActive] = gray(0.933f);
	color[ImGuiCol_PopupBg] = color[ImGuiCol_FrameBg] = color[ImGuiCol_Button] = color[ImGuiCol_CheckboxSelectedBg] = gray(1.0f);
	color[ImGuiCol_ChildBg] = color[ImGuiCol_BorderShadow] = none;
	color[ImGuiCol_FrameBgHovered] = color[ImGuiCol_ButtonHovered] = gray(0.94f);
	color[ImGuiCol_FrameBgActive] = color[ImGuiCol_ButtonActive] = gray(0.70f);
	color[ImGuiCol_Header] = color[ImGuiCol_HeaderActive] = color[ImGuiCol_TextSelectedBg] = lavender;
	color[ImGuiCol_HeaderHovered] = pale;
	color[ImGuiCol_PlotHistogram] = lavender;   // what is filled
	color[ImGuiCol_SliderGrab] = color[ImGuiCol_SliderGrabActive] = lavender;
	color[ImGuiCol_ScrollbarBg] = gray(0.75f);
	color[ImGuiCol_ScrollbarGrab] = lavender;
	color[ImGuiCol_ScrollbarGrabHovered] = color[ImGuiCol_ScrollbarGrabActive] = ImVec4(0.45f, 0.45f, 0.68f, 1.0f);
	color[ImGuiCol_Separator] = gray(0.55f);
	color[ImGuiCol_TableHeaderBg] = gray(0.933f);
	color[ImGuiCol_NavCursor] = ImVec4(0.45f, 0.45f, 0.68f, 1.0f);

	ImGuiContextHook edges;
	edges.Type = ImGuiContextHookType_EndFramePre;
	edges.Callback = DrawEdges;
	ImGui::AddContextHook(ImGui::GetCurrentContext(), &edges);

	ImFontConfig letters;
	letters.GlyphOffset.y = -raise;
	std::error_code error;
	if (!std::filesystem::exists(font, error) || !io.Fonts->AddFontFromFileTTF(font.string().c_str(), 19.0f, &letters))
		io.Fonts->AddFontDefault();
}
