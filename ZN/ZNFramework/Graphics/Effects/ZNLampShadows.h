#pragma once
#include "ZNFramework/Core/ZNTypes.h"
#include "ZNFramework/Math/ZNVector3.h"
#include <functional>
#include <memory>
#include <vector>

namespace ZNFramework
{
	class ZNCubeTexture;
	class ZNMatrix4;
	class ZNPointLight;
	class ZNRenderCommands;

	// What each lamp (a point light with SetCastShadow) can see: depth in six directions, one cube per
	// lamp. A side is drawn again only when the lamp moves or something that is seen in it does, so lamps that
	// just hang there cost nothing after the first frame.
	class ZNLampShadows
	{
	public:
		static constexpr uint32 kLamps = 16;    // as many as the lighting takes
		static constexpr uint32 kSize = 512;    // of a side, in texels
		static constexpr float  kNear = 0.05f;  // must match deferred_lighting.hlsli

		ZNLampShadows();
		~ZNLampShadows();

		// Once, before anything is read.
		void Prepare(ZNRenderCommands& commands);
		// What casts shadows. The numbers change when it may look different: around a lamp, and in a view.
		struct Casters
		{
			std::function<uint64(const ZNPointLight&)> around;
			std::function<uint64(const ZNMatrix4&)>    in;
			std::function<void(const ZNMatrix4&)>      draw;   // with this view-projection matrix
		};
		void Update(ZNRenderCommands& commands, const std::vector<ZNPointLight*>& lights, const Casters& casters);

		enum : int { None = -1, NotYet = -2 };   // casts no shadow / is waiting for its first one
		int SlotOf(const ZNPointLight* light) const;

		const ZNCubeTexture& GetTexture() const { return *texture; }   // after Prepare

	private:
		struct Slot
		{
			ZNVector3 position;
			float     radius = 0.0f;
			uint64    around = 0;
			uint64    in[6] = {};
			bool      filled = false;
			const ZNPointLight* light = nullptr;   // that uses it now
		};

		// Draws the sides that are outdated, `most` of them. Returns how many.
		int Fill(ZNRenderCommands& commands, uint32 slot, const Casters& casters, int most);

		Slot slots[kLamps];
		std::unique_ptr<ZNCubeTexture> tiny;      // stands in until there is a lamp
		std::unique_ptr<ZNCubeTexture> texture;   // 100 MB, so not before that
		uint32 first = 0;                         // the slot whose turn it is to be brought up to date
		bool hasRoom = false;                     // texture is the large one
	};
}
