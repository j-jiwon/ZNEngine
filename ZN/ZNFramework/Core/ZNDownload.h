#pragma once
#include "ZNTypes.h"
#include <string>
#include <vector>

namespace ZNFramework
{
	enum class DownloadResult { Done, NotThere, Failed };   // failed: another time it may work

	// What is at this address (https). Waits for it, some seconds at most: not for the thread that draws.
	DownloadResult Download(const std::string& url, std::vector<uint8>& bytes);
}
