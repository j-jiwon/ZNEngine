#pragma once
#include "D3D12Utils.h"
#include <filesystem>
#include <string>

namespace ZNFramework
{
	// The result is kept in ShaderCache next to the program, for the next time it starts. Throws when the
	// shader does not compile.
	ComPtr<ID3DBlob> CompileShader(const std::filesystem::path& file, const std::string& function, const std::string& version);
}
