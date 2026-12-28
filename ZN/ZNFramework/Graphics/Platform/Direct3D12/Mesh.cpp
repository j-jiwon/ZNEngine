#include "Mesh.h"
#include "ZNFramework.h"
#include "GraphicsDevice.h"
#include "CommandQueue.h"
#include "ConstantBuffer.h"
#include "TableDescriptorHeap.h"
#include "Texture.h"
#include "Material.h"
#include "Shader.h"
#include "ZNFramework/Graphics/Lights/ForwardLight.h"

using namespace ZNFramework;

// Shadow pass constant buffer (matches shadow_depth.hlsli)
struct ShadowTransformCB
{
    ZNMatrix4 world;
    ZNMatrix4 lightViewProj;
};

namespace ZNFramework::Platform::Direct3D
{
	ZNMesh* CreateMesh()
	{
		return new Mesh();
	}
}

void Mesh::Init(const vector<Vertex>& vertrexBuffer, const vector<uint32>& indexBuffer)
{
	MarkChanged(vertrexBuffer);
	CreateVertexBuffer(vertrexBuffer);
	CreateIndexBuffer(indexBuffer);
}

// Written in place: the buffer is on the upload heap, and the CPU waits for the GPU at the end of
// every frame (CommandQueue::RenderEnd). With frames in flight this needs one buffer per frame.
void Mesh::UpdateVertices(const vector<Vertex>& vertices)
{
	if (vertices.size() != vertexCount || vertices.empty())
		return;
	void* data = nullptr;
	CD3DX12_RANGE readRange(0, 0);
	if (FAILED(vertexBuffer->Map(0, &readRange, &data)))
		return;
	::memcpy(data, vertices.data(), vertices.size() * sizeof(Vertex));
	vertexBuffer->Unmap(0, nullptr);
	MarkChanged(vertices);
}

// Shared by Render() (per-object forward draws) and RenderForwardInstanced() (batched ones):
// builds cbForwardLight at b2 from the current ZNGraphicsContext lights/camera and binds the shadow
// map (t3) + IBL irradiance cube (t4). Harmless during the GBuffer pass, whose shaders ignore b2.
void Mesh::BindForwardLightData()
{
	CommandQueue* queue = ZNGraphicsContext::GetInstance().GetAs<CommandQueue>();
	ConstantBuffer* constantBuffer = ZNGraphicsContext::GetInstance().GetAs<ConstantBuffer>();
	TableDescriptorHeap* tableDescHeap = ZNGraphicsContext::GetInstance().GetAs<TableDescriptorHeap>();

	// The light from around, so that its brightness matches that of the main picture. Nothing else uses t4.
	tableDescHeap->SetSRV(queue->GetIrradianceSRV(), SRV_REGISTER::t4);
	float shadowMapSize = 0.0f;
	if (const RenderTexture* shadowMap = queue->GetShadowMap())
	{
		shadowMapSize = static_cast<float>(shadowMap->GetWidth());
		tableDescHeap->SetSRV(shadowMap->GetSRVCpuHandle(), SRV_REGISTER::t3);
	}

	const ForwardLight light = ForwardLight::Current(shadowMapSize);
	tableDescHeap->SetCBV(constantBuffer->PushData(0, &light, sizeof(light)), CBV_REGISTER::b2);
}

