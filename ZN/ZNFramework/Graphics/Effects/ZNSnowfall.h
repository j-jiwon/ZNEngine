#pragma once
#include "ZNFramework/Math/ZNMatrix4.h"
#include "ZNSpotShadows.h"
#include <memory>

namespace ZNFramework
{
	class ZNCamera;
	class ZNImageLight;
	class ZNPipeline;
	class ZNRenderCommands;
	class ZNRenderTexture;
	struct Snowfall;

	// Falling snow: small squares in the world that face the eye, as bright as the light that reaches each of
	// them, and a thin haze in the cones of spotlights. All of it is worked out in the shaders, in one draw call.
	class ZNSnowfall
	{
	public:
		ZNSnowfall();
		~ZNSnowfall();

		// Looks along the way it falls, for what keeps it off: below that there is none. Only when it changes.
		void Update(ZNRenderCommands& commands, const Snowfall& snow, const ZNSpotShadows::Casters& casters);
		// From Update: depth along the way it falls, and into that picture.
		ZNRenderTexture& GetCover() const { return *cover; }
		const ZNMatrix4& GetFall() const { return fall; }
		// Over what is in the target, behind what is nearer in `depth`.
		void Draw(ZNRenderCommands& commands, const Snowfall& snow, const ZNCamera& camera, ZNRenderTexture& worldPosition,
		          const ZNSpotShadows& spots, const ZNImageLight& around, ZNRenderTexture& depth, ZNRenderTexture& target,
		          const ZNVector3* onGlass = nullptr, const ZNVector3* normal = nullptr);   // in a mirror: none behind it

	private:
		std::unique_ptr<ZNPipeline>      flakes, haze, blur;
		std::unique_ptr<ZNRenderTexture> cover;   // depth of what it falls onto first
		std::unique_ptr<ZNRenderTexture> thin;    // the haze, half as large as the picture
		ZNMatrix4 fall;
		uint64    in = 0;
		bool      filled = false;
	};
}
