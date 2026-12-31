#pragma once
#include "ZNFramework/Globe/TileSource.h"

// Where EarthScene gets the pictures of the ground from: a satellite for everywhere, and photos from
// planes for the countries that let everybody use theirs.
std::vector<ZNFramework::TileSource> GroundSources(const std::filesystem::path& folder);
