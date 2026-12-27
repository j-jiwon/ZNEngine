#pragma once
#include <memory>
#include <vector>

namespace ZNFramework
{
	class ZNPipeline;
	class ZNRenderCommands;
	class ZNRenderTexture;
	class ZNScene;
	class ZNTexture;

	// Draws a scene in one go, with nothing but the common layer: the sun, some light from all around and
	// the lamps. No shadows, no reflections, no sky. For platforms without the whole renderer (Metal).
	class ZNSceneDrawer
	{
	public:
		ZNSceneDrawer();
		~ZNSceneDrawer();

		// The target is RGBA16F with depth. What was in it is gone.
		void Draw(ZNRenderCommands& commands, const ZNScene& scene, ZNRenderTexture& target);
		// Where in the world each pixel of what is solid is, for ZNToneMapping under water. The same kind of target.
		void DrawPositions(ZNRenderCommands& commands, const ZNScene& scene, ZNRenderTexture& target);

	private:
		void Draw(ZNRenderCommands& commands, const ZNScene& scene, bool positions);

		std::unique_ptr<ZNPipeline> solid, seeThrough;
		std::unique_ptr<ZNTexture>  white;   // for materials without a texture
	};
}
