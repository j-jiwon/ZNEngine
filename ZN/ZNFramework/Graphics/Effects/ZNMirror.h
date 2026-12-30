#pragma once
#include "ZNFramework/Graphics/Mirror.h"
#include <memory>

namespace ZNFramework
{
	class ZNCamera;
	class ZNPipeline;
	class ZNRenderCommands;
	class ZNRenderTexture;

	// The glass of a mirror, with a picture that was drawn before: the same scene for the camera behind the glass
	// (ZNCamera::SetReflection). That one lies pixel on pixel under what the eye sees there.
	class ZNMirror
	{
	public:
		// Of the picture, 0..1 from the left and the top.
		struct Area { float left = 0.0f, top = 0.0f, right = 0.0f, bottom = 0.0f; };

		ZNMirror();
		~ZNMirror();

		// Where the glass is seen. False: not at all, or from behind.
		static bool FindArea(const Mirror& mirror, const ZNCamera& camera, Area& area);
		void Draw(ZNRenderCommands& commands, const Mirror& mirror, const ZNCamera& camera, ZNRenderTexture& picture,
		          ZNRenderTexture& depth, ZNRenderTexture& target);

	private:
		std::unique_ptr<ZNPipeline> glass;
	};
}
