#pragma once
#include "ZNFramework.h"
#include <memory>

namespace ZNFramework
{
	class ZNPipeline;
	class ZNRenderCommands;
	class ZNRenderTexture;

	// Turns the lit HDR scene into the picture of the display: the water when the camera is in it, the
	// bloom, ACES filmic tone mapping and gamma correction.
	class ZNToneMapping
	{
	public:
		ZNToneMapping();
		~ZNToneMapping();

		void Draw(ZNRenderCommands& commands, ZNRenderTexture& sceneColor, ZNRenderTexture& bloom,
		          ZNRenderTexture& worldPosition, ZNRenderTexture& target);

		void  SetBloomIntensity(float value) { bloomIntensity = value; }
		float GetBloomIntensity() const { return bloomIntensity; }

	private:
		std::unique_ptr<ZNPipeline> pipeline;

		// How much of the bloom is added. Set per scene by ZNScene::ApplyBloom.
		float bloomIntensity = 0.35f;
	};
}