void Mesh::Render()
{
	CommandQueue* queue = ZNGraphicsContext::GetInstance().GetAs<CommandQueue>();
	queue->CommandList()->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
	queue->CommandList()->IASetVertexBuffers(0, 1, &vertexBufferView); // Slot: (0~15)
	queue->CommandList()->IASetIndexBuffer(&indexBufferView);

	// Get camera from ZNGraphicsContext
	ZNCamera* camera = ZNGraphicsContext::GetInstance().GetCamera();

	// Build TransformMatrices (cbTransform : register(b0))
	TransformMatrices transformMatrices;
	transformMatrices.world = worldMatrix;
	transformMatrices.view = camera ? camera->ViewMatrix() : ZNMatrix4(); // Identity if no camera
	transformMatrices.projection = camera ? camera->ProjectionMatrix() : ZNMatrix4(); // Identity if no camera

	ConstantBuffer* constantBuffer = ZNGraphicsContext::GetInstance().GetAs<ConstantBuffer>();
	TableDescriptorHeap* tableDescHeap = ZNGraphicsContext::GetInstance().GetAs<TableDescriptorHeap>();

	// Set MVP matrices (b0)
	D3D12_CPU_DESCRIPTOR_HANDLE handle1 = constantBuffer->PushData(0, &transformMatrices, sizeof(TransformMatrices));
	tableDescHeap->SetCBV(handle1, CBV_REGISTER::b0);

	// Fill cbForwardLight (b2) BEFORE material->Bind() so that Material can overwrite b2
	// in the forward pass with its own per-pass data (e.g. point lights).
	BindForwardLightData();

	// Use Material if available, otherwise fallback to legacy texture path
	// Material::Bind() may overwrite b2 in the forward pass (see Material.cpp).
	if (material)
	{
		material->Bind();
	}
	else if (texture)
	{
		tableDescHeap->SetSRV(texture->GetCpuHandle(), SRV_REGISTER::t0);
	}

	tableDescHeap->CommitTable();

	queue->CommandList()->DrawIndexedInstanced(indexCount, 1, 0, 0, 0);
}

void Mesh::Draw(ID3D12GraphicsCommandList* cmd, uint32 instances) const
{
	cmd->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
	cmd->IASetVertexBuffers(0, 1, &vertexBufferView);
	cmd->IASetIndexBuffer(&indexBufferView);
	cmd->DrawIndexedInstanced(indexCount, instances, 0, 0, 0);
}

void Mesh::RenderInstanced(const vector<ZNMatrix4>& worldMatrices)
{
    if (worldMatrices.empty())
        return;

    CommandQueue* queue = ZNGraphicsContext::GetInstance().GetAs<CommandQueue>();
    queue->CommandList()->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    queue->CommandList()->IASetVertexBuffers(0, 1, &vertexBufferView);
    queue->CommandList()->IASetIndexBuffer(&indexBufferView);

    ZNCamera* camera = ZNGraphicsContext::GetInstance().GetCamera();

    // Matches cbViewProj in gbuffer_instanced.hlsli (no per-draw world — that comes from the
    // per-instance StructuredBuffer bound at t3 below).
    struct InstancedTransformCB
    {
        ZNMatrix4 view;
        ZNMatrix4 projection;
    } xf;
    xf.view       = camera ? camera->ViewMatrix() : ZNMatrix4();
    xf.projection = camera ? camera->ProjectionMatrix() : ZNMatrix4();

    ConstantBuffer* constantBuffer = ZNGraphicsContext::GetInstance().GetAs<ConstantBuffer>();
    TableDescriptorHeap* tableDescHeap = ZNGraphicsContext::GetInstance().GetAs<TableDescriptorHeap>();

    D3D12_CPU_DESCRIPTOR_HANDLE cbHandle = constantBuffer->PushData(0, &xf, sizeof(xf));
    tableDescHeap->SetCBV(cbHandle, CBV_REGISTER::b0);

    D3D12_CPU_DESCRIPTOR_HANDLE instHandle =
        queue->PushInstanceWorlds(worldMatrices.data(), static_cast<uint32>(worldMatrices.size()));
    tableDescHeap->SetSRV(instHandle, SRV_REGISTER::t3);

    // Same material bind as Render() (b1 + t0~t2); GBuffer-mode Material::Bind() skips the shader
    // bind since the instanced PSO is already bound by the caller (see ZNScene::Render()).
    if (material)
        material->Bind();

    tableDescHeap->CommitTable();

    queue->CommandList()->DrawIndexedInstanced(indexCount, static_cast<uint32>(worldMatrices.size()), 0, 0, 0);
}

