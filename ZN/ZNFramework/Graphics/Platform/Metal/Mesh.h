#pragma once
#include "ZNFramework/Graphics/ZNMesh.h"
#include "MetalUtils.h"

namespace ZNFramework
{
	// Drawn with RenderCommands::Draw. The Render functions belong to the D3D12 renderer and only throw here.
	class Mesh : public ZNMesh
	{
	public:
		void Init(const std::vector<Vertex>& vertexBuffer, const std::vector<uint32>& indexBuffer) override;
		void UpdateVertices(const std::vector<Vertex>& vertexBuffer) override;

		void Render() override;
		void RenderShadow(const ZNMatrix4& lightViewProj, ZNShader* shadowShader) override;
		void SetTransform(const Transform&) override {}
		void SetWorldMatrix(const ZNMatrix4&) override {}
		void SetTexture(ZNTexture*) override {}
		void SetMaterial(ZNMaterial*) override {}   // the object has it too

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
