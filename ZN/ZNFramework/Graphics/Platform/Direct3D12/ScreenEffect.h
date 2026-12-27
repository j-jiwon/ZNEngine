#pragma once
#include "D3D12Utils.h"
#include <initializer_list>
#include <memory>

namespace ZNFramework
{
    class Shader;

    // One shader over the whole of a target (see fullscreen.hlsli): constants at b0, textures from t0 on.
    // Draw it once per frame: it has room for one set of constants and textures.
    class ScreenEffect
    {
    public:
        ScreenEffect(const wchar_t* shaderFile, DXGI_FORMAT target, uint32 constantBytes = 0);
        ~ScreenEffect();

        void Draw(ID3D12GraphicsCommandList* cmd, D3D12_CPU_DESCRIPTOR_HANDLE target, uint32 width, uint32 height,
                  std::initializer_list<D3D12_CPU_DESCRIPTOR_HANDLE> textures, const void* constants = nullptr);

    private:
        std::unique_ptr<Shader>      shader;
        ComPtr<ID3D12DescriptorHeap> descriptorHeap;
        ComPtr<ID3D12Resource>       constantBuffer;
        void*                        mappedConstants = nullptr;
        uint32                       constantBytes;
    };
}
