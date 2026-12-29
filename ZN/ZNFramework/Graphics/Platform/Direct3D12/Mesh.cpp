#include "Mesh.h"
#include "ZNFramework.h"
#include "GraphicsDevice.h"

using namespace ZNFramework;

namespace ZNFramework::Platform::Direct3D
{
	ZNMesh* CreateMesh()
	{
		return new Mesh();
	}
}

void Mesh::Init(const std::vector<Vertex>& vertices, const std::vector<uint32>& indices)
{
	MarkChanged(vertices);
	CreateVertexBuffer(vertices);
	CreateIndexBuffer(indices);
}

// Written in place: the buffer is on the upload heap, and the CPU waits for the GPU at the end of
// every frame (CommandQueue::RenderEnd). With frames in flight this needs one buffer per frame.
void Mesh::UpdateVertices(const std::vector<Vertex>& vertices)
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

void Mesh::Draw(ID3D12GraphicsCommandList* cmd, uint32 instances) const
{
	cmd->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
	cmd->IASetVertexBuffers(0, 1, &vertexBufferView);
	cmd->IASetIndexBuffer(&indexBufferView);
	cmd->DrawIndexedInstanced(indexCount, instances, 0, 0, 0);
}

void Mesh::CreateVertexBuffer(const std::vector<Vertex>& buffer)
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

void Mesh::CreateIndexBuffer(const std::vector<uint32>& buffer)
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
