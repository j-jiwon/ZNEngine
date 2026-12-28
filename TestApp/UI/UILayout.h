#pragma once
#include <string>
#include <imgui.h>
#include <vector>

// Where the panels are and how their rows look, the same in every scene:
//   a bar along the top      scene, playing, tools        SceneDebugUI::RenderTopBar
//   one panel at the right   what the scene lets you set  BeginScenePanel
//   a column at the left     the tools that are open      BeginTool
//   a strip along the bottom the G-buffer, when open      drawn by the engine
// They look like the desktops of the early nineties: striped title bars, black outlines, what is on is black.
// Panels stay in their place when the window changes size, and cannot be moved.
namespace UILayout
{
    constexpr float Margin     = 10.0f;    // from the edges of the window, and between panels
    constexpr float BarHeight  = 25.0f;
    constexpr float PanelWidth = 404.0f;
    constexpr float ToolWidth  = 270.0f;

    // The space between the bar and the G-buffer strip.
    float Top();
    float Bottom();

    // The bar over a window made by ImGui: stripes and the name. With `open`, a box at the left that closes it.
    void TitleBar(const char* name, bool* open = nullptr);

    // As high as its content, and no higher than the window: then it scrolls. Always followed by ImGui::End().
    void BeginScenePanel(const char* name);

    // Below the tool before it. Without a height it is as high as its content. Followed by EndTool().
    void StartTools();
    void BeginTool(const char* name, bool* open, float height = 0.0f);
    void EndTool();
    // "washbasin_5" is "Washbasin 5", without the number "Washbasin".
    std::string Readable(const std::string& name, bool number = true);

    float ToolSpace(float needed = 0.0f);   // what is left below the last one; with less than needed, a new column starts

    // A name on the left; what follows fills the rest of the row, or `width`.
    void Label(const char* text, float width = -1.0f);
    void Value(const char* label, const char* format, ...) IM_FMTARGS(2);
    // A heading with a dotted line above it.
    void Section(const char* text);
    // A dim remark that wraps.
    void Hint(const char* text);

    // Without a name of their own: for tables. `id` is not shown.
    bool Bar(const char* id, float* value, float low, float high, const char* format, ImGuiSliderFlags flags = 0);
    // The same after a Label().
    bool Slider(const char* label, float* value, float low, float high, const char* format = "%.2f", ImGuiSliderFlags flags = 0);

    // With a cross in it instead of a check mark.
    bool Checkbox(const char* label, bool* on);
    // A button that is black while `on`.
    bool Toggle(const char* label, bool on, const ImVec2& size = ImVec2(0.0f, 0.0f));
    // One of several, side by side. Fills the row, or `width`. Colors, one each, are for the text.
    bool Choose(const char* id, const std::vector<const char*>& names, int& chosen, float width = 0.0f, const ImU32* colors = nullptr);
}
