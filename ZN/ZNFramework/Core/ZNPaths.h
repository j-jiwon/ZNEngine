#pragma once
#include <filesystem>

// The folder of the exe.
std::filesystem::path GetExecutablePath();
// Shaders, models, textures, worlds.
std::filesystem::path GetResourcePath();
