#pragma once
#include "ZNFramework/Core/ZNTypes.h"
#include "ZNFramework/Math/ZNMatrix4.h"
#include "ZNFramework/Math/ZNVector3.h"
#include <functional>
#include <memory>
#include <vector>

namespace ZNFramework
{
	class ZNCubeTexture;
	class ZNRenderCommands;
	class ZNSpotLight;

	// What each spotlight with a SetShadowRange sees: depth in its cone. Drawn again only when the light moves or
	// something that is seen in it does. Each has one side of a cube to itself, as cubes are the only depth
	// textures that come in arrays (Platform::CreateCubeTexture); the direction of that side means nothing.
	class ZNSpotShadows
	{
	public:
		static constexpr uint32 kSpots = 12;
		static constexpr uint32 kSize = 1024;   // of a side, in texels. Must match spot_light.hlsli
		static constexpr float  kNear = 0.1f;   // the same

		// How a light looks at things.
		struct View
		{
			ZNVector3 position, forward, right, up;
			float     spread = 1.0f;   // tangent of half its angle, with a little room around the cone
			float     range = 0.0f;
			explicit View(const ZNSpotLight& light);
		};

		ZNSpotShadows();
		~ZNSpotShadows();

		// Once, before anything is read.
		void Prepare(ZNRenderCommands& commands);
		// As ZNLampShadows::Casters: the number changes when it may look different in this view.
		struct Casters
		{
			std::function<uint64(const ZNMatrix4&)> in;
			std::function<void(const ZNMatrix4&)>   draw;
		};
		void Update(ZNRenderCommands& commands, const std::vector<ZNSpotLight*>& lights, const Casters& casters);

		// The spotlights of ZNGraphicsContext as spot_light.hlsli reads them. Never empty, as a buffer cannot be:
		// `count` is how many there are.
		struct Row { float position[3], intensity, direction[3], inner, color[3], outer, attenuation[3], shadow, right[3], spread, up[3], range; };
		std::vector<Row> ListLights(int& count) const;

		// Which side belongs to it, -1: it has none.
		int SlotOf(const ZNSpotLight* light) const;
		const ZNCubeTexture& GetTexture() const { return *texture; }   // after Prepare

		static bool CastsShadow(const ZNSpotLight* light);

	private:
		struct Slot
		{
			const ZNSpotLight* light = nullptr;
			ZNMatrix4 view;
			uint64    in = 0;
			bool      filled = false;
		};

		Slot slots[kSpots];
		std::unique_ptr<ZNCubeTexture> tiny;      // stands in until there is a light with shadows
		std::unique_ptr<ZNCubeTexture> texture;
		bool hasRoom = false;                     // texture is the large one
	};
}
