#pragma once
#include "ZNFramework/Core/ZNTypes.h"
#include <vector>

namespace ZNFramework
{
	class ZNCubeTexture;
	class ZNMesh;
	class ZNPipeline;
	class ZNRenderTexture;
	class ZNTexture;

	// What the graphics card is told to do, in this order. Effects written with this run on every platform.
	//
	//     commands.Begin(target);
	//     commands.SetPipeline(pipeline);
	//     commands.SetTexture(0, picture);
	//     commands.Draw(3);
	//     commands.End();
	class ZNRenderCommands
	{
	public:
		virtual ~ZNRenderCommands() = default;

		// What follows, until the next name, is measured under it (see ZNCommandQueue::GetGpuPassTimings).
		// Not between Begin and End.
		virtual void StartPart(const char* name) {}

		// Until End, everything is drawn into this texture, over what it already holds. `clear`: starts with
		// its clear color, and nothing in front.
		virtual void Begin(ZNRenderTexture& target, bool clear = false) = 0;
		// Into several textures of the same size at once, with the depth of another one. The depth can also
		// be alone: a texture of TextureFormat::Depth.
		virtual void Begin(const std::vector<ZNRenderTexture*>& targets, ZNRenderTexture* depth, bool clear = false) = 0;
		// Into one side of a cube from Platform::CreateCubeTexture, which starts empty. In an array of cubes
		// the sides are counted on: 6 is the first of the second cube.
		virtual void Begin(ZNCubeTexture& target, uint32 side, uint32 mip = 0) = 0;
		// Only this part of every texture is drawn into, 0..1 from the left and the top, until it is set again.
		// Clearing still empties all of it. Without values: everything.
		virtual void SetArea(float left = 0.0f, float top = 0.0f, float right = 1.0f, float bottom = 1.0f) = 0;
		// Over what is there already, with the depth of another texture as large as the side. That starts empty.
		virtual void Begin(ZNCubeTexture& target, uint32 side, ZNRenderTexture& depth) = 0;
		virtual void End() = 0;

		// Between Begin and End of nothing. Both of the same size and format.
		virtual void Copy(ZNRenderTexture& from, ZNRenderTexture& to) = 0;

		virtual void SetPipeline(const ZNPipeline& pipeline) = 0;
		// All of these are for the next Draw only. The slot is the number of the register: t0, b0.
		virtual void SetTexture(uint32 slot, ZNRenderTexture& texture) = 0;
		virtual void SetTexture(uint32 slot, const ZNTexture& texture) = 0;
		virtual void SetTexture(uint32 slot, const ZNCubeTexture& texture) = 0;
		virtual void SetConstants(uint32 slot, const void* data, uint32 bytes) = 0;   // at most 256 bytes

		// A StructuredBuffer, also t0, t1.. but with a number that no constants have: Metal counts them together.
		// Structs of float4 only, which every compiler lays out in the same way.
		virtual void SetBuffer(uint32 slot, const void* data, uint32 stride, uint32 count) = 0;

		virtual void Draw(uint32 vertices) = 0;
		virtual void Draw(const ZNMesh& mesh, uint32 instances = 1) = 0;
	};
}
