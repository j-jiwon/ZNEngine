#pragma once
#include <filesystem>

namespace ZNFramework
{
	// Makes ImGui's context, in the manner of the desktops of the early nineties: black lines, white
	// buttons on light gray, hard shadows. The font is a file of the system; without it ImGui's own is used.
	// `raise`: pixels to move its letters up, for a font that puts them low in the line.
	void SetUpImGui(const std::filesystem::path& font, float raise = 0.0f);
}
