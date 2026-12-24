#pragma once
#include "ImGuiLayer.h"

namespace ZNFramework { class CommandQueue; }

namespace ZNFramework::Platform::Direct3D
{
	// Debug window with a thumbnail of each G-buffer target and the shadow map.
	void DrawGBufferPreview(ImGuiLayer& layer, ID3D12Device* device, CommandQueue& queue);
}
