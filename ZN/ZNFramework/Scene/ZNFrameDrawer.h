#pragma once
#include "ZNFramework/Core/ZNTypes.h"
#include <memory>

namespace ZNFramework
{
	class ZNAntialias;
	class ZNBloom;
	class ZNDrawing;
	class ZNRenderCommands;
	class ZNRenderTexture;
	class ZNScene;
	class ZNSceneDrawer;
	class ZNToneMapping;

	// The whole picture of a frame but the panels, the same on every platform: the scene (ZNSceneDrawer), then
	// what is done to all of it.
	class ZNFrameDrawer
	{
	public:
		ZNFrameDrawer(uint32 width, uint32 height);
		~ZNFrameDrawer();

		void Resize(uint32 width, uint32 height);
		// Black without a scene. The screen is RGBA8 and as large as this.
		void Draw(ZNRenderCommands& commands, ZNScene* scene, ZNRenderTexture& screen);
		const ZNSceneDrawer& GetSceneDrawer() const { return *sceneDrawer; }

	private:
		std::unique_ptr<ZNRenderTexture> sceneColor, picture, drawnPicture;
		std::unique_ptr<ZNSceneDrawer>   sceneDrawer;
		std::unique_ptr<ZNBloom>         bloom;
		std::unique_ptr<ZNToneMapping>   toneMapping;
		std::unique_ptr<ZNDrawing>       drawing;   // only used with style doors
		std::unique_ptr<ZNAntialias>     antialias;
	};
}
