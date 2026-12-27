#pragma once
#include <filesystem>

namespace ZNFramework
{
	// Makes ImGui's context: dark and flat, with one color for what is on. The font is a file of the
	// system; without it ImGui's own is used.
	void SetUpImGui(const std::filesystem::path& font);
}
