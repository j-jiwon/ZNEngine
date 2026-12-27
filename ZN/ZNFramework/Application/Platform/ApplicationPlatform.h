#pragma once
#include "ZNFramework/Application/ZNApplicationContext.h"
#include "ZNFramework/Application/Platform/Win32/ApplicationContext.h"

using namespace ZNFramework;

// create context according to platform 
	
ZNFramework::ZNApplicationContext* CreateContext()
{
	return new ApplicationContext();
}
