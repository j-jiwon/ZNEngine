#include "LampShadows.h"
#include "CommandQueue.h"
#include "GraphicsDevice.h"
#include "ZNFramework.h"

using namespace ZNFramework;

namespace
{
    constexpr int kFilledPerFrame = 4;   // switching on all lamps of a house at once must not make the picture stop

    // The sides of a cube map, in the order of D3D12.
    const struct { ZNVector3 direction, up; } kSides[6] = {
        { ZNVector3( 1.0f,  0.0f,  0.0f), ZNVector3(0.0f, 1.0f,  0.0f) },
        { ZNVector3(-1.0f,  0.0f,  0.0f), ZNVector3(0.0f, 1.0f,  0.0f) },
        { ZNVector3( 0.0f,  1.0f,  0.0f), ZNVector3(0.0f, 0.0f, -1.0f) },
        { ZNVector3( 0.0f, -1.0f,  0.0f), ZNVector3(0.0f, 0.0f,  1.0f) },
        { ZNVector3( 0.0f,  0.0f,  1.0f), ZNVector3(0.0f, 1.0f,  0.0f) },
        { ZNVector3( 0.0f,  0.0f, -1.0f), ZNVector3(0.0f, 1.0f,  0.0f) },
    };

    bool Same(const ZNVector3& a, const ZNVector3& b) { return a.x == b.x && a.y == b.y && a.z == b.z; }
}

void LampShadows::Init()
{
    ID3D12Device* device = ZNGraphicsContext::GetInstance().GetAs<GraphicsDevice>()->Device().Get();

    D3D12_DESCRIPTOR_HEAP_DESC heap = {};
    heap.Type = D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV;
    heap.NumDescriptors = 1;
    ThrowIfFailed(device->CreateDescriptorHeap(&heap, IID_PPV_ARGS(&srvHeap)));

    // Without a texture for now, which reads as 0.
    D3D12_SHADER_RESOURCE_VIEW_DESC srv = {};
    srv.Format = DXGI_FORMAT_R32_FLOAT;
    srv.ViewDimension = D3D12_SRV_DIMENSION_TEXTURECUBEARRAY;
    srv.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
    srv.TextureCubeArray.MipLevels = 1;
    srv.TextureCubeArray.NumCubes = kLamps;
    device->CreateShaderResourceView(texture.Get(), &srv, GetSRV());
}

void LampShadows::CreateTexture()
{
    ID3D12Device* device = ZNGraphicsContext::GetInstance().GetAs<GraphicsDevice>()->Device().Get();

    const D3D12_RESOURCE_DESC desc = CD3DX12_RESOURCE_DESC::Tex2D(DXGI_FORMAT_R32_TYPELESS, kSize, kSize, kLamps * 6, 1, 1, 0,
                                                                  D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL);
    const D3D12_HEAP_PROPERTIES properties = CD3DX12_HEAP_PROPERTIES(D3D12_HEAP_TYPE_DEFAULT);
    const CD3DX12_CLEAR_VALUE   clear(DXGI_FORMAT_D32_FLOAT, 1.0f, 0);
    ThrowIfFailed(device->CreateCommittedResource(&properties, D3D12_HEAP_FLAG_NONE, &desc, state, &clear, IID_PPV_ARGS(&texture)));

    D3D12_DESCRIPTOR_HEAP_DESC heap = {};
    heap.Type = D3D12_DESCRIPTOR_HEAP_TYPE_DSV;
    heap.NumDescriptors = kLamps * 6;
    ThrowIfFailed(device->CreateDescriptorHeap(&heap, IID_PPV_ARGS(&dsvHeap)));
    CD3DX12_CPU_DESCRIPTOR_HANDLE handle(dsvHeap->GetCPUDescriptorHandleForHeapStart());
    for (uint32 side = 0; side < kLamps * 6; ++side)
    {
        D3D12_DEPTH_STENCIL_VIEW_DESC dsv = {};
        dsv.Format = DXGI_FORMAT_D32_FLOAT;
        dsv.ViewDimension = D3D12_DSV_DIMENSION_TEXTURE2DARRAY;
        dsv.Texture2DArray.FirstArraySlice = side;
        dsv.Texture2DArray.ArraySize = 1;
        device->CreateDepthStencilView(texture.Get(), &dsv, handle);
        handle.Offset(1, device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_DSV));
    }
    Init();   // the view again, now of the texture
}

