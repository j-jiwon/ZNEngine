#pragma once
#include <algorithm>
#include <vector>
#include "ZNFramework/Core/ZNTypes.h"
#include "ZNFramework/Math/ZNMatrix4.h"
#include "Vertex.h"

namespace ZNFramework
{
	struct Vertex;
	struct Transform;
	class ZNTexture;
	class ZNMaterial;
	class ZNShader;
	class ZNMatrix4;
	class ZNMesh
	{
	public:
		ZNMesh() = default;
		virtual ~ZNMesh() = default;  // polymorphic base — deleted through ZNMesh* (releases GPU buffers)

		virtual void Init(const std::vector<Vertex>& vertexBuffer, const std::vector<uint32>& indexBuffer) = 0;
		// Replaces the vertices, as many as before. For meshes that change shape every frame.
		virtual void UpdateVertices(const std::vector<Vertex>& vertexBuffer) = 0;
		virtual void Render() = 0;
		// Draws worldMatrices.size() instances of this mesh in a single DrawIndexedInstanced call
		// (GBuffer pass only — see ZNScene::Render()). Default falls back to one Render() per
		// instance for any backend that doesn't override it.
		virtual void RenderInstanced(const std::vector<ZNMatrix4>& worldMatrices) { Render(); }
		// Same batching for the forward/offscreen-camera path (ZNScene::AddOffscreenCamera) and the
		// shadow pass (ZNScene::RenderShadow). Both fall back to the per-object call by default.
		virtual void RenderForwardInstanced(const std::vector<ZNMatrix4>& worldMatrices) { Render(); }
		virtual void RenderShadow(const ZNMatrix4& lightViewProj, ZNShader* shadowShader) = 0;
		virtual void RenderShadowInstanced(const ZNMatrix4& lightViewProj, ZNShader* shadowShader,
		                                   const std::vector<ZNMatrix4>& worldMatrices)
		{ RenderShadow(lightViewProj, shadowShader); }
		virtual void SetTransform(const Transform& t) = 0;
		virtual void SetWorldMatrix(const ZNMatrix4& world) = 0;  // R1: hierarchy-composed world
		virtual void SetTexture(ZNTexture* inTexture) = 0;
		virtual void SetMaterial(ZNMaterial* inMaterial) = 0;

		virtual uint32 GetIndexCount() const { return 0; }
		virtual uint32 GetVertexCount() const { return 0; }

		// Another number whenever the shape is another one. No two meshes ever have the same.
		uint64 GetVersion() const { return version; }

		// A sphere around all of it.
		const ZNVector3& GetMiddle() const { return middle; }
		float GetRadius() const { return radius; }

	protected:
		void MarkChanged(const std::vector<Vertex>& vertices)
		{
			static uint64 last = 0;
			version = ++last;
			ZNVector3 low = vertices.empty() ? ZNVector3() : vertices.front().pos, high = low;
			for (const Vertex& vertex : vertices)
			{
				low = ZNVector3((std::min)(low.x, vertex.pos.x), (std::min)(low.y, vertex.pos.y), (std::min)(low.z, vertex.pos.z));
				high = ZNVector3((std::max)(high.x, vertex.pos.x), (std::max)(high.y, vertex.pos.y), (std::max)(high.z, vertex.pos.z));
			}
			middle = (low + high) * 0.5f;
			radius = (high - low).Length() * 0.5f;
		}

	private:
		uint64    version = 0;
		ZNVector3 middle;
		float     radius = 0.0f;
	};
}
