#include "ShaderCompiler.h"
#include "ZNFramework.h"
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iterator>
#include <map>
#include <sstream>
#include <stdexcept>

using namespace ZNFramework;

namespace
{
	// FNV-1a
	uint64 Hash(uint64 hash, const std::string& bytes)
	{
		for (const unsigned char byte : bytes)
			hash = (hash ^ byte) * 1099511628211ull;
		return hash;
	}

	// Of every file in the folder: shaders include each other, so a change to one can change any.
	uint64 HashShaderFolder(const std::filesystem::path& folder)
	{
		static std::map<std::filesystem::path, uint64> known;
		const auto found = known.find(folder);
		if (found != known.end())
			return found->second;
		std::vector<std::filesystem::path> files;
		for (const auto& entry : std::filesystem::directory_iterator(folder))
			if (entry.is_regular_file())
				files.push_back(entry.path());
		std::sort(files.begin(), files.end());
		uint64 hash = 14695981039346656037ull;
		for (const auto& file : files)
		{
			std::ifstream in(file, std::ios::binary);
			hash = Hash(hash, file.filename().string() + '\n');
			hash = Hash(hash, std::string(std::istreambuf_iterator<char>(in), {}));
		}
		return known[folder] = hash;
	}

	// Compiled shaders from earlier runs, next to the executable. Safe to delete.
	std::filesystem::path CachedShaderPath(const std::filesystem::path& source, const std::string& entry, const std::string& target, uint32 flags)
	{
		const uint64 hash = Hash(HashShaderFolder(source.parent_path()), "\n" + std::to_string(D3D_COMPILER_VERSION) + " " + std::to_string(flags));
		std::ostringstream name;
		name << source.stem().string() << "_" << entry << "_" << target << "_" << std::hex << hash << ".cso";
		return GetExecutablePath() / L"ShaderCache" / name.str();
	}

	// Not being able to write only means compiling again next time.
	void SaveShader(const std::filesystem::path& file, ID3DBlob* blob)
	{
		std::error_code error;
		std::filesystem::create_directories(file.parent_path(), error);
		std::filesystem::path unfinished = file;   // renamed when complete, so that no half file is ever read
		unfinished += L"." + std::to_wstring(::GetCurrentProcessId());
		if (SUCCEEDED(::D3DWriteBlobToFile(blob, unfinished.c_str(), TRUE)))
			std::filesystem::rename(unfinished, file, error);
		if (error)
			std::filesystem::remove(unfinished, error);
	}
}

ComPtr<ID3DBlob> ZNFramework::CompileShader(const std::filesystem::path& path, const std::string& name, const std::string& version)
{
	uint32 compileFlag = 0;
#ifdef _DEBUG
	compileFlag = D3DCOMPILE_DEBUG | D3DCOMPILE_SKIP_OPTIMIZATION;
#endif

	// By file name, which holds a hash of the sources. The same shader is used by several pipelines.
	static std::map<std::filesystem::path, ComPtr<ID3DBlob>> compiled;
	const std::filesystem::path cached = CachedShaderPath(path, name, version, compileFlag);
	ComPtr<ID3DBlob>& known = compiled[cached];
	if (known || SUCCEEDED(::D3DReadFileToBlob(cached.c_str(), &known)))
		return known;

	ComPtr<ID3DBlob> blob;
	ComPtr<ID3DBlob> errorBlob;
	const HRESULT hr = ::D3DCompileFromFile(path.c_str(), nullptr, D3D_COMPILE_STANDARD_FILE_INCLUDE,
		name.c_str(), version.c_str(), compileFlag, 0, &blob, &errorBlob);
	if (FAILED(hr))
	{
		std::ostringstream message;
		message << "shader compile failed: path=" << path.string()
			<< ", entry=" << name << ", target=" << version
			<< ", HRESULT=0x" << std::hex << std::uppercase << static_cast<unsigned long>(hr);
		if (errorBlob && errorBlob->GetBufferPointer())
			message << "\n" << static_cast<const char*>(errorBlob->GetBufferPointer());
		throw std::runtime_error(message.str());
	}

	known = blob;
	SaveShader(cached, blob.Get());
	return blob;
}
