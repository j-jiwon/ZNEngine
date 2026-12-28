#pragma once
#include "ZNFramework/Graphics/Platform/GraphicsAPI.h"
#include "ZNFramework/Graphics/ZNCubeTexture.h"
#include "ZNFramework/Graphics/ZNRenderCommands.h"
#include "ZNFramework/Math/ZNVector3.h"
#include <memory>

namespace ZNFramework
{
	// Where each side of a cube texture looks, in the order they are stored in.
	struct CubeSide { ZNVector3 direction, up, right; };

	inline const CubeSide& GetCubeSide(uint32 side)
	{
		static const CubeSide kSides[6] = {
			{ ZNVector3( 1.0f,  0.0f,  0.0f), ZNVector3(0.0f, 1.0f,  0.0f), ZNVector3( 0.0f, 0.0f, -1.0f) },
			{ ZNVector3(-1.0f,  0.0f,  0.0f), ZNVector3(0.0f, 1.0f,  0.0f), ZNVector3( 0.0f, 0.0f,  1.0f) },
			{ ZNVector3( 0.0f,  1.0f,  0.0f), ZNVector3(0.0f, 0.0f, -1.0f), ZNVector3( 1.0f, 0.0f,  0.0f) },
			{ ZNVector3( 0.0f, -1.0f,  0.0f), ZNVector3(0.0f, 0.0f,  1.0f), ZNVector3( 1.0f, 0.0f,  0.0f) },
			{ ZNVector3( 0.0f,  0.0f,  1.0f), ZNVector3(0.0f, 1.0f,  0.0f), ZNVector3( 1.0f, 0.0f,  0.0f) },
			{ ZNVector3( 0.0f,  0.0f, -1.0f), ZNVector3(0.0f, 1.0f,  0.0f), ZNVector3(-1.0f, 0.0f,  0.0f) },
		};
		return kSides[side];
	}

	// The same for shaders: cbFace in ibl_*.hlsli, cbSkybox in skybox_background.hlsli.
	struct CubeSideConstants
	{
		float forward[3], roughness;
		float right[3],   padding1;
		float up[3],      padding2;

		explicit CubeSideConstants(uint32 side, float inRoughness = 0.0f)
			: forward{ GetCubeSide(side).direction.x, GetCubeSide(side).direction.y, GetCubeSide(side).direction.z }, roughness(inRoughness)
			, right{ GetCubeSide(side).right.x, GetCubeSide(side).right.y, GetCubeSide(side).right.z }, padding1(0.0f)
			, up{ GetCubeSide(side).up.x, GetCubeSide(side).up.y, GetCubeSide(side).up.z }, padding2(0.0f)
		{}
	};

	// Stands in where a scene has no surroundings: a shader has to read something.
	inline std::unique_ptr<ZNCubeTexture> MakeBlackCube(ZNRenderCommands& commands)
	{
		std::unique_ptr<ZNCubeTexture> cube(Platform::CreateCubeTexture(1));
		for (uint32 side = 0; side < 6; ++side)
		{
			commands.Begin(*cube, side);
			commands.End();
		}
		return cube;
	}
}
