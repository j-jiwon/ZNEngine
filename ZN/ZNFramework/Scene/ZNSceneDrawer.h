#pragma once
#include "ZNDrawList.h"
#include "ZNFramework/Core/ZNTypes.h"
#include "ZNFramework/Math/ZNMatrix4.h"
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
	class ZNMirror;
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
		void DrawCasters(ZNRenderCommands& commands, const ZNMatrix4& viewProjection, ZNDrawList::Kind kind);
		// What belongs to one point of view: the eye, or the camera behind a mirror.
		struct Seen
		{
			Seen(uint32 width, uint32 height);
			~Seen();
			void Resize(uint32 width, uint32 height);
			SurfaceTextures GetSurfaces() const;

			std::vector<std::unique_ptr<ZNRenderTexture>> surfaces;   // see SurfaceTextures
			std::unique_ptr<ZNRenderTexture> depth, sceneCopy;
			std::unique_ptr<ZNOcclusion>     occlusion;
			bool inMirror = false;
		};
		void DrawSeen(ZNRenderCommands& commands, const ZNScene& scene, ZNCamera& camera, Seen& seen, ZNRenderTexture& target);
		void DrawMirror(ZNRenderCommands& commands, const ZNScene& scene);
		void DrawSurfaces(ZNRenderCommands& commands, const ZNScene& scene, ZNCamera& camera, Seen& seen, bool worn);
		// The surroundings of a scene that wants them, only the first time.
		void DrawSurroundings(ZNRenderCommands& commands, const ZNScene& scene);
		void DrawOtherCameras(ZNRenderCommands& commands, const ZNScene& scene);
		// The solid objects as another camera sees them, between Begin and End.
		void DrawSimply(ZNRenderCommands& commands, const ZNScene& scene, ZNCamera& camera, const std::function<bool(ZNGameObject&)>& isLeftOut);
		void DrawForward(ZNRenderCommands& commands, const ZNScene& scene, ZNCamera& camera, Seen& seen, ZNRenderTexture& target);

		std::unique_ptr<ZNDrawList>      solids;
		std::unique_ptr<Seen>            byEye, inMirror;         // the second one is made when there is a mirror
		std::unique_ptr<ZNRenderTexture> shadowMap, mirrorPicture;
		ZNMatrix4                        sunView;                 // what the shadow map shows: drawn again only for another one
		uint64                           sunVersion = 0;
		bool                             sunDrawn = false;
		bool                             mirrorShows = false;     // it is in this picture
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
		std::unique_ptr<ZNLighting>    lighting;
		std::unique_ptr<ZNSky>         sky;
		std::unique_ptr<ZNMirror>      mirror;
		std::unique_ptr<ZNSnowfall>    snow;
		std::unique_ptr<ZNSnowGround>  snowGround;
	};
}
