#include "RenderCommands.h"
#include "CommandQueue.h"
#include "ConstantBuffer.h"
#include "CubeRenderTexture.h"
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

void RenderCommands::StartPart(const char* name)
{
	ZNGraphicsContext::GetInstance().GetAs<CommandQueue>()->StartPart(name);
}

void RenderCommands::Begin(ZNRenderTexture& target, bool clear)
{
	Begin({ &target }, &target, clear);
}

void RenderCommands::Begin(const std::vector<ZNRenderTexture*>& targets, ZNRenderTexture* depth, bool clear)
{
	std::vector<D3D12_CPU_DESCRIPTOR_HANDLE> rtvs;
	for (ZNRenderTexture* target : targets)
	{
		RenderTexture& texture = static_cast<RenderTexture&>(*target);
		if (texture.IsDepth())
			continue;
		Transition(texture, D3D12_RESOURCE_STATE_RENDER_TARGET);
		rtvs.push_back(texture.GetRTV());
	}

	D3D12_CPU_DESCRIPTOR_HANDLE dsv = {};   // stays 0 without depth
	if (depth)
	{
		RenderTexture& texture = static_cast<RenderTexture&>(*depth);
		if (texture.IsDepth())
			Transition(texture, D3D12_RESOURCE_STATE_DEPTH_WRITE);
		dsv = texture.GetDSV();
	}

	cmd->OMSetRenderTargets(static_cast<UINT>(rtvs.size()), rtvs.data(), FALSE, dsv.ptr ? &dsv : nullptr);
	if (clear)
	{
		for (size_t i = 0; i < rtvs.size(); ++i)
			cmd->ClearRenderTargetView(rtvs[i], static_cast<RenderTexture*>(targets[i])->GetClearColor(), 0, nullptr);
		if (dsv.ptr)
			cmd->ClearDepthStencilView(dsv, D3D12_CLEAR_FLAG_DEPTH, 1.0f, 0, 0, nullptr);
	}

	const ZNRenderTexture& size = targets.empty() ? *depth : *targets.front();
	Prepare(size.GetWidth(), size.GetHeight());
}

void RenderCommands::Begin(ZNCubeTexture& target, uint32 side, uint32 mip)
{
	cube = static_cast<CubeRenderTexture*>(&target);
	Transition(cube->GetResource(), cube->State(), cube->IsDepth() ? D3D12_RESOURCE_STATE_DEPTH_WRITE : D3D12_RESOURCE_STATE_RENDER_TARGET);
	if (cube->IsDepth())
	{
		const D3D12_CPU_DESCRIPTOR_HANDLE dsv = cube->GetDSV(side);
		cmd->OMSetRenderTargets(0, nullptr, FALSE, &dsv);
		cmd->ClearDepthStencilView(dsv, D3D12_CLEAR_FLAG_DEPTH, 1.0f, 0, 0, nullptr);
	}
	else
	{
		constexpr float kBlack[] = { 0.0f, 0.0f, 0.0f, 1.0f };
		const D3D12_CPU_DESCRIPTOR_HANDLE rtv = cube->GetRTV(side, mip);
		cmd->OMSetRenderTargets(1, &rtv, FALSE, nullptr);
		cmd->ClearRenderTargetView(rtv, kBlack, 0, nullptr);
	}
	Prepare(cube->GetSize() >> mip, cube->GetSize() >> mip);
}

void RenderCommands::Begin(ZNCubeTexture& target, uint32 side, ZNRenderTexture& depth)
{
	cube = static_cast<CubeRenderTexture*>(&target);
	Transition(cube->GetResource(), cube->State(), D3D12_RESOURCE_STATE_RENDER_TARGET);
	RenderTexture& depthTexture = static_cast<RenderTexture&>(depth);
	if (depthTexture.IsDepth())
		Transition(depthTexture, D3D12_RESOURCE_STATE_DEPTH_WRITE);
	const D3D12_CPU_DESCRIPTOR_HANDLE rtv = cube->GetRTV(side), dsv = depthTexture.GetDSV();
	cmd->OMSetRenderTargets(1, &rtv, FALSE, &dsv);
	cmd->ClearDepthStencilView(dsv, D3D12_CLEAR_FLAG_DEPTH, 1.0f, 0, 0, nullptr);
	Prepare(cube->GetSize(), cube->GetSize());
}

void RenderCommands::End()
{
	// SetTexture only gets a cube to read, and cannot change its state.
	if (cube)
		Transition(cube->GetResource(), cube->State(), D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
	cube = nullptr;
}

void RenderCommands::Copy(ZNRenderTexture& from, ZNRenderTexture& to)
{
	RenderTexture& source = static_cast<RenderTexture&>(from);
	RenderTexture& target = static_cast<RenderTexture&>(to);
	Transition(source, D3D12_RESOURCE_STATE_COPY_SOURCE);
	Transition(target, D3D12_RESOURCE_STATE_COPY_DEST);
	cmd->CopyResource(target.GetResource(), source.GetResource());
}

void RenderCommands::Prepare(uint32 width, uint32 height)
{
	const D3D12_VIEWPORT viewport = { 0.0f, 0.0f, static_cast<float>(width), static_cast<float>(height), 0.0f, 1.0f };
	const D3D12_RECT     scissor  = { 0, 0, static_cast<LONG>(width), static_cast<LONG>(height) };
	cmd->RSSetViewports(1, &viewport);
	cmd->RSSetScissorRects(1, &scissor);

	// ImGui leaves its own heap behind.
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

void RenderCommands::SetTexture(uint32 slot, const ZNCubeTexture& texture)
{
	ZNGraphicsContext::GetInstance().GetAs<TableDescriptorHeap>()->SetSRV(static_cast<const CubeTexture&>(texture).GetSRVCpuHandle(), ToRegister(slot));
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
	Transition(texture.GetResource(), texture.State(), state);
}

void RenderCommands::Transition(ID3D12Resource* resource, D3D12_RESOURCE_STATES& from, D3D12_RESOURCE_STATES to)
{
	if (from == to)
		return;
	const auto barrier = CD3DX12_RESOURCE_BARRIER::Transition(resource, from, to);
	cmd->ResourceBarrier(1, &barrier);
	from = to;
}
