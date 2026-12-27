#include "ImGuiSetup.h"
#include <imgui.h>

void ZNFramework::SetUpImGui(const std::filesystem::path& font)
{
	IMGUI_CHECKVERSION();
	ImGui::CreateContext();
	ImGuiIO& io = ImGui::GetIO();
	io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
	io.ConfigWindowsMoveFromTitleBarOnly = true;

	ImGui::StyleColorsDark();
	ImGuiStyle& style = ImGui::GetStyle();
	style.WindowPadding = ImVec2(14.0f, 12.0f);
	style.FramePadding = ImVec2(10.0f, 3.0f);
	style.ItemSpacing = ImVec2(8.0f, 6.0f);
	style.CellPadding = ImVec2(4.0f, 2.0f);
	style.WindowRounding = style.PopupRounding = 8.0f;
	style.FrameRounding = style.GrabRounding = style.ChildRounding = 5.0f;
	style.WindowBorderSize = style.PopupBorderSize = 0.0f;
	style.GrabMinSize = 4.0f;
	style.ScrollbarSize = 10.0f;

	const ImVec4 back(0.090f, 0.098f, 0.114f, 0.95f), field(0.165f, 0.180f, 0.208f, 1.0f), over(0.230f, 0.250f, 0.290f, 1.0f), lit(0.184f, 0.435f, 0.816f, 1.0f);
	ImVec4* color = style.Colors;
	color[ImGuiCol_Text] = ImVec4(0.90f, 0.91f, 0.92f, 1.0f);
	color[ImGuiCol_TextDisabled] = ImVec4(0.60f, 0.63f, 0.67f, 1.0f);
	color[ImGuiCol_WindowBg] = back;
	color[ImGuiCol_PopupBg] = ImVec4(0.137f, 0.149f, 0.173f, 0.98f);
	color[ImGuiCol_ChildBg] = ImVec4(0.0f, 0.0f, 0.0f, 0.0f);
	color[ImGuiCol_TitleBg] = color[ImGuiCol_TitleBgActive] = back;
	color[ImGuiCol_FrameBg] = color[ImGuiCol_Button] = color[ImGuiCol_Header] = color[ImGuiCol_TableHeaderBg] = field;
	color[ImGuiCol_FrameBgHovered] = color[ImGuiCol_FrameBgActive] = color[ImGuiCol_ButtonHovered] = color[ImGuiCol_HeaderHovered] = over;
	color[ImGuiCol_ButtonActive] = color[ImGuiCol_HeaderActive] = color[ImGuiCol_CheckboxSelectedBg] = lit;
	color[ImGuiCol_CheckMark] = ImVec4(1.0f, 1.0f, 1.0f, 1.0f);
	color[ImGuiCol_SliderGrab] = ImVec4(0.45f, 0.66f, 0.96f, 1.0f);
	color[ImGuiCol_SliderGrabActive] = ImVec4(0.75f, 0.86f, 1.0f, 1.0f);
	color[ImGuiCol_PlotHistogram] = ImVec4(lit.x, lit.y, lit.z, 0.6f);   // what is filled
	color[ImGuiCol_Separator] = over;

	std::error_code none;
	if (!std::filesystem::exists(font, none) || !io.Fonts->AddFontFromFileTTF(font.string().c_str(), 20.0f))
		io.Fonts->AddFontDefault();
}
