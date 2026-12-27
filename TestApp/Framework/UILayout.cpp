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
    constexpr ImGuiWindowFlags kFixed = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize
                                      | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoCollapse
                                      | ImGuiWindowFlags_NoFocusOnAppearing;   // else the Tools menu closes when a tool opens
    constexpr float kLabelWidth = 118.0f;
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

void UILayout::BeginScenePanel(const char* name)
{
    const ImGuiViewport* viewport = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(ImVec2(viewport->WorkPos.x + viewport->WorkSize.x - Margin, Top()), ImGuiCond_Always, ImVec2(1.0f, 0.0f));
    ImGui::SetNextWindowSizeConstraints(ImVec2(PanelWidth, 0.0f), ImVec2(PanelWidth, (std::max)(100.0f, Bottom() - Top())));
    ImGui::Begin(name, nullptr, kFixed | ImGuiWindowFlags_AlwaysAutoResize);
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

void UILayout::BeginTool(const char* name, float height)
{
    ImGui::SetNextWindowPos(ImVec2(ImGui::GetMainViewport()->WorkPos.x + toolLeft, toolTop), ImGuiCond_Always);
    const float most = height > 0.0f ? height : (std::max)(100.0f, ToolSpace());
    ImGui::SetNextWindowSizeConstraints(ImVec2(ToolWidth, height), ImVec2(ToolWidth, most));
    ImGui::Begin(name, nullptr, kFixed | ImGuiWindowFlags_AlwaysAutoResize);
    ImGui::TextUnformatted(name);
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
    ImGui::Separator();
    ImGui::AlignTextToFramePadding();
    ImGui::TextDisabled("%s", text);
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
    draw->AddRectFilled(corner, end, ImGui::GetColorU32(ImGuiCol_FrameBg), style.FrameRounding);
    const float share = ShareOf(*value, low, high, format, (flags & ImGuiSliderFlags_Logarithmic) != 0);
    const float handle = 2.0f + style.GrabMinSize;   // ImGui leaves 2 pixels at both ends
    const float filled = handle + share * (end.x - corner.x - handle - 2.0f);
    draw->AddRectFilled(corner, ImVec2(corner.x + filled, end.y), ImGui::GetColorU32(ImGuiCol_PlotHistogram), style.FrameRounding);

    ImGui::PushStyleColor(ImGuiCol_FrameBg, 0);
    ImGui::PushStyleColor(ImGuiCol_FrameBgHovered, IM_COL32(255, 255, 255, 18));
    ImGui::PushStyleColor(ImGuiCol_FrameBgActive, IM_COL32(255, 255, 255, 28));
    ImGui::PushStyleColor(ImGuiCol_SliderGrab, 0);
    ImGui::PushStyleColor(ImGuiCol_SliderGrabActive, 0);
    const bool changed = ImGui::SliderFloat(id, value, low, high, format, flags);
    ImGui::PopStyleColor(5);
    return changed;
}

bool UILayout::Slider(const char* label, float* value, float low, float high, const char* format, ImGuiSliderFlags flags)
{
    Label(label);
    return Bar((std::string("##") + label).c_str(), value, low, high, format, flags);
}

bool UILayout::Toggle(const char* label, bool on, const ImVec2& size)
{
    if (on)
        for (const ImGuiCol color : { ImGuiCol_Button, ImGuiCol_ButtonHovered })
            ImGui::PushStyleColor(color, ImGui::GetStyleColorVec4(ImGuiCol_ButtonActive));
    const bool pressed = ImGui::Button(label, size);
    if (on)
        ImGui::PopStyleColor(2);
    return pressed;
}

bool UILayout::Choose(const char* id, std::initializer_list<const char*> names, int& chosen, float width, const ImU32* colors)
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
        {
            ImGui::PushStyleColor(ImGuiCol_Text, i == before ? IM_COL32(15, 18, 24, 255) : colors[i]);
            ImGui::PushStyleColor(ImGuiCol_ButtonActive, colors[i]);
        }
        ImGui::PushID(i);
        if (Toggle(name, i == before, ImVec2((width - kGap * (count - 1)) / count, 0.0f)))
            chosen = i;
        ImGui::PopID();
        if (colors)
            ImGui::PopStyleColor(2);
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
