#include "EquirectCubeTexture.h"
#include "ZNFramework.h"
#include "GraphicsDevice.h"
#include "CommandQueue.h"
#include "ZNFramework/Graphics/Panorama.h"
#include "ZNFramework/Graphics/ZNGraphicsContext.h"
#include <map>
#include <tuple>
#include <vector>

using namespace ZNFramework;
using namespace DirectX;

namespace ZNFramework::Platform::Direct3D
{
    std::shared_ptr<ZNCubeTexture> LoadCubeTexture(const std::filesystem::path& path, uint32 faceSize, bool srgb)
    {
        return EquirectCubeTexture::Load(path, faceSize, srgb);
    }
}

std::shared_ptr<EquirectCubeTexture> EquirectCubeTexture::Load(const std::wstring& path, uint32 faceSize, bool srgb)
{
    static std::map<std::tuple<std::wstring, uint32, bool>, std::weak_ptr<EquirectCubeTexture>> loaded;
    std::weak_ptr<EquirectCubeTexture>& known = loaded[{ path, faceSize, srgb }];
    std::shared_ptr<EquirectCubeTexture> texture = known.lock();
    if (!texture)
    {
        texture = std::make_shared<EquirectCubeTexture>();
        texture->Init(path, faceSize, srgb);
        known = texture;
    }
    return texture;
}

void EquirectCubeTexture::Init(const std::wstring& path, uint32 faceSize, bool srgb)
{
    ScratchImage srcLoaded;
    ThrowIfFailed(::LoadFromWICFile(path.c_str(), WIC_FLAGS_FORCE_RGB, nullptr, srcLoaded));

    // Pictures that say they are sRGB are made linear, others are taken as they are.
    const bool isSRGB = srcLoaded.GetMetadata().format == DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;
    if (!isSRGB && srcLoaded.GetMetadata().format != DXGI_FORMAT_R8G8B8A8_UNORM)
    {
        ScratchImage converted;
        ThrowIfFailed(::Convert(*srcLoaded.GetImage(0, 0, 0), DXGI_FORMAT_R8G8B8A8_UNORM, TEX_FILTER_DEFAULT, TEX_THRESHOLD_DEFAULT, converted));
        srcLoaded = std::move(converted);
    }
    const Image& source = *srcLoaded.GetImage(0, 0, 0);
    std::vector<uint8> panorama(source.width * source.height * 4);
    for (size_t y = 0; y < source.height; ++y)
        ::memcpy(&panorama[y * source.width * 4], source.pixels + y * source.rowPitch, source.width * 4);
    if (isSRGB)
        LinearFromSRGB(panorama);

    const std::vector<uint8> sides = PanoramaToCube(panorama, static_cast<uint32>(source.width), static_cast<uint32>(source.height), faceSize);
    ScratchImage cubeImage;
    ThrowIfFailed(cubeImage.InitializeCube(DXGI_FORMAT_R8G8B8A8_UNORM, faceSize, faceSize, 1, 1));
    const size_t rowBytes = static_cast<size_t>(faceSize) * 4;
    for (size_t row = 0; row < faceSize * size_t(6); ++row)
    {
        const Image& side = *cubeImage.GetImage(0, row / faceSize, 0);
        ::memcpy(side.pixels + row % faceSize * side.rowPitch, &sides[row * rowBytes], rowBytes);
    }

    // Upload to GPU (same CreateTexture/PrepareUpload/UpdateSubresources pattern as Texture.cpp)
    GraphicsDevice* device = ZNGraphicsContext::GetInstance().GetAs<GraphicsDevice>();

    ThrowIfFailed(::CreateTexture(device->Device().Get(), cubeImage.GetMetadata(), &cubeResource));

    std::vector<D3D12_SUBRESOURCE_DATA> subResources;
    ThrowIfFailed(::PrepareUpload(device->Device().Get(), cubeImage.GetImages(), cubeImage.GetImageCount(),
                                   cubeImage.GetMetadata(), subResources));

    const uint64 bufferSize = ::GetRequiredIntermediateSize(cubeResource.Get(), 0, static_cast<uint32>(subResources.size()));

    D3D12_HEAP_PROPERTIES heapProp = CD3DX12_HEAP_PROPERTIES(D3D12_HEAP_TYPE_UPLOAD);
    D3D12_RESOURCE_DESC uploadDesc = CD3DX12_RESOURCE_DESC::Buffer(bufferSize);

    ComPtr<ID3D12Resource> uploadHeap;
    ThrowIfFailed(device->Device()->CreateCommittedResource(
        &heapProp, D3D12_HEAP_FLAG_NONE, &uploadDesc,
        D3D12_RESOURCE_STATE_GENERIC_READ, nullptr, IID_PPV_ARGS(uploadHeap.GetAddressOf())));

    CommandQueue* queue = ZNGraphicsContext::GetInstance().GetAs<CommandQueue>();
    // UpdateSubresources returns bytes uploaded (UINT64), 0 on failure — not an HRESULT. Wrapping
    // it in ThrowIfFailed truncated the byte count to HRESULT (C4244); check the sentinel instead.
    const UINT64 uploadedBytes = ::UpdateSubresources(queue->ResourceCommandList(), cubeResource.Get(),
        uploadHeap.Get(), 0, 0, static_cast<uint32>(subResources.size()), subResources.data());
    if (uploadedBytes == 0)
        ThrowIfFailed(E_FAIL);

    CD3DX12_RESOURCE_BARRIER barrier = CD3DX12_RESOURCE_BARRIER::Transition(
        cubeResource.Get(), D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
    queue->ResourceCommandList()->ResourceBarrier(1, &barrier);

    queue->FlushResourceQueue(); // synchronous; safe to let uploadHeap go out of scope after this

    D3D12_DESCRIPTOR_HEAP_DESC srvHeapDesc = {};
    srvHeapDesc.NumDescriptors = 1;
    srvHeapDesc.Type = D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV;
    srvHeapDesc.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_NONE;
    device->Device()->CreateDescriptorHeap(&srvHeapDesc, IID_PPV_ARGS(&srvHeap));
    srvHandle = srvHeap->GetCPUDescriptorHandleForHeapStart();

    D3D12_SHADER_RESOURCE_VIEW_DESC srvDesc = {};
    srvDesc.Format = srgb ? DirectX::MakeSRGB(cubeImage.GetMetadata().format) : cubeImage.GetMetadata().format;
    srvDesc.ViewDimension = D3D12_SRV_DIMENSION_TEXTURECUBE;
    srvDesc.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
    srvDesc.TextureCube.MipLevels = 1;
    srvDesc.TextureCube.MostDetailedMip = 0;
    device->Device()->CreateShaderResourceView(cubeResource.Get(), &srvDesc, srvHandle);
}
