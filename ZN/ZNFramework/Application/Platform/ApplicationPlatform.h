#pragma once

namespace ZNFramework
{
	class ZNApplicationContext;

	// The one of the platform this is built for, made in its ApplicationContext file.
	ZNApplicationContext* CreateContext();
}
