#pragma once
#include "ZNFramework/Core/ZNTypes.h"
#include <memory>
#include <vector>

namespace ZNFramework
{
	class ZNGameObject;
	class ZNImageLight;
	class ZNLampShadows;
	class ZNLighting;
	class ZNMatrix4;
	class ZNOcclusion;
	class ZNPipeline;
	class ZNRenderCommands;
	class ZNRenderTexture;
	class ZNScene;
	class ZNSky;
	class ZNTexture;

	// Draws a scene with nothing but the common layer, and so on every platform: shadows, surfaces,
	// lighting, sky, water and what is see-through. The Mac draws with it. The D3D12 renderer does the
	// same in its render graph, with the same effects and shaders, and can also show models and other cameras.
	// The camera and the lights are taken from ZNGraphicsContext: ZNScene::SyncGraphicsContext before.
	class ZNSceneDrawer
	{
	public:
		ZNSceneDrawer(uint32 width, uint32 height);
		~ZNSceneDrawer();

		void Resize(uint32 width, uint32 height);
		// The target is RGBA16F and as large as this. What was in it is gone.
		void Draw(ZNRenderCommands& commands, const ZNScene& scene, ZNRenderTexture& target);
		// What is seen at each pixel, for the effects after this: where in the world, facing where, its own color.
		ZNRenderTexture& GetPositions() const;
		ZNRenderTexture& GetNormals() const;
		ZNRenderTexture& GetBaseColors() const;

	private:
		void DrawShadows(ZNRenderCommands& commands, const ZNScene& scene);
		void DrawCasters(ZNRenderCommands& commands, const ZNScene& scene, const ZNMatrix4& viewProjection, bool ofLamp);
		void DrawSurfaces(ZNRenderCommands& commands, const ZNScene& scene);
		void DrawForward(ZNRenderCommands& commands, const ZNScene& scene, ZNRenderTexture& target);

		std::vector<std::unique_ptr<ZNRenderTexture>> surfaces;   // see SurfaceTextures
		std::unique_ptr<ZNRenderTexture> depth, shadowMap, sceneCopy;
		std::unique_ptr<ZNPipeline>      casters, solid, solidFront, water, seeThrough;
		std::unique_ptr<ZNTexture>       black, white;            // for materials without a texture

		std::unique_ptr<ZNLampShadows> lampShadows;
		std::unique_ptr<ZNImageLight>  imageLight;
		std::unique_ptr<ZNOcclusion>   occlusion;
		std::unique_ptr<ZNLighting>    lighting;
		std::unique_ptr<ZNSky>         sky;
	};
}
