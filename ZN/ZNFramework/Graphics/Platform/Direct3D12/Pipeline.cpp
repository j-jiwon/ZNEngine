#include "Pipeline.h"
#include "CommandQueue.h"
#include "GraphicsDevice.h"
#include "ShaderCompiler.h"
#include "ZNFramework.h"
#include <sstream>
#include <stdexcept>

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

Pipeline::Pipeline(const PipelineDesc& desc)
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
	d3d.pRootSignature        = ZNGraphicsContext::GetInstance().GetAs<CommandQueue>()->GetRootSignature().GetSignature().Get();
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

	const HRESULT hr = ZNGraphicsContext::GetInstance().GetAs<GraphicsDevice>()->Device()->CreateGraphicsPipelineState(&d3d, IID_PPV_ARGS(&state));
	if (FAILED(hr))
	{
		std::ostringstream message;
		message << file.string() << ": no pipeline, HRESULT=0x" << std::hex << std::uppercase << static_cast<unsigned long>(hr);
		throw std::runtime_error(message.str());
	}
}
