#include "ShaderCompiler.h"
#include "ZNFramework.h"
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iterator>
#include <map>
#include <mutex>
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

	// Adds the file and all it includes, each once.
	void ReadSources(const std::filesystem::path& file, std::map<std::filesystem::path, std::string>& sources)
	{
		if (sources.count(file))
			return;
		std::ifstream in(file, std::ios::binary);
		const std::string text = sources[file] = std::string(std::istreambuf_iterator<char>(in), {});
		std::istringstream lines(text);
		for (std::string line; std::getline(lines, line);)
		{
			const size_t at = line.find_first_not_of(" \t");
			if (at == std::string::npos || line.compare(at, 8, "#include") != 0)
				continue;
			const size_t from = line.find('"'), to = line.find('"', from + 1);
			if (from != std::string::npos && to != std::string::npos)
				ReadSources(file.parent_path() / line.substr(from + 1, to - from - 1), sources);
		}
	}

	uint64 HashSources(const std::filesystem::path& file)
	{
		std::map<std::filesystem::path, std::string> sources;
		ReadSources(file, sources);
		uint64 hash = 14695981039346656037ull;
		for (const auto& [path, text] : sources)
			hash = Hash(Hash(hash, path.filename().string() + '\n'), text);
		return hash;
	}

	// Compiled shaders from earlier runs, next to the executable. Safe to delete.
	std::filesystem::path CachedShaderPath(const std::filesystem::path& source, const std::string& entry, const std::string& target, uint32 flags)
	{
		const uint64 hash = Hash(HashSources(source), "\n" + std::to_string(D3D_COMPILER_VERSION) + " " + std::to_string(flags));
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
		unfinished += L"." + std::to_wstring(::GetCurrentProcessId()) + L"." + std::to_wstring(::GetCurrentThreadId());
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
	static std::mutex mutex;   // pipelines are made on several threads
	const std::filesystem::path cached = CachedShaderPath(path, name, version, compileFlag);
	{
		std::lock_guard lock(mutex);
		const auto known = compiled.find(cached);
		if (known != compiled.end())
			return known->second;
	}
	const auto keep = [&](const ComPtr<ID3DBlob>& blob) {
		std::lock_guard lock(mutex);
		return compiled[cached] = blob;
	};
	ComPtr<ID3DBlob> blob;
	if (SUCCEEDED(::D3DReadFileToBlob(cached.c_str(), &blob)))
		return keep(blob);

	blob.Reset();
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

	SaveShader(cached, blob.Get());
	return keep(blob);
}
