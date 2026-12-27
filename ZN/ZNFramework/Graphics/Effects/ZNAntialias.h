#pragma once
#include "ZNFramework.h"
#include <memory>

namespace ZNFramework
{
	class ZNPipeline;
	class ZNRenderCommands;
	class ZNRenderTexture;

	// Smooths the edges of the finished picture. Before the UI, whose text is smooth already.
	class ZNAntialias
	{
	public:
		ZNAntialias();
		~ZNAntialias();

		void Draw(ZNRenderCommands& commands, ZNRenderTexture& picture, ZNRenderTexture& target);

	private:
		std::unique_ptr<ZNPipeline> smooth;
	};
}
