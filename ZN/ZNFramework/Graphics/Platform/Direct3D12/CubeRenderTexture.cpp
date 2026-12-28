#include "CubeRenderTexture.h"
#include "GraphicsDevice.h"
#include "ZNFramework.h"

using namespace ZNFramework;

namespace ZNFramework::Platform::Direct3D
{
    ZNCubeTexture* CreateCubeTexture(uint32 size, uint32 mips, TextureFormat format, uint32 count)
    {
        auto* texture = new CubeRenderTexture();
        if (format == TextureFormat::Depth)
            texture->InitDepth(size, count);
        else
            texture->Init(size, mips, ToDXGI(format), DXGI_FORMAT_UNKNOWN);
        return texture;
    }
}

void CubeRenderTexture::Init(uint32 inSize, uint32 inMipLevels, DXGI_FORMAT inColorFormat, DXGI_FORMAT inDepthFormat)
{
    size        = inSize;
    mipLevels   = inMipLevels;
    colorFormat = inColorFormat;
    depthFormat = inDepthFormat;

    CreateColorResource();
    CreateDepthResource();
    CreateRTV();
    CreateSRV();
    CreateDSV();
}

void CubeRenderTexture::InitDepth(uint32 inSize, uint32 count)
{
    size       = inSize;
    depthCubes = count;

    CreateDepthResource();
    CreateSRV();
    CreateDSV();
    state = D3D12_RESOURCE_STATE_DEPTH_WRITE;
}

void CubeRenderTexture::CreateColorResource()
{
    GraphicsDevice* device = ZNGraphicsContext::GetInstance().GetAs<GraphicsDevice>();

    // DepthOrArraySize = 6: a cubemap is just a 2D texture array with 6 slices, tagged
    // TEXTURECUBE at the SRV level.
    D3D12_RESOURCE_DESC desc = CD3DX12_RESOURCE_DESC::Tex2D(
        colorFormat, size, size, 6, static_cast<UINT16>(mipLevels), 1, 0,
        D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET);

    D3D12_HEAP_PROPERTIES heapProps = CD3DX12_HEAP_PROPERTIES(D3D12_HEAP_TYPE_DEFAULT);

    D3D12_CLEAR_VALUE clearValue = {};
    clearValue.Format   = colorFormat;
    clearValue.Color[0] = 0.0f;
    clearValue.Color[1] = 0.0f;
    clearValue.Color[2] = 0.0f;
    clearValue.Color[3] = 1.0f;

    ThrowIfFailed(device->Device()->CreateCommittedResource(
        &heapProps, D3D12_HEAP_FLAG_NONE, &desc,
        D3D12_RESOURCE_STATE_RENDER_TARGET, &clearValue,
        IID_PPV_ARGS(&colorResource)));
}

void CubeRenderTexture::CreateDepthResource()
{
    if (depthFormat == DXGI_FORMAT_UNKNOWN)
        return;
    GraphicsDevice* device = ZNGraphicsContext::GetInstance().GetAs<GraphicsDevice>();

    D3D12_RESOURCE_DESC desc = CD3DX12_RESOURCE_DESC::Tex2D(
        IsDepth() ? DXGI_FORMAT_R32_TYPELESS : depthFormat, size, size, static_cast<UINT16>(IsDepth() ? depthCubes * 6 : 1), 1, 1, 0,
        D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL);

    D3D12_HEAP_PROPERTIES heapProps = CD3DX12_HEAP_PROPERTIES(D3D12_HEAP_TYPE_DEFAULT);
    D3D12_CLEAR_VALUE clearValue    = CD3DX12_CLEAR_VALUE(depthFormat, 1.0f, 0);

    ThrowIfFailed(device->Device()->CreateCommittedResource(
        &heapProps, D3D12_HEAP_FLAG_NONE, &desc,
        D3D12_RESOURCE_STATE_DEPTH_WRITE, &clearValue,
        IID_PPV_ARGS(&depthResource)));
    if (IsDepth())
        colorResource = depthResource;   // what GetResource and the reading below mean
}

