#pragma once
#include "ZNFramework.h"

namespace ZNFramework
{
	class ZNPipeline;
	class ZNRenderTexture;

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

		// Until End, everything is drawn into this texture, over what it already holds.
		virtual void Begin(ZNRenderTexture& target) = 0;
		virtual void End() = 0;

		virtual void SetPipeline(const ZNPipeline& pipeline) = 0;
		// Both are for the next Draw only. The slot is the number of the register: t0, b0.
		virtual void SetTexture(uint32 slot, ZNRenderTexture& texture) = 0;
		virtual void SetConstants(uint32 slot, const void* data, uint32 bytes) = 0;   // at most 256 bytes

		virtual void Draw(uint32 vertices) = 0;
	};
}
