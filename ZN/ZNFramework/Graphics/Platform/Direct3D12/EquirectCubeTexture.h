#pragma once
#include "CubeTexture.h"
#include <memory>
#include <string>

namespace ZNFramework {

// Converts an equirectangular (lat-long) panorama image into a static TextureCube,
// resampled on the CPU once at load time and uploaded as a single immutable resource
// (unlike CubeRenderTexture, this is never rendered into again after Init()).
class EquirectCubeTexture : public CubeTexture {
public:
    // The same panorama at the same size is resampled once and shared, as long as somebody holds it.
    static std::shared_ptr<EquirectCubeTexture> Load(const std::wstring& path, uint32 faceSize, bool srgb);

    void Init(const std::wstring& path, uint32 faceSize, bool srgb);
    D3D12_CPU_DESCRIPTOR_HANDLE GetSRVCpuHandle() const override { return srvHandle; }

private:
    ComPtr<ID3D12Resource> cubeResource;
    ComPtr<ID3D12DescriptorHeap> srvHeap;
    D3D12_CPU_DESCRIPTOR_HANDLE srvHandle = {};
};

}
