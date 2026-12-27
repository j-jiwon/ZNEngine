#pragma once
#include "ZNFramework/Core/ZNTypes.h"

namespace ZNFramework
{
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

		// Until End, everything is drawn into this texture, over what it already holds. `clear`: starts with
		// its clear color, and nothing in front.
		virtual void Begin(ZNRenderTexture& target, bool clear = false) = 0;
		virtual void End() = 0;

		virtual void SetPipeline(const ZNPipeline& pipeline) = 0;
		// All of these are for the next Draw only. The slot is the number of the register: t0, b0.
		virtual void SetTexture(uint32 slot, ZNRenderTexture& texture) = 0;
		virtual void SetTexture(uint32 slot, const ZNTexture& texture) = 0;
		virtual void SetConstants(uint32 slot, const void* data, uint32 bytes) = 0;   // at most 256 bytes

		// A StructuredBuffer, also t0, t1.. but with a number that no constants have: Metal counts them together.
		// Structs of float4 only, which every compiler lays out in the same way.
		virtual void SetBuffer(uint32 slot, const void* data, uint32 stride, uint32 count) = 0;

		virtual void Draw(uint32 vertices) = 0;
		virtual void Draw(const ZNMesh& mesh, uint32 instances = 1) = 0;
	};
}
