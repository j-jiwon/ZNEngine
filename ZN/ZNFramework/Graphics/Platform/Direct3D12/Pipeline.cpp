#include "Pipeline.h"
#include "CommandQueue.h"
#include "GraphicsDevice.h"
#include "ShaderCompiler.h"
#include "ZNFramework.h"
#include <algorithm>
#include <condition_variable>
#include <deque>
#include <functional>
#include <mutex>
#include <sstream>
#include <stdexcept>
#include <thread>

using namespace ZNFramework;

namespace ZNFramework::Platform::Direct3D
{
	ZNPipeline* CreatePipeline(const PipelineDesc& desc)
	{
		return new Pipeline(desc);
	}
}

namespace
{
	// The parts of a Vertex.
	const D3D12_INPUT_ELEMENT_DESC kVertexLayout[] = {
		{ "POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT,    0, 0,  D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
		{ "COLOR",    0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 12, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
		{ "TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT,       0, 28, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
		{ "NORMAL",   0, DXGI_FORMAT_R32G32B32_FLOAT,    0, 36, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
	};

	void SetBlend(D3D12_RENDER_TARGET_BLEND_DESC& blend, BlendMode mode)
	{
		if (mode == BlendMode::None)
			return;
		const bool add = mode == BlendMode::Add;
		blend.BlendEnable    = TRUE;
		blend.SrcBlend       = add ? D3D12_BLEND_ONE : D3D12_BLEND_SRC_ALPHA;
		blend.DestBlend      = add ? D3D12_BLEND_ONE : D3D12_BLEND_INV_SRC_ALPHA;
		blend.BlendOp        = D3D12_BLEND_OP_ADD;
		blend.SrcBlendAlpha  = D3D12_BLEND_ONE;
		blend.DestBlendAlpha = add ? D3D12_BLEND_ONE : D3D12_BLEND_ZERO;
		blend.BlendOpAlpha   = D3D12_BLEND_OP_ADD;
	}
}

// Kept by the threads too, so that the pipeline may be deleted meanwhile.
struct Pipeline::Work
{
	PipelineDesc desc;
	ComPtr<ID3D12Device> device;
	ComPtr<ID3D12RootSignature> signature;

	std::once_flag once;
	ComPtr<ID3D12PipelineState> state;

	void Make();
};

namespace
{
	// Threads that make pipelines, in the order they were asked for.
	class Workshop
	{
	public:
		static Workshop& Get()
		{
			static Workshop workshop;
			return workshop;
		}

		void Add(std::function<void()> job)
		{
			{
				std::lock_guard lock(mutex);
				jobs.push_back(std::move(job));
			}
			wake.notify_one();
		}

	private:
		Workshop()
		{
			const unsigned count = (std::max)(1u, (std::min)(8u, std::thread::hardware_concurrency() / 2));
			for (unsigned i = 0; i < count; ++i)
				threads.emplace_back([this] { Work(); });
		}

		~Workshop()
		{
			{
				std::lock_guard lock(mutex);
				done = true;
			}
			wake.notify_all();
			for (std::thread& thread : threads)
				thread.join();
		}

		void Work()
		{
			for (;;)
			{
				std::function<void()> job;
				{
					std::unique_lock lock(mutex);
					wake.wait(lock, [this] { return done || !jobs.empty(); });
					if (done)
						return;
					job = std::move(jobs.front());
					jobs.pop_front();
				}
				job();
			}
		}

		std::mutex mutex;
		std::condition_variable wake;
		std::deque<std::function<void()>> jobs;
		std::vector<std::thread> threads;
		bool done = false;
	};
}

Pipeline::Pipeline(const PipelineDesc& desc)
	: work(std::make_shared<Work>())
{
	work->desc = desc;
	work->device = ZNGraphicsContext::GetInstance().GetAs<GraphicsDevice>()->Device();
	work->signature = ZNGraphicsContext::GetInstance().GetAs<CommandQueue>()->GetRootSignature().GetSignature();
	Workshop::Get().Add([work = work] {
		try { std::call_once(work->once, [&] { work->Make(); }); }
		catch (const std::exception&) {}   // tried again, and told, by who needs it
	});
}

ID3D12PipelineState* Pipeline::GetState() const
{
	std::call_once(work->once, [this] { work->Make(); });
	return work->state.Get();
}

void Pipeline::Work::Make()
{
	const std::filesystem::path file = GetResourcePath() / L"Shaders" / desc.shader;
	D3D12_GRAPHICS_PIPELINE_STATE_DESC d3d = {};
	const ComPtr<ID3DBlob> vertex = CompileShader(file, "VS_Main", "vs_5_0");
	d3d.VS = { vertex->GetBufferPointer(), vertex->GetBufferSize() };
	ComPtr<ID3DBlob> pixel;
	if (desc.target != TextureFormat::Depth)   // only depth needs none
	{
		pixel = CompileShader(file, "PS_Main", "ps_5_0");
		d3d.PS = { pixel->GetBufferPointer(), pixel->GetBufferSize() };
		d3d.RTVFormats[d3d.NumRenderTargets++] = ToDXGI(desc.target);
		for (TextureFormat format : desc.moreTargets)
			d3d.RTVFormats[d3d.NumRenderTargets++] = ToDXGI(format);
	}

	d3d.InputLayout           = { kVertexLayout, _countof(kVertexLayout) };
	d3d.pRootSignature        = signature.Get();
	d3d.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
	d3d.SampleMask            = UINT_MAX;
	d3d.SampleDesc.Count      = 1;

	d3d.RasterizerState = CD3DX12_RASTERIZER_DESC(D3D12_DEFAULT);
	d3d.RasterizerState.FillMode = desc.wireframe ? D3D12_FILL_MODE_WIREFRAME : D3D12_FILL_MODE_SOLID;
	d3d.RasterizerState.CullMode = desc.hideBackFaces && !desc.wireframe ? D3D12_CULL_MODE_BACK : D3D12_CULL_MODE_NONE;
	d3d.RasterizerState.FrontCounterClockwise = TRUE;   // as ZNMeshFactory makes them

	d3d.BlendState = CD3DX12_BLEND_DESC(D3D12_DEFAULT);
	SetBlend(d3d.BlendState.RenderTarget[0], desc.blend);

	d3d.DepthStencilState = CD3DX12_DEPTH_STENCIL_DESC(D3D12_DEFAULT);
	d3d.DepthStencilState.DepthEnable    = desc.depth != DepthMode::None;
	d3d.DepthStencilState.DepthWriteMask = desc.depth == DepthMode::Write ? D3D12_DEPTH_WRITE_MASK_ALL : D3D12_DEPTH_WRITE_MASK_ZERO;
	d3d.DSVFormat = desc.depth == DepthMode::None ? DXGI_FORMAT_UNKNOWN : DXGI_FORMAT_D32_FLOAT;

	const HRESULT hr = device->CreateGraphicsPipelineState(&d3d, IID_PPV_ARGS(&state));
	if (FAILED(hr))
	{
		std::ostringstream message;
		message << file.string() << ": no pipeline, HRESULT=0x" << std::hex << std::uppercase << static_cast<unsigned long>(hr);
		throw std::runtime_error(message.str());
	}
}
