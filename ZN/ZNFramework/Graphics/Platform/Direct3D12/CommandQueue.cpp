#include "CommandQueue.h"
#include "GraphicsDevice.h"
#include "RenderTexture.h"
#include "SwapChain.h"
#include "ZNFramework/Core/ZNLog.h"
#include "ZNFramework/UI/Platform/Win32_DX12/ImGuiLayer.h"
#include "ZNFramework.h"

using namespace ZNFramework;

namespace ZNFramework::Platform::Direct3D
{
    uint64 GetUIImage(ZNRenderTexture& texture, int slot)
    {
        return ZNGraphicsContext::GetInstance().GetAs<CommandQueue>()->GetUIImage(texture, slot);
    }
}

void CommandQueue::Init(SwapChain* inSwapChain)
{
    device    = ZNGraphicsContext::GetInstance().GetAs<GraphicsDevice>();
    swapChain = inSwapChain;
    ID3D12Device* d3d = device->Device().Get();

    rootSignature.Init();
    // A place for the textures of each draw, and three for its constants. Enough for VehicleScene at x50
    // with instancing off, about 25 000 draws, so that the comparison with it is right.
    constants.Init(256, 98304);   // the most that SetConstants takes
    tables.Init(32768);

    D3D12_COMMAND_QUEUE_DESC queueDesc = {};
    queueDesc.Type  = D3D12_COMMAND_LIST_TYPE_DIRECT;
    queueDesc.Flags = D3D12_COMMAND_QUEUE_FLAG_NONE;
    ThrowIfFailed(d3d->CreateCommandQueue(&queueDesc, IID_PPV_ARGS(&queue)));

    ThrowIfFailed(d3d->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&commandAllocator)));
    ThrowIfFailed(d3d->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, commandAllocator.Get(), nullptr, IID_PPV_ARGS(&commandList)));
    commands.Init(*this);
    commandList->Close();

    ThrowIfFailed(d3d->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&resourceCommandAllocator)));
    ThrowIfFailed(d3d->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, resourceCommandAllocator.Get(), nullptr, IID_PPV_ARGS(&resourceCommandList)));

    ThrowIfFailed(d3d->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&fence)));
    fenceEvent = ::CreateEvent(nullptr, FALSE, FALSE, nullptr);

    D3D12_QUERY_HEAP_DESC queryHeapDesc = {};
    queryHeapDesc.Type  = D3D12_QUERY_HEAP_TYPE_TIMESTAMP;
    queryHeapDesc.Count = kMaxParts + 2;
    ThrowIfFailed(d3d->CreateQueryHeap(&queryHeapDesc, IID_PPV_ARGS(&timestampQueryHeap)));

    const D3D12_HEAP_PROPERTIES readbackHeap = CD3DX12_HEAP_PROPERTIES(D3D12_HEAP_TYPE_READBACK);
    const D3D12_RESOURCE_DESC   readbackDesc = CD3DX12_RESOURCE_DESC::Buffer((kMaxParts + 2) * sizeof(UINT64));
    ThrowIfFailed(d3d->CreateCommittedResource(&readbackHeap, D3D12_HEAP_FLAG_NONE, &readbackDesc,
        D3D12_RESOURCE_STATE_COPY_DEST, nullptr, IID_PPV_ARGS(&timestampReadbackBuffer)));
    queue->GetTimestampFrequency(&timestampFrequency);

    const D3D12_HEAP_PROPERTIES uploadHeap = CD3DX12_HEAP_PROPERTIES(D3D12_HEAP_TYPE_UPLOAD);
    const D3D12_RESOURCE_DESC   bufferDesc = CD3DX12_RESOURCE_DESC::Buffer(kBufferBytes);
    ThrowIfFailed(d3d->CreateCommittedResource(&uploadHeap, D3D12_HEAP_FLAG_NONE, &bufferDesc,
        D3D12_RESOURCE_STATE_GENERIC_READ, nullptr, IID_PPV_ARGS(&structBuffer)));
    ThrowIfFailed(structBuffer->Map(0, nullptr, &structMemory));

    D3D12_DESCRIPTOR_HEAP_DESC heapDesc = {};
    heapDesc.Type           = D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV;
    heapDesc.NumDescriptors = kViews;
    ThrowIfFailed(d3d->CreateDescriptorHeap(&heapDesc, IID_PPV_ARGS(&structViews)));
}

