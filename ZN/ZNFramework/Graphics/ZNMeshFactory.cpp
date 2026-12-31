#include "ZNMeshFactory.h"
#include "ZNMesh.h"
#include "ZNFramework/Graphics/Platform/GraphicsAPI.h"
#include <cmath>
#include <cstring>

namespace
{
	struct Corner
	{
		float x, y, z;
		int   nx, ny, nz;   // of the plane it is in
	};
	static_assert(sizeof(Corner) == 24);

	// Numbers corners in the order they come, equal ones alike. Made for hundreds of thousands of them.
	class CornerTable
	{
	public:
		explicit CornerTable(size_t most)
		{
			size_t size = 16;
			while (size < most * 2)
				size *= 2;
			slots.assign(size, uint32(-1));
			corners.resize(most);
		}

		uint32 Find(const Corner& corner, bool& isNew)
		{
			uint32 words[6];
			std::memcpy(words, &corner, sizeof(corner));
			uint64 hash = 14695981039346656037ull;
			for (const uint32 word : words)
				hash = (hash ^ word) * 1099511628211ull;
			hash ^= hash >> 32;
			uint32* const slot = slots.data();
			const size_t mask = slots.size() - 1;
			for (size_t i = hash & mask;; i = (i + 1) & mask)
			{
				if (slot[i] == uint32(-1))
				{
					corners.data()[count] = corner;
					isNew = true;
					return slot[i] = count++;
				}
				if (std::memcmp(&corners.data()[slot[i]], &corner, sizeof(corner)) == 0)
				{
					isNew = false;
					return slot[i];
				}
			}
		}

	private:
		std::vector<uint32> slots;
		std::vector<Corner>              corners;
		uint32              count = 0;
	};
}

namespace ZNFramework
{
	ZNMesh* ZNMeshFactory::CreateCube(float size)
	{
		std::vector<Vertex> vertices;
		std::vector<uint32> indices;
		ZNVector4 color(1, 1, 1, 1);

		auto addFace = [&](ZNVector3 p0, ZNVector3 p1, ZNVector3 p2, ZNVector3 p3, ZNVector3 normal)
		{
			uint32 base = static_cast<uint32>(vertices.size());
			vertices.push_back(Vertex(p0 * size, color, ZNVector2(0, 0), normal));
			vertices.push_back(Vertex(p1 * size, color, ZNVector2(1, 0), normal));
			vertices.push_back(Vertex(p2 * size, color, ZNVector2(1, 1), normal));
			vertices.push_back(Vertex(p3 * size, color, ZNVector2(0, 1), normal));
			indices.insert(indices.end(), { base, base + 1, base + 2, base, base + 2, base + 3 });
		};

		// +Y (top)
		addFace({ -1, 1, -1 }, { 1, 1, -1 }, { 1, 1, 1 }, { -1, 1, 1 }, { 0, 1, 0 });
		// -Y (bottom)
		addFace({ -1, -1, 1 }, { 1, -1, 1 }, { 1, -1, -1 }, { -1, -1, -1 }, { 0, -1, 0 });
		// +Z (front)
		addFace({ -1, -1, 1 }, { 1, -1, 1 }, { 1, 1, 1 }, { -1, 1, 1 }, { 0, 0, 1 });
		// -Z (back)
		addFace({ 1, -1, -1 }, { -1, -1, -1 }, { -1, 1, -1 }, { 1, 1, -1 }, { 0, 0, -1 });
		// +X (right)
		addFace({ 1, -1, 1 }, { 1, -1, -1 }, { 1, 1, -1 }, { 1, 1, 1 }, { 1, 0, 0 });
		// -X (left)
		addFace({ -1, -1, -1 }, { -1, -1, 1 }, { -1, 1, 1 }, { -1, 1, -1 }, { -1, 0, 0 });

		ZNMesh* mesh = Platform::CreateMesh();
		mesh->Init(vertices, indices);
		return mesh;
	}

