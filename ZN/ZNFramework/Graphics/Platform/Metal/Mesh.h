#pragma once
#include "ZNFramework/Graphics/ZNMesh.h"
#include "MetalUtils.h"

namespace ZNFramework
{
	class Mesh : public ZNMesh
	{
	public:
		void Init(const std::vector<Vertex>& vertexBuffer, const std::vector<uint32>& indexBuffer) override;
		void UpdateVertices(const std::vector<Vertex>& vertexBuffer) override;

		uint32 GetIndexCount() const override { return indexCount; }
		uint32 GetVertexCount() const override { return vertexCount; }

		void Draw(id<MTLRenderCommandEncoder> pass, uint32 instances) const;
		// Where the parts of a Vertex are.
		static MTLVertexDescriptor* Layout();

	private:
		id<MTLBuffer> vertices = nil, indices = nil;
		uint32 vertexCount = 0, indexCount = 0;
	};
}
