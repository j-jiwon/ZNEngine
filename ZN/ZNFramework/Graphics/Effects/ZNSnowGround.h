#pragma once
#include "ZNFramework/Math/ZNMatrix4.h"
#include "ZNSpotShadows.h"
#include <memory>

namespace ZNFramework
{
	class ZNCamera;
	class ZNPipeline;
	class ZNRenderCommands;
	class ZNRenderTexture;
	class ZNSnowfall;
	struct Snowfall;
	struct SurfaceTextures;

	// Snow that lies: how deep it is at each place of a map seen from above, and a surface drawn that much higher
	// than what is below. Slides down where it is too steep, so edges get round and walls stay free. A map holds one
	// height for each place, so only what is on top gets this; narrow things and what is below a roof get a thin
	// white layer where the snow reaches them.
	// Shoes press it down: how far is a finer map of its own, which new snow fills again.
	class ZNSnowGround
	{
	public:
		ZNSnowGround();
		~ZNSnowGround();

		// Lets it get as deep as Snowfall::pile says, a little at a time. After ZNSnowfall::Update.
		void Update(ZNRenderCommands& commands, const Snowfall& snow, const ZNSnowfall& falling, const ZNSpotShadows::Casters& casters);
		// Over what is in the G-buffer. Prints are finest around `nearest`, or else where
		// the camera looks.
		void Draw(ZNRenderCommands& commands, const Snowfall& snow, const ZNSnowfall& falling, const ZNCamera& camera,
		          const SurfaceTextures& surfaces, ZNRenderTexture& sceneDepth, const ZNVector3* nearest = nullptr);

	private:
		void Press(ZNRenderCommands& commands, const Snowfall& snow, bool startsAgain);
		void LookDown(ZNRenderCommands& commands, const Snowfall& snow, const ZNSpotShadows::Casters& casters);

		std::unique_ptr<ZNPipeline>      open, settle, press, dust, surface;
		std::unique_ptr<ZNRenderTexture> above;            // depth, straight down
		std::unique_ptr<ZNRenderTexture> ground, spare;    // height of what it lies on, without what is narrow
		std::unique_ptr<ZNRenderTexture> deep[2];          // m. The first is the current one
		std::unique_ptr<ZNRenderTexture> pressed[2];       // m, how far. The first is the current one
		ZNMatrix4 view;
		uint64    in = 0;
		bool      filled = false;
		float     settled = 0.0f;                          // of the pile
		uint32    steps = 0;
		float     pressedAt = 0.0f;                        // the pile when `pressed` was last brought up to date
		float     tracesUntil = -1.0f;                     // the pile that has filled the last print
	};
}
