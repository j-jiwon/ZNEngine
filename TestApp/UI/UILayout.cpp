#include "UILayout.h"
#include <imgui_internal.h>
#include <algorithm>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <string>

namespace
{
    constexpr ImGuiWindowFlags kFixed = ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize
                                      | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoCollapse
                                      | ImGuiWindowFlags_NoFocusOnAppearing;   // else the Tools menu closes when a tool opens
    constexpr float kLabelWidth = 112.0f;
    float toolTop = 0.0f;   // where the next tool goes
    float toolLeft = 0.0f;

    // Where ImGui puts the handle, from 0 to 1.
    float ShareOf(float value, float low, float high, const char* format, bool logarithmic)
    {
        value = std::clamp(value, low, high);
        if (!logarithmic || low < 0.0f)
            return (value - low) / (high - low);
        if (low == 0.0f)   // no logarithm of that: ImGui starts at the smallest value it can show
            low = std::pow(0.1f, static_cast<float>(ImParseFormatPrecision(format, 3)));
        return value <= low ? 0.0f : std::log(value / low) / std::log(high / low);
    }

    // White letters on `fill` while on.
    bool Pressed(const char* label, bool on, const ImVec2& size, ImU32 fill)
    {
        if (on)
        {
            for (const ImGuiCol color : { ImGuiCol_Button, ImGuiCol_ButtonHovered, ImGuiCol_ButtonActive })
                ImGui::PushStyleColor(color, fill);
            ImGui::PushStyleColor(ImGuiCol_Text, IM_COL32(255, 255, 255, 255));
        }
        const bool pressed = ImGui::Button(label, size);
        if (on)
            ImGui::PopStyleColor(4);
        return pressed;
    }
}

float UILayout::Top()
{
    return ImGui::GetMainViewport()->WorkPos.y + Margin;
}

float UILayout::Bottom()
{
    const ImGuiViewport* viewport = ImGui::GetMainViewport();
    const ImGuiWindow* strip = ImGui::FindWindowByName("G-buffer");
    return viewport->WorkPos.y + viewport->WorkSize.y - Margin - (strip && strip->WasActive ? strip->Size.y + Margin : 0.0f);
}

void UILayout::TitleBar(const char* name, bool* open)
{
    ImGuiWindow* window = ImGui::GetCurrentWindow();
    const ImRect whole = window->TitleBarRect();
    const ImVec2 low(whole.Min.x + 1.0f, whole.Min.y + 1.0f), high(whole.Max.x - 1.0f, whole.Max.y);   // inside the border
    const ImU32 back = ImGui::GetColorU32(ImGuiCol_TitleBg), black = ImGui::GetColorU32(ImGuiCol_Border), stripe = IM_COL32(136, 136, 136, 255);
    ImDrawList* draw = window->DrawList;
    draw->PushClipRect(whole.Min, whole.Max, false);
    draw->AddRectFilled(low, high, back);
    const float middle = std::floor(0.5f * (low.y + high.y));
    for (int i = -3; i <= 2; ++i)
        draw->AddRectFilled(ImVec2(low.x + 2.0f, middle + 3.0f * i + 1.0f), ImVec2(high.x - 2.0f, middle + 3.0f * i + 2.0f), stripe);
    draw->AddRectFilled(ImVec2(low.x, high.y - 1.0f), high, black);

    const ImVec2 size = ImGui::CalcTextSize(name);
    const float left = std::floor(0.5f * (low.x + high.x - size.x));
    draw->AddRectFilled(ImVec2(left - 8.0f, low.y), ImVec2(left + size.x + 8.0f, high.y - 1.0f), back);
    draw->AddText(ImVec2(left, std::floor(middle - 0.5f * size.y)), ImGui::GetColorU32(ImGuiCol_Text), name);

    if (open)
    {
        constexpr float kBox = 11.0f;
        const ImVec2 corner(low.x + 10.0f, middle - 5.0f), end(corner.x + kBox, corner.y + kBox);
        const bool over = ImGui::IsWindowHovered() && ImGui::IsMouseHoveringRect(ImVec2(corner.x - 4.0f, low.y), ImVec2(end.x + 4.0f, high.y), false);
        draw->AddRectFilled(ImVec2(corner.x - 3.0f, low.y), ImVec2(end.x + 3.0f, high.y - 1.0f), back);
        draw->AddRectFilled(corner, end, over ? ImGui::GetColorU32(ImGuiCol_HeaderHovered) : back);
        draw->AddRect(corner, end, black);
        if (over && ImGui::IsMouseClicked(ImGuiMouseButton_Left))
            *open = false;
    }
    draw->PopClipRect();
}