	ZNMesh* ZNMeshFactory::CreateSphere(float radius, int stacks, int slices)
	{
		std::vector<Vertex> vertices;
		std::vector<uint32> indices;

		const float PI = 3.14159265f;

		for (int i = 0; i <= stacks; ++i)
		{
			float phi = PI * i / stacks; // 0 ~ PI
			for (int j = 0; j <= slices; ++j)
			{
				float theta = 2.0f * PI * j / slices; // 0 ~ 2PI
				float x = radius * sinf(phi) * cosf(theta);
				float y = radius * cosf(phi);
				float z = radius * sinf(phi) * sinf(theta);

				ZNVector3 pos(x, y, z);
				ZNVector3 normal = pos * (1.0f / radius); // Normalized position
				ZNVector2 uv(static_cast<float>(j) / slices, static_cast<float>(i) / stacks);
				vertices.push_back(Vertex(pos, ZNVector4(1, 1, 1, 1), uv, normal));
			}
		}

		for (int i = 0; i < stacks; ++i)
		{
			for (int j = 0; j < slices; ++j)
			{
				uint32 a = i * (slices + 1) + j;
				uint32 b = a + 1;
				uint32 c = a + (slices + 1);
				uint32 d = c + 1;
				indices.insert(indices.end(), { a, c, b, b, c, d });
			}
		}

		ZNMesh* mesh = Platform::CreateMesh();
		mesh->Init(vertices, indices);
		return mesh;
	}

	ZNMesh* ZNMeshFactory::CreateCapsule(float radius, float halfLength, int stacks, int slices)
	{
		// A sphere with its poles on x, cut at the equator and pulled apart. The equator ring is there
		// twice, once per end, and the strip between the two copies becomes the side.
		std::vector<Vertex> vertices;
		std::vector<uint32> indices;
		const float PI = 3.14159265f;
		const int half = stacks / 2;
		const int rings = 2 * half + 2;

		for (int i = 0; i < rings; ++i)
		{
			const bool right = i <= half;
			const float phi = PI * (right ? i : i - 1) / (2 * half);
			for (int j = 0; j <= slices; ++j)
			{
				const float theta = 2.0f * PI * j / slices;
				const ZNVector3 normal(cosf(phi), sinf(phi) * sinf(theta), sinf(phi) * cosf(theta));
				const ZNVector3 pos = normal * radius + ZNVector3(right ? halfLength : -halfLength, 0.0f, 0.0f);
				const ZNVector2 uv(static_cast<float>(j) / slices, static_cast<float>(i) / (rings - 1));
				vertices.push_back(Vertex(pos, ZNVector4(1, 1, 1, 1), uv, normal));
			}
		}

		for (int i = 0; i < rings - 1; ++i)
			for (int j = 0; j < slices; ++j)
			{
				const uint32 a = i * (slices + 1) + j;
				const uint32 b = a + 1;
				const uint32 c = a + (slices + 1);
				const uint32 d = c + 1;
				indices.insert(indices.end(), { a, c, b, b, c, d });
			}

		ZNMesh* mesh = Platform::CreateMesh();
		mesh->Init(vertices, indices);
		return mesh;
	}

	void ZNMeshFactory::AddCorners(const std::vector<ZNVector3>& corners, const ZNVector3& position, const ZNQuaternion& rotation, std::vector<ZNVector3>& out)
	{
		for (const ZNVector3& corner : corners)
			out.push_back(position + rotation.Rotate(corner));
	}

	ZNMesh* ZNMeshFactory::CreateFlatShaded(const std::vector<ZNVector3>& corners)
	{
		std::vector<Vertex> vertices;
		std::vector<uint32> indices;
		vertices.reserve(corners.size());
		indices.reserve(corners.size());
		CornerTable known(corners.size());
		for (size_t i = 0; i + 2 < corners.size(); i += 3)
		{
			const ZNVector3 normal = ZNVector3::Cross(corners[i + 1] - corners[i], corners[i + 2] - corners[i]).Normalize();
			uint32 own[3];
			for (size_t k = 0; k < 3; ++k)
			{
				// Triangles in the same plane share their corners: fewer to work out for the GPU.
				const ZNVector3& at = corners[i + k];
				const auto rounded = [](float v) { return static_cast<int>(std::lround(v * 2000.0f)); };
				bool isNew = false;
				own[k] = known.Find({ at.x, at.y, at.z, rounded(normal.x), rounded(normal.y), rounded(normal.z) }, isNew);
				if (isNew)
					vertices.push_back(Vertex(at, ZNVector4(1, 1, 1, 1), ZNVector2(at.x, at.z), normal));
			}
			indices.insert(indices.end(), { own[0], own[2], own[1] });   // on screen the front is counterclockwise
		}

		ZNMesh* mesh = Platform::CreateMesh();
		mesh->Init(vertices, indices);
		return mesh;
	}

