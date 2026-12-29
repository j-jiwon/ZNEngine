#pragma once
#include <algorithm>
#include <vector>
#include "ZNFramework/Core/ZNTypes.h"
#include "ZNFramework/Math/ZNVector3.h"
#include "Vertex.h"

namespace ZNFramework
{
	// A shape. What it looks like is up to the material of the object. Drawn with ZNRenderCommands::Draw.
	class ZNMesh
	{
	public:
		ZNMesh() = default;
		virtual ~ZNMesh() = default;  // polymorphic base — deleted through ZNMesh* (releases GPU buffers)

		virtual void Init(const std::vector<Vertex>& vertexBuffer, const std::vector<uint32>& indexBuffer) = 0;
		// Replaces the vertices, as many as before. For meshes that change shape every frame.
		virtual void UpdateVertices(const std::vector<Vertex>& vertexBuffer) = 0;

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