void CubeRenderTexture::CreateRTV()
{
    GraphicsDevice* device = ZNGraphicsContext::GetInstance().GetAs<GraphicsDevice>();

    uint32 count = mipLevels * 6;

    D3D12_DESCRIPTOR_HEAP_DESC heapDesc = {};
    heapDesc.Type           = D3D12_DESCRIPTOR_HEAP_TYPE_RTV;
    heapDesc.NumDescriptors = count;
    heapDesc.Flags          = D3D12_DESCRIPTOR_HEAP_FLAG_NONE;

    ThrowIfFailed(device->Device()->CreateDescriptorHeap(&heapDesc, IID_PPV_ARGS(&rtvHeap)));

    uint32 rtvSize = device->Device()->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);
    D3D12_CPU_DESCRIPTOR_HANDLE handle = rtvHeap->GetCPUDescriptorHandleForHeapStart();

    rtvHandles.resize(count);

    for (uint32 mip = 0; mip < mipLevels; ++mip)
    {
        for (uint32 face = 0; face < 6; ++face)
        {
            D3D12_RENDER_TARGET_VIEW_DESC rtvDesc = {};
            rtvDesc.Format                         = colorFormat;
            rtvDesc.ViewDimension                  = D3D12_RTV_DIMENSION_TEXTURE2DARRAY;
            rtvDesc.Texture2DArray.MipSlice        = mip;
            rtvDesc.Texture2DArray.FirstArraySlice = face;
            rtvDesc.Texture2DArray.ArraySize       = 1;

            device->Device()->CreateRenderTargetView(colorResource.Get(), &rtvDesc, handle);
            rtvHandles[mip * 6 + face] = handle;
            handle.ptr += rtvSize;
        }
    }
}

void CubeRenderTexture::CreateSRV()
{
    GraphicsDevice* device = ZNGraphicsContext::GetInstance().GetAs<GraphicsDevice>();

    D3D12_DESCRIPTOR_HEAP_DESC heapDesc = {};
    heapDesc.Type           = D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV;
    heapDesc.NumDescriptors = 1;
    heapDesc.Flags          = D3D12_DESCRIPTOR_HEAP_FLAG_NONE; // CPU-side; copied into shader-visible heap per use

    ThrowIfFailed(device->Device()->CreateDescriptorHeap(&heapDesc, IID_PPV_ARGS(&srvHeap)));
    srvHandle = srvHeap->GetCPUDescriptorHandleForHeapStart();

    D3D12_SHADER_RESOURCE_VIEW_DESC srvDesc = {};
    srvDesc.Format                          = colorFormat;
    srvDesc.ViewDimension                   = D3D12_SRV_DIMENSION_TEXTURECUBE;
    srvDesc.Shader4ComponentMapping          = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
    srvDesc.TextureCube.MostDetailedMip     = 0;
    srvDesc.TextureCube.MipLevels            = mipLevels;
    srvDesc.TextureCube.ResourceMinLODClamp  = 0.0f;
    if (IsDepth())
    {
        srvDesc.Format                     = DXGI_FORMAT_R32_FLOAT;
        srvDesc.ViewDimension              = D3D12_SRV_DIMENSION_TEXTURECUBEARRAY;
        srvDesc.TextureCubeArray           = {};
        srvDesc.TextureCubeArray.MipLevels = 1;
        srvDesc.TextureCubeArray.NumCubes  = depthCubes;
    }

    device->Device()->CreateShaderResourceView(colorResource.Get(), &srvDesc, srvHandle);
}

void CubeRenderTexture::CreateDSV()
{
    if (depthFormat == DXGI_FORMAT_UNKNOWN)
        return;
    GraphicsDevice* device = ZNGraphicsContext::GetInstance().GetAs<GraphicsDevice>();

    D3D12_DESCRIPTOR_HEAP_DESC heapDesc = {};
    heapDesc.Type           = D3D12_DESCRIPTOR_HEAP_TYPE_DSV;
    heapDesc.NumDescriptors = (std::max<uint32>)(1, depthCubes * 6);
    heapDesc.Flags          = D3D12_DESCRIPTOR_HEAP_FLAG_NONE;

    ThrowIfFailed(device->Device()->CreateDescriptorHeap(&heapDesc, IID_PPV_ARGS(&dsvHeap)));
    const uint32 step = device->Device()->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_DSV);
    for (uint32 i = 0; i < heapDesc.NumDescriptors; ++i)
    {
        D3D12_DEPTH_STENCIL_VIEW_DESC view = {};
        view.Format                         = depthFormat;
        view.ViewDimension                  = D3D12_DSV_DIMENSION_TEXTURE2DARRAY;
        view.Texture2DArray.FirstArraySlice = i;
        view.Texture2DArray.ArraySize       = 1;
        dsvHandles.push_back({ dsvHeap->GetCPUDescriptorHandleForHeapStart().ptr + i * step });
        device->Device()->CreateDepthStencilView(depthResource.Get(), &view, dsvHandles.back());
    }
}