void Mesh::RenderForwardInstanced(const vector<ZNMatrix4>& worldMatrices)
{
    if (worldMatrices.empty())
        return;

    CommandQueue* queue = ZNGraphicsContext::GetInstance().GetAs<CommandQueue>();
    queue->CommandList()->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    queue->CommandList()->IASetVertexBuffers(0, 1, &vertexBufferView);
    queue->CommandList()->IASetIndexBuffer(&indexBufferView);

    ZNCamera* camera = ZNGraphicsContext::GetInstance().GetCamera();

    // Matches cbViewProj in forward_pbr_instanced.hlsli (no per-draw world).
    struct InstancedTransformCB
    {
        ZNMatrix4 view;
        ZNMatrix4 projection;
    } xf;
    xf.view       = camera ? camera->ViewMatrix() : ZNMatrix4();
    xf.projection = camera ? camera->ProjectionMatrix() : ZNMatrix4();

    ConstantBuffer* constantBuffer = ZNGraphicsContext::GetInstance().GetAs<ConstantBuffer>();
    TableDescriptorHeap* tableDescHeap = ZNGraphicsContext::GetInstance().GetAs<TableDescriptorHeap>();

    D3D12_CPU_DESCRIPTOR_HANDLE cbHandle = constantBuffer->PushData(0, &xf, sizeof(xf));
    tableDescHeap->SetCBV(cbHandle, CBV_REGISTER::b0);

    // Same lights/shadow/IBL bindings the per-object forward path uses (b2, t3, t4).
    BindForwardLightData();

    // t5, not t3: the forward shader's shadow map owns t3 and IBL irradiance owns t4
    // (see forward_pbr_instanced.hlsli).
    D3D12_CPU_DESCRIPTOR_HANDLE instHandle =
        queue->PushInstanceWorlds(worldMatrices.data(), static_cast<uint32>(worldMatrices.size()));
    tableDescHeap->SetSRV(instHandle, SRV_REGISTER::t5);

    // Binds b1 + t0~t2 and, since this runs with isForwardPass set, the material's shader —
    // which the caller swapped to the instanced variant for the duration of this batch
    // (see ZNScene::AddOffscreenCamera).
    if (material)
        material->Bind();

    tableDescHeap->CommitTable();

    queue->CommandList()->DrawIndexedInstanced(indexCount, static_cast<uint32>(worldMatrices.size()), 0, 0, 0);
}

void Mesh::RenderShadowInstanced(const ZNMatrix4& lightViewProj, ZNShader* shadowShader,
                                 const vector<ZNMatrix4>& worldMatrices)
{
    if (worldMatrices.empty())
        return;

    CommandQueue* queue = ZNGraphicsContext::GetInstance().GetAs<CommandQueue>();
    queue->CommandList()->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    queue->CommandList()->IASetVertexBuffers(0, 1, &vertexBufferView);
    queue->CommandList()->IASetIndexBuffer(&indexBufferView);

    // Unlike the GBuffer path there's no PSO sharing to preserve here: the shadow pass binds
    // nothing but this shader, so each batch can bind it itself (same as RenderShadow()).
    if (shadowShader)
        shadowShader->Bind();

    // Matches cbShadowViewProj in shadow_depth_instanced.hlsli.
    ZNMatrix4 vp = lightViewProj;

    ConstantBuffer* constantBuffer = ZNGraphicsContext::GetInstance().GetAs<ConstantBuffer>();
    TableDescriptorHeap* tableDescHeap = ZNGraphicsContext::GetInstance().GetAs<TableDescriptorHeap>();

    D3D12_CPU_DESCRIPTOR_HANDLE cbHandle = constantBuffer->PushData(0, &vp, sizeof(vp));
    tableDescHeap->SetCBV(cbHandle, CBV_REGISTER::b0);

    D3D12_CPU_DESCRIPTOR_HANDLE instHandle =
        queue->PushInstanceWorlds(worldMatrices.data(), static_cast<uint32>(worldMatrices.size()));
    tableDescHeap->SetSRV(instHandle, SRV_REGISTER::t3);

    tableDescHeap->CommitTable();

    queue->CommandList()->DrawIndexedInstanced(indexCount, static_cast<uint32>(worldMatrices.size()), 0, 0, 0);
}

void Mesh::SetTexture(ZNTexture* inTexture)
{
	texture = dynamic_cast<Texture*>(inTexture);
}

void Mesh::SetMaterial(ZNMaterial* inMaterial)
{
	material = dynamic_cast<Material*>(inMaterial);
}

