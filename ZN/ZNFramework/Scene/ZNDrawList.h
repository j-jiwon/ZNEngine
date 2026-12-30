#pragma once
#include "ZNFramework/Core/ZNTypes.h"
#include "ZNFramework/Math/ZNMatrix4.h"
#include "ZNFramework/Math/ZNVector3.h"
#include <functional>
#include <vector>

namespace ZNFramework
{
	class ZNGameObject;
	class ZNMaterial;
	class ZNMesh;
	class ZNPointLight;

	// The solid objects of a scene, ready to be drawn from any side: where they are, and sorted so that what
	// looks the same is drawn together. Kept from frame to frame, since most objects never change.
	class ZNDrawList
	{
	public:
		enum class Kind { Seen, OnlyInMirrors, BlocksSun, BlocksLamps };

		// Every frame, before the rest.
		void Collect(const std::vector<ZNGameObject*>& objects);

		struct Batch
		{
			ZNMesh*           mesh;
			const ZNMaterial* material;   // no matter for what only casts a shadow
			bool              selected;
			const std::vector<ZNMatrix4>& worlds;
		};
		// What can be in this view. `eye`: the nearest first, so that less is drawn over; null for shadows.
		// `smallest`: the radius, in metres or for an eye in metres at 1 m, below which nothing would be seen.
		void ForEach(Kind kind, const ZNMatrix4& viewProjection, const ZNVector3* eye, float smallest, const std::function<void(const Batch&)>& draw);

		// Another number whenever the shadows in this view, or of this lamp, may be other ones.
		uint64 GetVersion(Kind kind, const ZNMatrix4& viewProjection) const;
		uint64 GetVersion(const ZNPointLight& lamp) const;

	private:
		struct Item
		{
			const ZNGameObject* object = nullptr;
			ZNMesh*             mesh = nullptr;
			const ZNMaterial*   material = nullptr;
			uint64              version = 0;     // of the shape and the place
			ZNMatrix4           world;
			ZNVector3           middle;
			float               radius = 0.0f;
			bool                selected = false;
			bool                kinds[4] = {};
		};

		struct Run { uint32 first, last; float nearest; };

		std::vector<Item>      items;
		std::vector<uint32>    order;        // items, by look
		std::vector<Run>       runs;         // these three only for the time of a call
		std::vector<uint32>    shown;
		std::vector<ZNMatrix4> worlds;
	};
}
