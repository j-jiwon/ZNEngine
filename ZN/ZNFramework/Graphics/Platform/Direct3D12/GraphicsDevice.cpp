#include "GraphicsDevice.h"
#include "CommandQueue.h"
#include "SwapChain.h"
#include <iostream>

using namespace ZNFramework;

namespace ZNFramework::Platform::Direct3D
{
	ZNGraphicsDevice* CreateGraphicsDevice()
	{
		return new GraphicsDevice();
	}
}

GraphicsDevice::GraphicsDevice()
{
#ifdef _DEBUG
    ThrowIfFailed(::D3D12GetDebugInterface(IID_PPV_ARGS(&debugController)));
    debugController->EnableDebugLayer();

    // Also checks what shaders read, but adds seconds to the start and much to every frame. Only when asked for.
    if (::GetEnvironmentVariableA("ZN_GPU_CHECK", nullptr, 0) > 0)
    {
        ComPtr<ID3D12Debug1> debugController1;
        ThrowIfFailed(debugController.As(&debugController1));
        debugController1->SetEnableGPUBasedValidation(TRUE);
    }
#endif

    //device.Reset();
    //fence.Reset();

    CreateDXGIFactory1(IID_PPV_ARGS(&factory));
    ThrowIfFailed(D3D12CreateDevice(nullptr, D3D_FEATURE_LEVEL_12_0, IID_PPV_ARGS(&device)));

#ifdef _DEBUG
    ComPtr<ID3D12InfoQueue> infoQueue;
    ThrowIfFailed(device.As(&infoQueue));
    // The breaks below end the app, so say what was wrong first.
    ComPtr<ID3D12InfoQueue1> infoQueue1;
    if (SUCCEEDED(device.As(&infoQueue1)))
    {
        const auto print = [](D3D12_MESSAGE_CATEGORY, D3D12_MESSAGE_SEVERITY severity, D3D12_MESSAGE_ID, LPCSTR text, void*) {
            if (severity <= D3D12_MESSAGE_SEVERITY_ERROR)
                std::cerr << "D3D12: " << text << std::endl;
        };
        DWORD cookie = 0;
        infoQueue1->RegisterMessageCallback(print, D3D12_MESSAGE_CALLBACK_FLAG_NONE, nullptr, &cookie);
    }
    ThrowIfFailed(infoQueue->SetBreakOnSeverity(D3D12_MESSAGE_SEVERITY_CORRUPTION, TRUE));
    ThrowIfFailed(infoQueue->SetBreakOnSeverity(D3D12_MESSAGE_SEVERITY_ERROR, TRUE));
#endif
    //ThrowIfFailed(device->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&fence)));

    // Find the adapter that matches the created device via LUID, then QI for IDXGIAdapter3
    LUID luid = device->GetAdapterLuid();
    ComPtr<IDXGIAdapter1> adapter1;
    for (UINT i = 0; factory->EnumAdapters1(i, &adapter1) != DXGI_ERROR_NOT_FOUND; ++i)
    {
        DXGI_ADAPTER_DESC1 desc;
        adapter1->GetDesc1(&desc);
        if (desc.AdapterLuid.LowPart == luid.LowPart && desc.AdapterLuid.HighPart == luid.HighPart)
        {
            adapter1.As(&adapter3);
            break;
        }
    }
}

float GraphicsDevice::GetGpuMemoryUsageMB() const
{
    if (!adapter3) return 0.0f;
    DXGI_QUERY_VIDEO_MEMORY_INFO info = {};
    adapter3->QueryVideoMemoryInfo(0, DXGI_MEMORY_SEGMENT_GROUP_LOCAL, &info);
    return static_cast<float>(info.CurrentUsage) / (1024.0f * 1024.0f);
}

float GraphicsDevice::GetGpuMemoryBudgetMB() const
{
    if (!adapter3) return 0.0f;
    DXGI_QUERY_VIDEO_MEMORY_INFO info = {};
    adapter3->QueryVideoMemoryInfo(0, DXGI_MEMORY_SEGMENT_GROUP_LOCAL, &info);
    return static_cast<float>(info.Budget) / (1024.0f * 1024.0f);
}
