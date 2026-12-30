#pragma once
#include "ZNFramework/Graphics/ZNCommandQueue.h"
#include "D3D12Utils.h"
#include "RenderCommands.h"
#include "ConstantBuffer.h"
#include "RootSignature.h"
#include "TableDescriptorHeap.h"
#include <vector>

namespace ZNFramework {

class GraphicsDevice;
class ImGuiLayer;
class SwapChain;

class CommandQueue : public ZNCommandQueue
{
public:
    CommandQueue() = default;
    ~CommandQueue() noexcept = default;

    void Init(SwapChain* inSwapChain);
    // Everything of a frame is told to GetCommands() between these two.
    void RenderBegin();
    void RenderEnd();
    void FlushResourceQueue();
    void WaitSync();

    ID3D12CommandQueue*        Queue()               const { return queue.Get(); }
    ID3D12GraphicsCommandList* CommandList()               { return commandList.Get(); }
    ID3D12GraphicsCommandList* ResourceCommandList()       { return resourceCommandList.Get(); }
    RenderCommands&            GetCommands()               { return commands; }
    RootSignature&             GetRootSignature()          { return rootSignature; }
    ConstantBuffer&            GetConstants()              { return constants; }
    TableDescriptorHeap&       GetTables()                 { return tables; }

    float GetGpuFrameTimeMs() const override { return gpuFrameTimeMs; }
    const std::vector<GpuPassTiming>& GetGpuPassTimings() const override { return partTimings; }
    void StartPart(const char* name);   // see ZNRenderCommands

    // Copies `count` structs to the next free place of this frame and returns a view of just those. The view
    // is good until it is copied into the table of a draw, the data until the end of the frame.
    D3D12_CPU_DESCRIPTOR_HANDLE PushBuffer(const void* data, uint32 stride, uint32 count);

    void   SetImGuiLayer(ImGuiLayer* layer) { imguiLayer = layer; }
    uint64 GetUIImage(ZNRenderTexture& texture, int slot);   // see Platform::GetUIImage

private:
    void ReadTimings();

    ComPtr<ID3D12CommandQueue>        queue;
    ComPtr<ID3D12CommandAllocator>    commandAllocator;
    ComPtr<ID3D12GraphicsCommandList> commandList;

    ComPtr<ID3D12CommandAllocator>    resourceCommandAllocator;
    ComPtr<ID3D12GraphicsCommandList> resourceCommandList;

    ComPtr<ID3D12Fence> fence;
    uint32              fenceValue = 0;
    HANDLE              fenceEvent = INVALID_HANDLE_VALUE;

    GraphicsDevice* device    = nullptr;
    SwapChain*      swapChain = nullptr;
    RenderCommands  commands;

    // How shaders get their textures and constants, the same for all of them.
    RootSignature       rootSignature;
    ConstantBuffer      constants;
    TableDescriptorHeap tables;

    ImGuiLayer*     imguiLayer = nullptr;

    // The time on the graphics card at the start of the frame, of each part, and at the end.
    static constexpr uint32 kMaxParts = 30;
    ComPtr<ID3D12QueryHeap>    timestampQueryHeap;
    ComPtr<ID3D12Resource>     timestampReadbackBuffer;
    UINT64                     timestampFrequency = 0;
    std::vector<const char*>   parts;          // of this frame
    std::vector<GpuPassTiming> partTimings;    // of the last one
    float                      gpuFrameTimeMs = 0.0f;

    // Enough for VehicleScene at x50 in all its views: one matrix per object and view.
    static constexpr uint32 kBufferBytes = 65536 * 64;
    static constexpr uint32 kViews       = 256;
    ComPtr<ID3D12Resource>       structBuffer;
    void*                        structMemory = nullptr;
    ComPtr<ID3D12DescriptorHeap> structViews;   // not for shaders: copied from here
    uint32                       structBytesUsed = 0;
    uint32                       structView      = 0;
};

} // namespace ZNFramework
