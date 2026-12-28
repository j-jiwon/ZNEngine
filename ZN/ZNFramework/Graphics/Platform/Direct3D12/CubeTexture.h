#pragma once
#include "ZNFramework/Graphics/ZNCubeTexture.h"
#include "D3D12Utils.h"

namespace ZNFramework {

// What the two kinds of cube textures (loaded, rendered) have in common.
class CubeTexture : public ZNCubeTexture {
public:
    virtual D3D12_CPU_DESCRIPTOR_HANDLE GetSRVCpuHandle() const = 0;   // always ready to be read outside of a pass
};

} // namespace ZNFramework
