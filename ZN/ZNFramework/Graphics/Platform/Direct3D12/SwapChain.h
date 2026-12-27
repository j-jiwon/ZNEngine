#pragma once
#include "ZNFramework/Graphics/ZNSwapChain.h"
#include "RenderTexture.h"
#include <dxgi1_4.h> // IDXGISwapChain3::GetCurrentBackBufferIndex

namespace ZNFramework
{
	class ZNWindow;
	class CommandQueue;
	class GraphicsDevice;
	class SwapChain : public ZNSwapChain
	{
	public:
		SwapChain() = default;
		~SwapChain() noexcept = default;

		void Init(class ZNCommandQueue* inQueue) override;
		void Resize(uint32 inWidth, uint32 inHeight) override;

		ComPtr<IDXGISwapChain> GetSwapChain() { return swapChain; }

		// Query DXGI for the live back-buffer index every call instead of a manual counter — with
		// the flip model the two can drift apart (e.g. across ResizeBuffers), which would make us
		// render into a buffer that isn't the one being presented (a stale-looking screen).
		UINT GetCurrentBackBufferIndex() { return swapChain->GetCurrentBackBufferIndex(); }
		RenderTexture& GetBackBuffer() { return buffers[GetCurrentBackBufferIndex()]; }

		uint32 Width() override { return width; }
		uint32 Height() override { return height; }

		void Present();

	private:
		void CreateSwapChainInternal();
		void WrapBuffers();

	private:
		ComPtr<IDXGISwapChain3>	swapChain;
		RenderTexture buffers[SWAP_CHAIN_BUFFER_COUNT];

		GraphicsDevice* device;
		CommandQueue* queue;
		HWND hwnd;
		uint32 width;
		uint32 height;

		// Tearing support. Set at creation when the adapter/OS supports it; swapChainFlags must be
		// echoed on ResizeBuffers. Used on Present only while ZNGraphicsContext allows tearing.
		UINT swapChainFlags = 0; // DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING
		UINT presentFlags   = 0; // DXGI_PRESENT_ALLOW_TEARING
	};
}
