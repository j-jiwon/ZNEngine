#include "RenderCommands.h"
#include "CommandQueue.h"
#include "ConstantBuffer.h"
#include "Mesh.h"
#include "Pipeline.h"
#include "RenderTexture.h"
#include "RootSignature.h"
#include "TableDescriptorHeap.h"
#include "Texture.h"
#include "ZNFramework.h"

using namespace ZNFramework;

namespace
{
	SRV_REGISTER ToRegister(uint32 slot) { return static_cast<SRV_REGISTER>(static_cast<uint32>(SRV_REGISTER::t0) + slot); }
}

void RenderCommands::Begin(ZNRenderTexture& target, bool clear)
{
	RenderTexture& texture = static_cast<RenderTexture&>(target);
	Transition(texture, D3D12_RESOURCE_STATE_RENDER_TARGET);

	const D3D12_VIEWPORT viewport = { 0.0f, 0.0f, static_cast<float>(texture.GetWidth()), static_cast<float>(texture.GetHeight()), 0.0f, 1.0f };
	const D3D12_RECT     scissor  = { 0, 0, static_cast<LONG>(texture.GetWidth()), static_cast<LONG>(texture.GetHeight()) };
	cmd->RSSetViewports(1, &viewport);
	cmd->RSSetScissorRects(1, &scissor);
	const D3D12_CPU_DESCRIPTOR_HANDLE rtv = texture.GetRTV();
	const D3D12_CPU_DESCRIPTOR_HANDLE dsv = texture.GetDSV();   // 0 without depth
	cmd->OMSetRenderTargets(1, &rtv, FALSE, dsv.ptr ? &dsv : nullptr);
	if (clear)
	{
		cmd->ClearRenderTargetView(rtv, texture.GetClearColor(), 0, nullptr);
		if (dsv.ptr)
			cmd->ClearDepthStencilView(dsv, D3D12_CLEAR_FLAG_DEPTH, 1.0f, 0, 0, nullptr);
	}

	// Passes that do not use this class yet leave their own heap behind.
	const ZNGraphicsContext& context = ZNGraphicsContext::GetInstance();
	ID3D12DescriptorHeap* heap = context.GetAs<TableDescriptorHeap>()->GetDescriptorHeap().Get();
	cmd->SetDescriptorHeaps(1, &heap);
	cmd->SetGraphicsRootSignature(context.GetAs<RootSignature>()->GetSignature().Get());
}

void RenderCommands::SetPipeline(const ZNPipeline& pipeline)
{
	cmd->SetPipelineState(static_cast<const Pipeline&>(pipeline).GetState());
}

void RenderCommands::SetTexture(uint32 slot, ZNRenderTexture& texture)
{
	RenderTexture& source = static_cast<RenderTexture&>(texture);
	Transition(source, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
	ZNGraphicsContext::GetInstance().GetAs<TableDescriptorHeap>()->SetSRV(source.GetSRVCpuHandle(), ToRegister(slot));
}

void RenderCommands::SetTexture(uint32 slot, const ZNTexture& texture)
{
	ZNGraphicsContext::GetInstance().GetAs<TableDescriptorHeap>()->SetSRV(static_cast<const Texture&>(texture).GetCpuHandle(), ToRegister(slot));
}

void RenderCommands::SetBuffer(uint32 slot, const void* data, uint32 stride, uint32 count)
{
	const ZNGraphicsContext& context = ZNGraphicsContext::GetInstance();
	context.GetAs<TableDescriptorHeap>()->SetSRV(context.GetAs<CommandQueue>()->PushBuffer(data, stride, count), ToRegister(slot));
}

void RenderCommands::SetConstants(uint32 slot, const void* data, uint32 bytes)
{
	const ZNGraphicsContext& context = ZNGraphicsContext::GetInstance();
	context.GetAs<TableDescriptorHeap>()->SetCBV(context.GetAs<ConstantBuffer>()->PushData(0, data, bytes),
		static_cast<CBV_REGISTER>(slot));
}

void RenderCommands::Draw(uint32 vertices)
{
	ZNGraphicsContext::GetInstance().GetAs<TableDescriptorHeap>()->CommitTable();
	cmd->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
	cmd->DrawInstanced(vertices, 1, 0, 0);
}

void RenderCommands::Draw(const ZNMesh& mesh, uint32 instances)
{
	ZNGraphicsContext::GetInstance().GetAs<TableDescriptorHeap>()->CommitTable();
	static_cast<const Mesh&>(mesh).Draw(cmd, instances);
}

void RenderCommands::Transition(RenderTexture& texture, D3D12_RESOURCE_STATES state)
{
	if (texture.State() == state)
		return;
	const auto barrier = CD3DX12_RESOURCE_BARRIER::Transition(texture.GetResource(), texture.State(), state);
	cmd->ResourceBarrier(1, &barrier);
	texture.State() = state;
}
