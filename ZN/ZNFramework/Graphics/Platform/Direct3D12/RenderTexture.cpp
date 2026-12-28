#include "RenderTexture.h"
#include "GraphicsDevice.h"
#include "ZNFramework.h"

using namespace ZNFramework;

namespace ZNFramework::Platform::Direct3D
{
    ZNRenderTexture* CreateRenderTexture(uint32 width, uint32 height, TextureFormat format, bool depth)
    {
        auto* texture = new RenderTexture();
        texture->Init(width, height, format == TextureFormat::Depth ? DXGI_FORMAT_UNKNOWN : ToDXGI(format), depth || format == TextureFormat::Depth ? DXGI_FORMAT_D32_FLOAT : DXGI_FORMAT_UNKNOWN);
        return texture;
    }
}

void RenderTexture::Init(uint32 inWidth, uint32 inHeight,
                         DXGI_FORMAT inColorFormat, DXGI_FORMAT inDepthFormat)
{
    width       = inWidth;
    height      = inHeight;
    colorFormat = inColorFormat;
    depthFormat = inDepthFormat;
    depthOnly   = colorFormat == DXGI_FORMAT_UNKNOWN;
    Create();
}

void RenderTexture::Wrap(ComPtr<ID3D12Resource> resource, D3D12_RESOURCE_STATES inState, DXGI_FORMAT readAs)
{
    const D3D12_RESOURCE_DESC desc = resource->GetDesc();
    colorResource = std::move(resource);
    state         = inState;
    width         = static_cast<uint32>(desc.Width);
    height        = desc.Height;
    colorFormat   = readAs;
    depthFormat   = DXGI_FORMAT_UNKNOWN;

    if (desc.Flags & D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET)
        CreateRTV();
    if (readAs != DXGI_FORMAT_UNKNOWN)
        CreateSRV();
}

void RenderTexture::Resize(uint32 inWidth, uint32 inHeight)
{
    colorResource.Reset();
    depthResource.Reset();
    rtvHeap.Reset();
    srvHeap.Reset();
    dsvHeap.Reset();

    width  = inWidth;
    height = inHeight;
    Create();
}

void RenderTexture::Create()
{
    if (!depthOnly)
    {
        CreateColorResource();
        CreateRTV();
    }
    CreateDepthResource();
    CreateSRV();
    CreateDSV();
}

void RenderTexture::CreateColorResource()
{
    GraphicsDevice* device = ZNGraphicsContext::GetInstance().GetAs<GraphicsDevice>();

    D3D12_RESOURCE_DESC desc = CD3DX12_RESOURCE_DESC::Tex2D(
        colorFormat, width, height, 1, 1, 1, 0,
        D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET);

    D3D12_HEAP_PROPERTIES heapProps = CD3DX12_HEAP_PROPERTIES(D3D12_HEAP_TYPE_DEFAULT);

    D3D12_CLEAR_VALUE clearValue = {};
    clearValue.Format   = colorFormat;
    memcpy(clearValue.Color, clearColor, sizeof(clearValue.Color));

    ThrowIfFailed(device->Device()->CreateCommittedResource(
        &heapProps, D3D12_HEAP_FLAG_NONE, &desc,
        D3D12_RESOURCE_STATE_RENDER_TARGET, &clearValue,
        IID_PPV_ARGS(&colorResource)));
    state = D3D12_RESOURCE_STATE_RENDER_TARGET;
}

