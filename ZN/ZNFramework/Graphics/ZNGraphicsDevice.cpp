#include "ZNGraphicsDevice.h"
#include "ZNFramework/Graphics/Platform/GraphicsAPI.h"

using namespace ZNFramework;

ZNGraphicsDevice* ZNGraphicsDevice::CreateGraphicsDevice()
{
    return ZNFramework::Platform::CreateGraphicsDevice();
}