void LampShadows::Update(ID3D12GraphicsCommandList* cmd, const std::vector<ZNPointLight*>& lights, uint64 casters,
                         const std::function<void(const ZNMatrix4&)>& draw)
{
    for (Slot& slot : slots)
        slot.light = nullptr;

    // Lamps swap places in the list as others go on and off, so they are found again by where they are.
    std::vector<const ZNPointLight*> looking;
    for (const ZNPointLight* light : lights)
    {
        if (!light || !light->GetCastShadow() || light->GetIntensity() <= 0.0f)
            continue;
        Slot* own = std::find_if(std::begin(slots), std::end(slots), [&](const Slot& slot) {
            return slot.filled && !slot.light && Same(slot.position, light->GetPosition()) && slot.radius == light->GetRadius(); });
        if (own != std::end(slots))
            own->light = light;
        else
            looking.push_back(light);
    }
    for (const ZNPointLight* light : looking)
    {
        // Rather a cube that was never used than one of a lamp that may go on again.
        Slot* own = std::find_if(std::begin(slots), std::end(slots), [](const Slot& slot) { return !slot.light && !slot.filled; });
        if (own == std::end(slots))
            own = std::find_if(std::begin(slots), std::end(slots), [](const Slot& slot) { return !slot.light; });
        if (own == std::end(slots))
            break;
        *own = Slot{ light->GetPosition(), light->GetRadius(), 0, false, light };
    }

    // First those that have no shadow at all, then outdated ones.
    int left = kFilledPerFrame;
    for (const bool outdated : { false, true })
        for (uint32 i = 0; i < kLamps && left > 0; ++i)
        {
            Slot& slot = slots[i];
            if (!slot.light || slot.filled != outdated || (outdated && slot.casters == casters))
                continue;
            if (!texture)
                CreateTexture();
            Fill(cmd, i, draw);
            slot.casters = casters;
            slot.filled = true;
            --left;
        }
    if (texture)
        Transition(cmd, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
}

void LampShadows::Fill(ID3D12GraphicsCommandList* cmd, uint32 slot, const std::function<void(const ZNMatrix4&)>& draw)
{
    ZNGraphicsContext& context = ZNGraphicsContext::GetInstance();
    CommandQueue* queue = context.GetAs<CommandQueue>();
    const uint32 step = context.GetAs<GraphicsDevice>()->Device()->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_DSV);

    Transition(cmd, D3D12_RESOURCE_STATE_DEPTH_WRITE);
    const D3D12_VIEWPORT viewport = { 0.0f, 0.0f, static_cast<float>(kSize), static_cast<float>(kSize), 0.0f, 1.0f };
    const D3D12_RECT     area = { 0, 0, static_cast<LONG>(kSize), static_cast<LONG>(kSize) };
    cmd->RSSetViewports(1, &viewport);
    cmd->RSSetScissorRects(1, &area);

    // It is kept, so not in wireframe.
    const ViewMode viewMode = queue->GetViewMode();
    queue->SetViewMode(ViewMode::Lit);
    ZNCamera camera;
    camera.SetPerspective(3.14159265f / 2.0f, 1.0f, kNear, slots[slot].radius);
    for (uint32 side = 0; side < 6; ++side)
    {
        const CD3DX12_CPU_DESCRIPTOR_HANDLE dsv(dsvHeap->GetCPUDescriptorHandleForHeapStart(), slot * 6 + side, step);
        cmd->ClearDepthStencilView(dsv, D3D12_CLEAR_FLAG_DEPTH, 1.0f, 0, 0, nullptr);
        cmd->OMSetRenderTargets(0, nullptr, FALSE, &dsv);
        camera.SetView(slots[slot].position, slots[slot].position + kSides[side].direction, kSides[side].up);
        draw(camera.ViewProjectionMatrix());
    }
    queue->SetViewMode(viewMode);
}

void LampShadows::Transition(ID3D12GraphicsCommandList* cmd, D3D12_RESOURCE_STATES to)
{
    if (state == to)
        return;
    const D3D12_RESOURCE_BARRIER barrier = CD3DX12_RESOURCE_BARRIER::Transition(texture.Get(), state, to);
    cmd->ResourceBarrier(1, &barrier);
    state = to;
}

int LampShadows::SlotOf(const ZNPointLight* light) const
{
    if (!light->GetCastShadow())
        return None;
    for (uint32 i = 0; i < kLamps; ++i)
        if (slots[i].light == light)
            return slots[i].filled ? static_cast<int>(i) : NotYet;
    return None;
}