void RenderTexture::CreateDepthResource()
{
    if (depthFormat == DXGI_FORMAT_UNKNOWN)
        return;
    GraphicsDevice* device = ZNGraphicsContext::GetInstance().GetAs<GraphicsDevice>();

    D3D12_RESOURCE_DESC desc = CD3DX12_RESOURCE_DESC::Tex2D(
        depthOnly ? DXGI_FORMAT_R32_TYPELESS : depthFormat, width, height, 1, 1, 1, 0,
        D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL);

    D3D12_HEAP_PROPERTIES heapProps = CD3DX12_HEAP_PROPERTIES(D3D12_HEAP_TYPE_DEFAULT);
    D3D12_CLEAR_VALUE clearValue    = CD3DX12_CLEAR_VALUE(depthFormat, 1.0f, 0);

    ThrowIfFailed(device->Device()->CreateCommittedResource(
        &heapProps, D3D12_HEAP_FLAG_NONE, &desc,
        D3D12_RESOURCE_STATE_DEPTH_WRITE, &clearValue,
        IID_PPV_ARGS(&depthResource)));

    if (depthOnly)
    {
        colorResource = depthResource;   // what GetResource and the reading below mean
        state = D3D12_RESOURCE_STATE_DEPTH_WRITE;
    }
}

void RenderTexture::CreateRTV()
{
    GraphicsDevice* device = ZNGraphicsContext::GetInstance().GetAs<GraphicsDevice>();

    D3D12_DESCRIPTOR_HEAP_DESC heapDesc = {};
    heapDesc.Type           = D3D12_DESCRIPTOR_HEAP_TYPE_RTV;
    heapDesc.NumDescriptors = 1;
    heapDesc.Flags          = D3D12_DESCRIPTOR_HEAP_FLAG_NONE;

    ThrowIfFailed(device->Device()->CreateDescriptorHeap(&heapDesc, IID_PPV_ARGS(&rtvHeap)));
    rtvHandle = rtvHeap->GetCPUDescriptorHandleForHeapStart();
    device->Device()->CreateRenderTargetView(colorResource.Get(), nullptr, rtvHandle);
}

void RenderTexture::CreateSRV()
{
    GraphicsDevice* device = ZNGraphicsContext::GetInstance().GetAs<GraphicsDevice>();

    D3D12_DESCRIPTOR_HEAP_DESC heapDesc = {};
    heapDesc.Type           = D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV;
    heapDesc.NumDescriptors = 1;
    heapDesc.Flags          = D3D12_DESCRIPTOR_HEAP_FLAG_NONE; // CPU-side; copied into shader-visible heap per frame

    ThrowIfFailed(device->Device()->CreateDescriptorHeap(&heapDesc, IID_PPV_ARGS(&srvHeap)));
    srvHandle = srvHeap->GetCPUDescriptorHandleForHeapStart();

    D3D12_SHADER_RESOURCE_VIEW_DESC srvDesc = {};
    srvDesc.Format                    = depthOnly ? DXGI_FORMAT_R32_FLOAT : colorFormat;
    srvDesc.ViewDimension             = D3D12_SRV_DIMENSION_TEXTURE2D;
    srvDesc.Shader4ComponentMapping   = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
    srvDesc.Texture2D.MipLevels       = 1;

    device->Device()->CreateShaderResourceView(colorResource.Get(), &srvDesc, srvHandle);
}

void RenderTexture::CreateDSV()
{
    if (depthFormat == DXGI_FORMAT_UNKNOWN)
        return;
    GraphicsDevice* device = ZNGraphicsContext::GetInstance().GetAs<GraphicsDevice>();

    D3D12_DESCRIPTOR_HEAP_DESC heapDesc = {};
    heapDesc.Type           = D3D12_DESCRIPTOR_HEAP_TYPE_DSV;
    heapDesc.NumDescriptors = 1;
    heapDesc.Flags          = D3D12_DESCRIPTOR_HEAP_FLAG_NONE;

    ThrowIfFailed(device->Device()->CreateDescriptorHeap(&heapDesc, IID_PPV_ARGS(&dsvHeap)));
    dsvHandle = dsvHeap->GetCPUDescriptorHandleForHeapStart();

    D3D12_DEPTH_STENCIL_VIEW_DESC view = {};
    view.Format        = depthFormat;
    view.ViewDimension = D3D12_DSV_DIMENSION_TEXTURE2D;
    device->Device()->CreateDepthStencilView(depthResource.Get(), &view, dsvHandle);
}
