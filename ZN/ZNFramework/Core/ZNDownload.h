#pragma once
#include "ZNTypes.h"
#include <string>
#include <vector>

namespace ZNFramework
{
	// What is at this address (https). Waits for it, some seconds at most: not for the thread that draws.
	// False when it cannot be reached or is not there.
	bool Download(const std::string& url, std::vector<uint8>& bytes);
}