void UILayout::BeginScenePanel(const char* name)
{
    const ImGuiViewport* viewport = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(ImVec2(viewport->WorkPos.x + viewport->WorkSize.x - Margin, Top()), ImGuiCond_Always, ImVec2(1.0f, 0.0f));
    ImGui::SetNextWindowSizeConstraints(ImVec2(PanelWidth, 0.0f), ImVec2(PanelWidth, (std::max)(100.0f, Bottom() - Top())));
    ImGui::Begin(name, nullptr, kFixed | ImGuiWindowFlags_AlwaysAutoResize);
    TitleBar(name);
}

void UILayout::StartTools()
{
    toolTop = Top();
    toolLeft = Margin;
}

float UILayout::ToolSpace(float needed)
{
    if (Bottom() - toolTop < needed && toolTop > Top())
    {
        toolTop = Top();
        toolLeft += ToolWidth + Margin;
    }
    return Bottom() - toolTop;
}

void UILayout::BeginTool(const char* name, bool* open, float height)
{
    ImGui::SetNextWindowPos(ImVec2(ImGui::GetMainViewport()->WorkPos.x + toolLeft, toolTop), ImGuiCond_Always);
    const float most = height > 0.0f ? height : (std::max)(100.0f, ToolSpace());
    ImGui::SetNextWindowSizeConstraints(ImVec2(ToolWidth, height), ImVec2(ToolWidth, most));
    ImGui::Begin(name, nullptr, kFixed | ImGuiWindowFlags_AlwaysAutoResize);
    TitleBar(name, open);
}

void UILayout::EndTool()
{
    toolTop += ImGui::GetWindowHeight() + Margin;
    ImGui::End();
}

void UILayout::Label(const char* text, float width)
{
    ImGui::AlignTextToFramePadding();
    ImGui::TextDisabled("%s", text);
    ImGui::SameLine(kLabelWidth + ImGui::GetStyle().WindowPadding.x);
    ImGui::SetNextItemWidth(width);
}

void UILayout::Value(const char* label, const char* format, ...)
{
    ImGui::TextDisabled("%s", label);
    ImGui::SameLine(kLabelWidth + ImGui::GetStyle().WindowPadding.x);
    va_list values;
    va_start(values, format);
    ImGui::TextV(format, values);
    va_end(values);
}

void UILayout::Section(const char* text)
{
    ImGui::Dummy(ImVec2(0.0f, 2.0f));
    const ImVec2 from = ImGui::GetCursorScreenPos();
    const float width = ImGui::GetContentRegionAvail().x;
    for (float x = 0.0f; x + 2.0f <= width; x += 4.0f)
        ImGui::GetWindowDrawList()->AddRectFilled(ImVec2(from.x + x, from.y), ImVec2(from.x + x + 2.0f, from.y + 1.0f), ImGui::GetColorU32(ImGuiCol_TextDisabled));
    ImGui::Dummy(ImVec2(0.0f, 1.0f));
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(text);
}

void UILayout::Hint(const char* text)
{
    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
    ImGui::TextWrapped("%s", text);
    ImGui::PopStyleColor();
}

// ImGui only draws a handle. Filled instead, it can be read at a glance, and nothing covers the number.
bool UILayout::Bar(const char* id, float* value, float low, float high, const char* format, ImGuiSliderFlags flags)
{
    const ImGuiStyle& style = ImGui::GetStyle();
    const ImVec2 corner = ImGui::GetCursorScreenPos();
    const ImVec2 end(corner.x + ImGui::CalcItemWidth(), corner.y + ImGui::GetFrameHeight());
    ImDrawList* draw = ImGui::GetWindowDrawList();
    draw->AddRectFilled(corner, end, ImGui::GetColorU32(ImGuiCol_FrameBg));
    const float share = ShareOf(*value, low, high, format, (flags & ImGuiSliderFlags_Logarithmic) != 0);
    const float handle = 2.0f + style.GrabMinSize;   // ImGui leaves 2 pixels at both ends
    const float filled = handle + share * (end.x - corner.x - handle - 2.0f);
    draw->AddRectFilled(corner, ImVec2(corner.x + filled, end.y), ImGui::GetColorU32(ImGuiCol_PlotHistogram));
    draw->AddRectFilled(ImVec2(corner.x + filled - 1.0f, corner.y), ImVec2(corner.x + filled, end.y), ImGui::GetColorU32(ImGuiCol_ScrollbarGrabHovered));

    ImGui::PushStyleColor(ImGuiCol_FrameBg, 0);
    ImGui::PushStyleColor(ImGuiCol_FrameBgHovered, IM_COL32(0, 0, 0, 14));
    ImGui::PushStyleColor(ImGuiCol_FrameBgActive, IM_COL32(0, 0, 0, 26));
    ImGui::PushStyleColor(ImGuiCol_SliderGrab, 0);
    ImGui::PushStyleColor(ImGuiCol_SliderGrabActive, 0);
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 1.0f);   // in the bar at the top too
    const bool changed = ImGui::SliderFloat(id, value, low, high, format, flags);
    ImGui::PopStyleVar(2);
    ImGui::PopStyleColor(5);
    return changed;
}

