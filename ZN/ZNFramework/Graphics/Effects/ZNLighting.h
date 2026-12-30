#pragma once
#include <memory>

namespace ZNFramework
{
	class ZNImageLight;
	class ZNLampShadows;
	class ZNPipeline;
	class ZNRenderCommands;
	class ZNRenderTexture;
	class ZNSpotShadows;

	// What is known of the surface in each pixel (gbuffer_common.hlsli).
	struct SurfaceTextures
	{
		ZNRenderTexture& baseColor;
		ZNRenderTexture& normal;
		ZNRenderTexture& depth;
		ZNRenderTexture& worldPosition;
		ZNRenderTexture& arm;        // openness, roughness, metal
		ZNRenderTexture& emissive;
	};

	// Lights what is in view: sun, spots, lamps, the light from around, mirror balls. The lights and the
	// camera are those of ZNGraphicsContext.
	class ZNLighting
	{
	public:
		ZNLighting();
		~ZNLighting();

		// Without `lit` the colors of the surfaces are shown as they are.
		void Draw(ZNRenderCommands& commands, const SurfaceTextures& surface, ZNRenderTexture& occlusion,
		          const ZNImageLight& around, const ZNLampShadows& lampShadows, const ZNSpotShadows& spotShadows,
		          ZNRenderTexture& target, bool lit = true);

	private:
		std::unique_ptr<ZNPipeline> pipeline;
	};
}
