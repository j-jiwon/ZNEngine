#include "ZNPaths.h"
#include <cstdint>
#ifdef _WIN32
#include <windows.h>
#endif

#ifdef __APPLE__
extern "C" int _NSGetExecutablePath(char* path, uint32_t* size);   // from <mach-o/dyld.h>
#endif

std::filesystem::path GetExecutablePath()
{
#ifdef __APPLE__
	char buffer[4096];
	uint32_t size = sizeof(buffer);
	if (_NSGetExecutablePath(buffer, &size) != 0)
		return std::filesystem::current_path();
	return std::filesystem::canonical(buffer).parent_path();
#else
	wchar_t buffer[MAX_PATH];
	GetModuleFileNameW(nullptr, buffer, MAX_PATH);
	std::filesystem::path exePath(buffer);
	return exePath.parent_path();
#endif
}

std::filesystem::path GetResourcePath()
{
	// Beside the exe when packaged, else in the folder of the repository: somewhere above the build folder.
	const std::filesystem::path start = GetExecutablePath();
	for (std::filesystem::path folder = start; ; folder = folder.parent_path())
	{
		if (std::filesystem::exists(folder / L"Resources" / L"Shaders"))
			return folder / L"Resources";
		if (folder == folder.parent_path())
			return start / L"Resources";   // nowhere: whoever opens a file there reports it
	}
}
