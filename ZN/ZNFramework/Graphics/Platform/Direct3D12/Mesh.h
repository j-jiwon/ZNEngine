#pragma once
#include "ZNFramework/Graphics/ZNMesh.h"
#include "D3D12Utils.h"

namespace ZNFramework
{
	class Mesh : public ZNMesh
	{
	public:
		void Init(const std::vector<Vertex>& vertices, const std::vector<uint32>& indices) override;
		void UpdateVertices(const std::vector<Vertex>& vertices) override;
		void Draw(ID3D12GraphicsCommandList* cmd, uint32 instances) const;   // for RenderCommands

		uint32 GetIndexCount() const override { return indexCount; }
		uint32 GetVertexCount() const override { return vertexCount; }

	private:
		void CreateVertexBuffer(const std::vector<Vertex>& buffer);
		void CreateIndexBuffer(const std::vector<uint32>& buffer);

	private:
		ComPtr<ID3D12Resource>		vertexBuffer;
		D3D12_VERTEX_BUFFER_VIEW	vertexBufferView = {};
		uint32 vertexCount = 0;

		ComPtr<ID3D12Resource>		indexBuffer;
		D3D12_INDEX_BUFFER_VIEW		indexBufferView = {};
		uint32 indexCount = 0;
	};
}
