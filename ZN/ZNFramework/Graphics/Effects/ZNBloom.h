#pragma once
#include "ZNFramework/Core/ZNTypes.h"
#include <memory>

namespace ZNFramework
{
	class ZNPipeline;
	class ZNRenderCommands;
	class ZNRenderTexture;

	// The glow around bright things. Takes what is brighter than the threshold, makes it smaller step by
	// step, and adds the steps up again on the way back, which spreads it.
	class ZNBloom
	{
	public:
		ZNBloom(uint32 width, uint32 height);
		~ZNBloom();

		void Resize(uint32 width, uint32 height);
		void Draw(ZNRenderCommands& commands, ZNRenderTexture& sceneColor);
		ZNRenderTexture& GetResult() const { return *levels[0]; }

		void  SetThreshold(float value) { threshold = value; }
		float GetThreshold() const { return threshold; }

	private:
		static constexpr uint32 kLevels = 5;
		std::unique_ptr<ZNRenderTexture> levels[kLevels];   // each half the size of the one before
		std::unique_ptr<ZNPipeline> pickBright, shrink, grow;

		// In HDR units. Set per scene by ZNScene::ApplyBloom.
		float threshold = 1.6f;
	};
}