	ZNMesh* ZNMeshFactory::CreateCylinder(float radius, float halfHeight, int slices)
	{
		std::vector<Vertex> vertices;
		std::vector<uint32> indices;
		const float PI = 3.14159265f;

		// Rings from the top centre down to the bottom centre. Edges are there twice, for sharp corners.
		struct Ring { float radius, y, normalY; };
		const Ring rings[] = {
			{ 0.0f, halfHeight, 1.0f },    { radius, halfHeight, 1.0f },
			{ radius, halfHeight, 0.0f },  { radius, -halfHeight, 0.0f },
			{ radius, -halfHeight, -1.0f }, { 0.0f, -halfHeight, -1.0f } };
		for (const Ring& ring : rings)
			for (int j = 0; j <= slices; ++j)
			{
				const float theta = 2.0f * PI * j / slices;
				const float side = ring.normalY == 0.0f ? 1.0f : 0.0f;
				const ZNVector3 pos(ring.radius * cosf(theta), ring.y, ring.radius * sinf(theta));
				const ZNVector3 normal(side * cosf(theta), ring.normalY, side * sinf(theta));
				// Around the side; the ends show the whole texture from above.
				const ZNVector2 uv = side > 0.0f ? ZNVector2(static_cast<float>(j) / slices, 0.5f - 0.5f * ring.y / halfHeight)
					: ZNVector2(0.5f + 0.5f * pos.x / radius, 0.5f - 0.5f * pos.z / radius);
				vertices.push_back(Vertex(pos, ZNVector4(1, 1, 1, 1), uv, normal));
			}

		for (uint32 i = 0; i < 5; i += 2)
			for (int j = 0; j < slices; ++j)
			{
				const uint32 a = i * (slices + 1) + j;
				const uint32 b = a + 1;
				const uint32 c = a + (slices + 1);
				const uint32 d = c + 1;
				indices.insert(indices.end(), { a, c, b, b, c, d });
			}

		ZNMesh* mesh = Platform::CreateMesh();
		mesh->Init(vertices, indices);
		return mesh;
	}

	ZNMesh* ZNMeshFactory::CreateCone(float radius, float height, int slices)
	{
		std::vector<Vertex> vertices;
		std::vector<uint32> indices;

		const float PI = 3.14159265f;
		ZNVector4 color(1, 1, 1, 1);

		// Apex vertex (top of cone)
		ZNVector3 apex(0.0f, height, 0.0f);

		// Calculate slope for normal
		float slope = radius / height;

		// Side vertices
		uint32 apexIndex = 0;
		vertices.push_back(Vertex(apex, color, ZNVector2(0.5f, 0.0f), ZNVector3(0, 1, 0)));

		// Base circle vertices for sides
		for (int i = 0; i <= slices; ++i)
		{
			float theta = 2.0f * PI * i / slices;
			float x = radius * cosf(theta);
			float z = radius * sinf(theta);

			ZNVector3 pos(x, 0.0f, z);
			// Normal points outward and upward along the cone surface
			ZNVector3 normal(cosf(theta), slope, sinf(theta));
			float len = sqrtf(normal.x * normal.x + normal.y * normal.y + normal.z * normal.z);
			normal = normal * (1.0f / len);

			ZNVector2 uv(static_cast<float>(i) / slices, 1.0f);
			vertices.push_back(Vertex(pos, color, uv, normal));
		}

		// Side triangles
		for (int i = 0; i < slices; ++i)
		{
			uint32 base1 = 1 + i;
			uint32 base2 = 1 + i + 1;
			indices.insert(indices.end(), { apexIndex, base2, base1 });
		}

		// Base cap
		uint32 centerIndex = static_cast<uint32>(vertices.size());
		vertices.push_back(Vertex(ZNVector3(0, 0, 0), color, ZNVector2(0.5f, 0.5f), ZNVector3(0, -1, 0)));

		uint32 baseStart = static_cast<uint32>(vertices.size());
		for (int i = 0; i <= slices; ++i)
		{
			float theta = 2.0f * PI * i / slices;
			float x = radius * cosf(theta);
			float z = radius * sinf(theta);

			ZNVector3 pos(x, 0.0f, z);
			ZNVector2 uv(0.5f + 0.5f * cosf(theta), 0.5f + 0.5f * sinf(theta));
			vertices.push_back(Vertex(pos, color, uv, ZNVector3(0, -1, 0)));
		}

		// Base triangles (winding order reversed for bottom face)
		for (int i = 0; i < slices; ++i)
		{
			uint32 curr = baseStart + i;
			uint32 next = baseStart + i + 1;
			indices.insert(indices.end(), { centerIndex, curr, next });
		}

		ZNMesh* mesh = Platform::CreateMesh();
		mesh->Init(vertices, indices);
		return mesh;
	}

