#pragma once
#include "D3D12Utils.h"

namespace ZNFramework
{
    class CommandQueue;
    class ZNShader;

    // Startup and resize of the D3D12 renderer: engine shaders, render targets and pass objects.
    namespace RendererSetup
    {
        // Loads the shaders every scene shares and registers them on ZNGraphicsContext.
        // Returns the shadow depth shader, which the shadow pass callback needs directly.
        ZNShader* LoadShaders();

        // Requires an initialized swap chain; width/height are the window's.
        void CreateResources(CommandQueue& queue, uint32 width, uint32 height);

        // Resizes the window-sized resources. Does nothing for those not created yet.
        void ResizeResources(CommandQueue& queue, uint32 width, uint32 height);
    }
}
