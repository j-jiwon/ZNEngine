#pragma once

namespace ZNFramework
{
	class ZNWindow;

	namespace WindowPlatform
	{
		// The one of the platform this is built for, made in its Window file.
		ZNWindow* Create();
	}
}