bool UILayout::Slider(const char* label, float* value, float low, float high, const char* format, ImGuiSliderFlags flags)
{
    Label(label);
    return Bar((std::string("##") + label).c_str(), value, low, high, format, flags);
}

// ImGui's own box is as high as the row. This one is smaller, and in the middle of it.
bool UILayout::Checkbox(const char* label, bool* on)
{
    constexpr float kBox = 12.0f;
    for (const ImGuiCol color : { ImGuiCol_CheckMark, ImGuiCol_Border, ImGuiCol_FrameBg, ImGuiCol_FrameBgHovered, ImGuiCol_FrameBgActive, ImGuiCol_CheckboxSelectedBg })
        ImGui::PushStyleColor(color, 0);
    const bool changed = ImGui::Checkbox(label, on);
    ImGui::PopStyleColor(6);

    const float space = std::floor(0.5f * (ImGui::GetFrameHeight() - kBox));
    const ImVec2 corner(ImGui::GetItemRectMin().x + space, ImGui::GetItemRectMin().y + space), end(corner.x + kBox, corner.y + kBox);
    const ImU32 black = ImGui::GetColorU32(ImGuiCol_Border);
    ImDrawList* draw = ImGui::GetWindowDrawList();
    draw->AddRectFilled(corner, end, ImGui::GetColorU32(ImGui::IsItemHovered() ? ImGuiCol_HeaderHovered : ImGuiCol_FrameBg));
    draw->AddRect(corner, end, black);
    if (*on)
        for (float i = 1.0f; i < kBox - 1.0f; ++i)
            for (const float x : { i, kBox - 1.0f - i })
                draw->AddRectFilled(ImVec2(corner.x + x, corner.y + i), ImVec2(corner.x + x + 1.0f, corner.y + i + 1.0f), black);
    return changed;
}

bool UILayout::Toggle(const char* label, bool on, const ImVec2& size)
{
    return Pressed(label, on, size, IM_COL32(0, 0, 0, 255));
}

bool UILayout::Choose(const char* id, const std::vector<const char*>& names, int& chosen, float width, const ImU32* colors)
{
    constexpr float kGap = 4.0f;
    const int count = static_cast<int>(names.size()), before = chosen;
    if (width <= 0.0f)
        width = ImGui::GetContentRegionAvail().x;
    ImGui::PushID(id);
    int i = 0;
    for (const char* name : names)
    {
        if (i > 0)
            ImGui::SameLine(0.0f, kGap);
        if (colors)   // the chosen one is filled with its color
            ImGui::PushStyleColor(ImGuiCol_Text, colors[i]);
        ImGui::PushID(i);
        if (Pressed(name, i == before, ImVec2((width - kGap * (count - 1)) / count, 0.0f), colors ? colors[i] : IM_COL32(0, 0, 0, 255)))
            chosen = i;
        ImGui::PopID();
        if (colors)
            ImGui::PopStyleColor();
        ++i;
    }
    ImGui::PopID();
    return chosen != before;
}

std::string UILayout::Readable(const std::string& name, bool number)
{
    std::string text = name;
    if (!number)
        if (const size_t last = text.find_last_not_of("0123456789"); last != std::string::npos && text[last] == '_')
            text.resize(last);
    std::replace(text.begin(), text.end(), '_', ' ');
    if (!text.empty() && text[0] >= 'a' && text[0] <= 'z')
        text[0] = static_cast<char>(text[0] - 'a' + 'A');
    return text;
}
