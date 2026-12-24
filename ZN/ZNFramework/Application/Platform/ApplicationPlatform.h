#pragma once
#include "../ZNApplicationContext.h"
#include "Win32/ApplicationContext.h"

using namespace ZNFramework;

// create context according to platform 
	
ZNFramework::ZNApplicationContext* CreateContext()
{
	return new ApplicationContext();
}
