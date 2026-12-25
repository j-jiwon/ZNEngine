#pragma once
#include "World.h"
#include <filesystem>
#include <string>

namespace ZNSim
{
	// Reads a world file (JSON). On failure returns false, leaves `out` untouched and says what is
	// wrong in `error`. These files are edited by hand, so unknown keys are errors, not ignored.
	// Shapes made elsewhere are in a second file, which the first one names; it is looked for in `folder`.
	bool LoadWorld(const std::filesystem::path& path, WorldDesc& out, std::string& error);
	bool ParseWorld(const std::string& text, WorldDesc& out, std::string& error, const std::filesystem::path& folder = {});
}