void Mesh::RenderShadow(const ZNMatrix4& lightViewProj, ZNShader* shadowShader)
{
	CommandQueue* queue = ZNGraphicsContext::GetInstance().GetAs<CommandQueue>();
	queue->CommandList()->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
	queue->CommandList()->IASetVertexBuffers(0, 1, &vertexBufferView);
	queue->CommandList()->IASetIndexBuffer(&indexBufferView);

	// Bind shadow shader
	if (shadowShader)
	{
		shadowShader->Bind();
	}

	// Build ShadowTransformCB (cbShadowTransform : register(b0))
	ShadowTransformCB shadowTransform;
	shadowTransform.world = worldMatrix;
	shadowTransform.lightViewProj = lightViewProj;

	ConstantBuffer* constantBuffer = ZNGraphicsContext::GetInstance().GetAs<ConstantBuffer>();
	TableDescriptorHeap* tableDescHeap = ZNGraphicsContext::GetInstance().GetAs<TableDescriptorHeap>();

	// Set shadow transform matrices (b0)
	D3D12_CPU_DESCRIPTOR_HANDLE handle = constantBuffer->PushData(0, &shadowTransform, sizeof(ShadowTransformCB));
	tableDescHeap->SetCBV(handle, CBV_REGISTER::b0);

	tableDescHeap->CommitTable();

	queue->CommandList()->DrawIndexedInstanced(indexCount, 1, 0, 0, 0);
}

void Mesh::CreateVertexBuffer(const vector<Vertex>& buffer)
{
	vertexCount = static_cast<uint32>(buffer.size());
	uint32 bufferSize = vertexCount * sizeof(Vertex);

	D3D12_HEAP_PROPERTIES heapProperty = CD3DX12_HEAP_PROPERTIES(D3D12_HEAP_TYPE_UPLOAD);
	D3D12_RESOURCE_DESC desc = CD3DX12_RESOURCE_DESC::Buffer(bufferSize);

	GraphicsDevice* device = ZNGraphicsContext::GetInstance().GetAs<GraphicsDevice>();
	device->Device()->CreateCommittedResource(
		&heapProperty,
		D3D12_HEAP_FLAG_NONE,
		&desc,
		D3D12_RESOURCE_STATE_GENERIC_READ,
		nullptr,
		IID_PPV_ARGS(&vertexBuffer));

	// Copy the triangle data to the vertex buffer.
	void* vertexDataBuffer = nullptr;
	CD3DX12_RANGE readRange(0, 0); // We do not intend to read from this resource on the CPU.
	vertexBuffer->Map(0, &readRange, &vertexDataBuffer);
	::memcpy(vertexDataBuffer, &buffer[0], bufferSize);
	vertexBuffer->Unmap(0, nullptr);

	// Initialize the vertex buffer view.
	vertexBufferView.BufferLocation = vertexBuffer->GetGPUVirtualAddress();
	vertexBufferView.StrideInBytes = sizeof(Vertex);
	vertexBufferView.SizeInBytes = bufferSize;
}

void Mesh::CreateIndexBuffer(const vector<uint32>& buffer)
{
	indexCount = static_cast<uint32>(buffer.size());
	uint32 bufferSize = indexCount * sizeof(uint32);

	D3D12_HEAP_PROPERTIES heapProperty = CD3DX12_HEAP_PROPERTIES(D3D12_HEAP_TYPE_UPLOAD);
	D3D12_RESOURCE_DESC desc = CD3DX12_RESOURCE_DESC::Buffer(bufferSize);

	GraphicsDevice* device = ZNGraphicsContext::GetInstance().GetAs<GraphicsDevice>();
	device->Device()->CreateCommittedResource(
		&heapProperty,
		D3D12_HEAP_FLAG_NONE,
		&desc,
		D3D12_RESOURCE_STATE_GENERIC_READ,
		nullptr,
		IID_PPV_ARGS(&indexBuffer));

	void* indexDataBuffer = nullptr;
	CD3DX12_RANGE readRange(0, 0);
	indexBuffer->Map(0, &readRange, &indexDataBuffer);
	::memcpy(indexDataBuffer, &buffer[0], bufferSize);
	indexBuffer->Unmap(0, nullptr);

	// Initialize the vertex buffer view.
	indexBufferView.BufferLocation = indexBuffer->GetGPUVirtualAddress();
	indexBufferView.Format = DXGI_FORMAT_R32_UINT; // uint32
	indexBufferView.SizeInBytes = bufferSize;
}
