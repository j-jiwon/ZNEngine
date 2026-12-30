#pragma once
#include "ZNFramework/Core/ZNTypes.h"
#include <functional>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <tuple>
#include <vector>

namespace ZNFramework
{
	class ZNCamera;
	class ZNCubeTexture;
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
	class ZNSnowfall;
	class ZNSnowGround;
	class ZNSpotShadows;
	class ZNShader;
	class ZNTexture;
	struct SurfaceTextures;

	// Draws a scene with nothing but the common layer, and so on every platform: shadows, other cameras,
	// surfaces, lighting, sky, water and what is see-through.
	// The camera and the lights are taken from ZNGraphicsContext: ZNScene::SyncGraphicsContext before.
	class ZNSceneDrawer
	{
	public:
		ZNSceneDrawer(uint32 width, uint32 height);
		~ZNSceneDrawer();

		void Resize(uint32 width, uint32 height);
		// The target is RGBA16F and as large as this. What was in it is gone.
		void Draw(ZNRenderCommands& commands, const ZNScene& scene, ZNRenderTexture& target);
		// What is seen at each pixel, for the effects after this.
		SurfaceTextures GetSurfaces() const;
		ZNRenderTexture& GetShadowMap() const { return *shadowMap; }   // of the sun

	private:
		void DrawShadows(ZNRenderCommands& commands, const ZNScene& scene);
		void DrawCasters(ZNRenderCommands& commands, const ZNScene& scene, const ZNMatrix4& viewProjection, bool ofLamp);
		void DrawSurfaces(ZNRenderCommands& commands, const ZNScene& scene);
		// The surroundings of a scene that wants them, only the first time.
		void DrawSurroundings(ZNRenderCommands& commands, const ZNScene& scene);
		void DrawOtherCameras(ZNRenderCommands& commands, const ZNScene& scene);
		// The solid objects as another camera sees them, between Begin and End.
		void DrawSeen(ZNRenderCommands& commands, const ZNScene& scene, ZNCamera& camera, const std::function<bool(ZNGameObject&)>& isLeftOut);
		void DrawForward(ZNRenderCommands& commands, const ZNScene& scene, ZNRenderTexture& target);

		std::vector<std::unique_ptr<ZNRenderTexture>> surfaces;   // see SurfaceTextures
		std::unique_ptr<ZNRenderTexture> depth, shadowMap, sceneCopy;
		const ZNPipeline& PipelineOf(const ZNShader& shader);
		using Look = std::tuple<std::wstring, int, int, bool, bool>;   // shader, blend, depth, back faces hidden, wireframe

		std::unique_ptr<ZNPipeline>      casters, solid, solidFront, wires, seen;
		std::map<Look, std::unique_ptr<ZNPipeline>> forward;      // made when a material needs it
		std::set<const ZNCubeTexture*>   drawnSurroundings;
		std::unique_ptr<ZNRenderTexture> surroundingsDepth;
		std::unique_ptr<ZNTexture>       black, white;            // for materials without a texture

		std::unique_ptr<ZNLampShadows> lampShadows;
		std::unique_ptr<ZNSpotShadows> spotShadows;
		std::unique_ptr<ZNImageLight>  imageLight;
		std::unique_ptr<ZNOcclusion>   occlusion;
		std::unique_ptr<ZNLighting>    lighting;
		std::unique_ptr<ZNSky>         sky;
		std::unique_ptr<ZNSnowfall>    snow;
		std::unique_ptr<ZNSnowGround>  snowGround;
	};
}
