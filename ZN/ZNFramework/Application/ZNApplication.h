#pragma once
#include "../../ZNInclude.h"
#include "ZNApplicationContext.h"

namespace ZNFramework
{	
	class ZNApplicationContext;
	class ZNApplication
	{
	public:
		ZNApplication();
		virtual ~ZNApplication();
		int Run();		// process message

		virtual void OnInitialize() = 0;
		virtual void OnTerminate() = 0;

	protected:
		ZNApplicationContext* context;
	};
}
