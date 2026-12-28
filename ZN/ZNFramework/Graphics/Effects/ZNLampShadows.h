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
	// lamp. A cube is drawn again only when the lamp moves or what casts shadows changes, so lamps that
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
		// `casters` changes whenever a shadow could. `draw` draws what casts shadows with a view-projection matrix.
		void Update(ZNRenderCommands& commands, const std::vector<ZNPointLight*>& lights, uint64 casters,
		            const std::function<void(const ZNMatrix4&)>& draw);

		enum : int { None = -1, NotYet = -2 };   // casts no shadow / is waiting for its first one
		int SlotOf(const ZNPointLight* light) const;

		const ZNCubeTexture& GetTexture() const { return *texture; }   // after Prepare

	private:
		struct Slot
		{
			ZNVector3 position;
			float     radius = 0.0f;
			uint64    casters = 0;
			bool      filled = false;
			const ZNPointLight* light = nullptr;   // that uses it now
		};

		void Fill(ZNRenderCommands& commands, uint32 slot, const std::function<void(const ZNMatrix4&)>& draw);

		Slot slots[kLamps];
		std::unique_ptr<ZNCubeTexture> tiny;      // stands in until there is a lamp
		std::unique_ptr<ZNCubeTexture> texture;   // 100 MB, so not before that
		bool hasRoom = false;                     // texture is the large one
	};
}