	ZNMesh* ZNMeshFactory::CreatePlane(float size)
	{
		std::vector<Vertex> vertices;
		std::vector<uint32> indices;

		ZNVector4 color(1, 1, 1, 1);
		ZNVector3 normal(0, 1, 0);

		vertices.push_back(Vertex(ZNVector3(-size, 0, -size), color, ZNVector2(0, 0), normal));
		vertices.push_back(Vertex(ZNVector3(size, 0, -size), color, ZNVector2(1, 0), normal));
		vertices.push_back(Vertex(ZNVector3(size, 0, size), color, ZNVector2(1, 1), normal));
		vertices.push_back(Vertex(ZNVector3(-size, 0, size), color, ZNVector2(0, 1), normal));

		indices = { 0, 3, 2, 0, 2, 1 };

		ZNMesh* mesh = Platform::CreateMesh();
		mesh->Init(vertices, indices);
		return mesh;
	}

	ZNMesh* ZNMeshFactory::CreateConeFromApex(float angleDegrees, float length, int slices)
	{
		std::vector<Vertex> vertices;
		std::vector<uint32> indices;

		const float PI = 3.14159265f;
		float angleRad = angleDegrees * PI / 180.0f;
		float radius = length * tanf(angleRad);
		ZNVector4 color(1, 1, 1, 1);

		// Apex at origin
		uint32 apexIndex = 0;
		vertices.push_back(Vertex(ZNVector3(0, 0, 0), color, ZNVector2(0.5f, 0.0f), ZNVector3(0, 1, 0)));

		// Base circle at -Y (length units down)
		float baseY = -length;
		for (int i = 0; i <= slices; ++i)
		{
			float theta = 2.0f * PI * i / slices;
			float x = radius * cosf(theta);
			float z = radius * sinf(theta);

			ZNVector3 pos(x, baseY, z);
			// Normal pointing outward along cone surface
			ZNVector3 toApex = ZNVector3(0, 0, 0) - pos;
			ZNVector3 tangent(-sinf(theta), 0, cosf(theta));
			ZNVector3 normal = ZNVector3(
				toApex.y * tangent.z - toApex.z * tangent.y,
				toApex.z * tangent.x - toApex.x * tangent.z,
				toApex.x * tangent.y - toApex.y * tangent.x
			);
			float len = sqrtf(normal.x * normal.x + normal.y * normal.y + normal.z * normal.z);
			if (len > 0) normal = normal * (1.0f / len);

			vertices.push_back(Vertex(pos, color, ZNVector2(static_cast<float>(i) / slices, 1.0f), normal));
		}

		// Side triangles (apex to base)
		for (int i = 0; i < slices; ++i)
		{
			uint32 base1 = 1 + i;
			uint32 base2 = 1 + i + 1;
			indices.insert(indices.end(), { apexIndex, base1, base2 });
		}

		// Base cap (close the bottom)
		uint32 baseCenterIndex = static_cast<uint32>(vertices.size());
		vertices.push_back(Vertex(ZNVector3(0, baseY, 0), color, ZNVector2(0.5f, 0.5f), ZNVector3(0, -1, 0)));

		uint32 baseCapStart = static_cast<uint32>(vertices.size());
		for (int i = 0; i <= slices; ++i)
		{
			float theta = 2.0f * PI * i / slices;
			float x = radius * cosf(theta);
			float z = radius * sinf(theta);
			ZNVector3 pos(x, baseY, z);
			ZNVector2 uv(0.5f + 0.5f * cosf(theta), 0.5f + 0.5f * sinf(theta));
			vertices.push_back(Vertex(pos, color, uv, ZNVector3(0, -1, 0)));
		}

		for (int i = 0; i < slices; ++i)
		{
			uint32 curr = baseCapStart + i;
			uint32 next = baseCapStart + i + 1;
			indices.insert(indices.end(), { baseCenterIndex, curr, next });
		}

		ZNMesh* mesh = Platform::CreateMesh();
		mesh->Init(vertices, indices);
		return mesh;
	}
}
