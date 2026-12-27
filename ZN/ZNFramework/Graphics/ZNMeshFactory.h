#pragma once
#include "ZNFramework/Math/ZNQuaternion.h"
#include "ZNFramework/Math/ZNVector3.h"
#include <vector>

namespace ZNFramework
{
	class ZNMesh;

	class ZNMeshFactory
	{
	public:
		// Creates a cube mesh with the given size (half-extent)
		// size = 1.0 creates a 2x2x2 cube centered at origin
		static ZNMesh* CreateCube(float size = 1.0f);

		// Creates a UV sphere mesh
		// radius: sphere radius
		// stacks: number of horizontal divisions (latitude)
		// slices: number of vertical divisions (longitude)
		static ZNMesh* CreateSphere(float radius = 1.0f, int stacks = 16, int slices = 16);

		// Creates a capsule lying along x
		// halfLength: from the centre to the middle of either round end
		static ZNMesh* CreateCapsule(float radius, float halfLength, int stacks = 16, int slices = 24);

		// Creates a mesh from triangles, three corners each, counterclockwise seen from outside
		static ZNMesh* CreateFlatShaded(const std::vector<ZNVector3>& corners);

		// Adds the corners of such triangles to `out`, turned and moved into place
		static void AddCorners(const std::vector<ZNVector3>& corners, const ZNVector3& position, const ZNQuaternion& rotation, std::vector<ZNVector3>& out);

		// Creates a closed cylinder standing along y, centred on the origin
		static ZNMesh* CreateCylinder(float radius, float halfHeight, int slices = 32);

		// Creates a cone mesh
		// radius: base radius
		// height: cone height
		// slices: number of divisions around the base
		static ZNMesh* CreateCone(float radius = 1.0f, float height = 2.0f, int slices = 16);

		// Creates a plane mesh (XZ plane)
		// size: half-extent of the plane
		static ZNMesh* CreatePlane(float size = 1.0f);

		// Creates a cone with apex at origin, extending in -Y direction
		// Useful for spotlight visualization
		// angleDegrees: half-angle of the cone (e.g., spotlight outer angle)
		// length: how far the cone extends
		static ZNMesh* CreateConeFromApex(float angleDegrees, float length, int slices = 16);

	private:
		ZNMeshFactory() = delete;
	};
}