uint64 CommandQueue::GetUIImage(ZNRenderTexture& texture, int slot)
{
    if (!imguiLayer)
        return 0;
    RenderTexture& own = static_cast<RenderTexture&>(texture);
    commands.Transition(own, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
    // One number per pixel would be shown in red.
    if (own.IsDepth() || own.GetColorFormat() == DXGI_FORMAT_R32_FLOAT)
        return imguiLayer->SetGrayscaleTexture(device->Device().Get(), own.GetResource(), DXGI_FORMAT_R32_FLOAT, slot);
    return imguiLayer->SetTexture(device->Device().Get(), own.GetSRVCpuHandle(), slot);
}

D3D12_CPU_DESCRIPTOR_HANDLE CommandQueue::PushBuffer(const void* data, uint32 stride, uint32 count)
{
    const uint32 offset = (structBytesUsed + stride - 1) / stride;   // in elements, as the view wants it
    const uint32 room = kBufferBytes / stride > offset ? kBufferBytes / stride - offset : 0;
    if (count > room)
    {
        static bool warned = false;
        if (!warned)
            ZNLOG_WARN(LogChannel::Render, "The buffer for structs is full (%u bytes) - leaving some out. Increase kBufferBytes.", kBufferBytes);
        warned = true;
        count = room;
    }
    if (count > 0)
    {
        memcpy(static_cast<uint8_t*>(structMemory) + static_cast<size_t>(offset) * stride, data, static_cast<size_t>(count) * stride);
        structBytesUsed = (offset + count) * stride;
    }

    D3D12_CPU_DESCRIPTOR_HANDLE view = structViews->GetCPUDescriptorHandleForHeapStart();
    view.ptr += static_cast<SIZE_T>(structView++ % kViews) * device->Device()->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);

    // A view of nothing is an error, so a full buffer shows its last element.
    D3D12_SHADER_RESOURCE_VIEW_DESC desc = {};
    desc.Format                     = DXGI_FORMAT_UNKNOWN;
    desc.ViewDimension              = D3D12_SRV_DIMENSION_BUFFER;
    desc.Shader4ComponentMapping    = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
    desc.Buffer.FirstElement        = count > 0 ? offset : kBufferBytes / stride - 1;
    desc.Buffer.NumElements         = count > 0 ? count : 1;
    desc.Buffer.StructureByteStride = stride;
    device->Device()->CreateShaderResourceView(structBuffer.Get(), &desc, view);
    return view;
}

void CommandQueue::StartPart(const char* name)
{
    if (parts.size() >= kMaxParts)
        return;
    parts.push_back(name);
    commandList->EndQuery(timestampQueryHeap.Get(), D3D12_QUERY_TYPE_TIMESTAMP, static_cast<UINT>(parts.size()));
}

void CommandQueue::RenderBegin()
{
    commandAllocator->Reset();
    commandList->Reset(commandAllocator.Get(), nullptr);
    parts.clear();
    commandList->EndQuery(timestampQueryHeap.Get(), D3D12_QUERY_TYPE_TIMESTAMP, 0);

    // RenderCommands takes places from these from the start again.
    constants.Clear();
    tables.Clear();
    structBytesUsed = 0;
    structView      = 0;
}

void CommandQueue::RenderEnd()
{
    const UINT last = static_cast<UINT>(parts.size()) + 1;
    commandList->EndQuery(timestampQueryHeap.Get(), D3D12_QUERY_TYPE_TIMESTAMP, last);
    commandList->ResolveQueryData(timestampQueryHeap.Get(), D3D12_QUERY_TYPE_TIMESTAMP, 0, last + 1, timestampReadbackBuffer.Get(), 0);

    commands.Transition(swapChain->GetBackBuffer(), D3D12_RESOURCE_STATE_PRESENT);
    ThrowIfFailed(commandList->Close());

    ID3D12CommandList* lists[] = { commandList.Get() };
    queue->ExecuteCommandLists(_countof(lists), lists);

    swapChain->Present();
    WaitSync();
    ReadTimings();
}

void CommandQueue::ReadTimings()
{
    const size_t last = parts.size() + 1;
    const D3D12_RANGE readRange = { 0, (last + 1) * sizeof(UINT64) }, written = { 0, 0 };
    void* data = nullptr;
    if (timestampFrequency == 0 || FAILED(timestampReadbackBuffer->Map(0, &readRange, &data)))
        return;
    const UINT64* times = static_cast<const UINT64*>(data);
    const auto between = [&](size_t from, size_t to) { return static_cast<float>(times[to] - times[from]) / static_cast<float>(timestampFrequency) * 1000.0f; };
    gpuFrameTimeMs = between(0, last);
    partTimings.clear();
    for (size_t i = 0; i < parts.size(); ++i)
        partTimings.push_back({ parts[i], between(i + 1, i + 2) });
    timestampReadbackBuffer->Unmap(0, &written);
}

void CommandQueue::FlushResourceQueue()
{
    resourceCommandList->Close();

    ID3D12CommandList* lists[] = { resourceCommandList.Get() };
    queue->ExecuteCommandLists(_countof(lists), lists);

    WaitSync();

    resourceCommandAllocator->Reset();
    resourceCommandList->Reset(resourceCommandAllocator.Get(), nullptr);
}

void CommandQueue::WaitSync()
{
    fenceValue++;
    queue->Signal(fence.Get(), fenceValue);

    if (fence->GetCompletedValue() < fenceValue) {
        fence->SetEventOnCompletion(fenceValue, fenceEvent);
        ::WaitForSingleObject(fenceEvent, INFINITE);
    }
}
