#include "ZNDrawList.h"
#include "ZNGameObject.h"
#include "ZNFramework/Graphics/ZNLight.h"
#include "ZNFramework/Graphics/ZNGraphicsContext.h"
#include "ZNFramework/Graphics/ZNMaterial.h"
#include "ZNFramework/Graphics/ZNMesh.h"
#include <algorithm>
#include <cfloat>
#include <cmath>
#include <tuple>

using namespace ZNFramework;

namespace
{
	// The six sides of a view, facing in: a point is outside when it is behind one of them.
	struct ViewSides
	{
		struct Side { float x, y, z, away; } sides[6];

		explicit ViewSides(const ZNMatrix4& viewProjection)
		{
			const auto column = [&](int c, float sign, int with) {
				const auto at = [&](int row) { return sign * viewProjection.m[row][c] + (with < 0 ? 0.0f : viewProjection.m[row][with]); };
				const float length = ZNVector3(at(0), at(1), at(2)).Length();
				return Side{ at(0) / length, at(1) / length, at(2) / length, at(3) / length };
			};
			sides[0] = column(0, 1.0f, 3);
			sides[1] = column(0, -1.0f, 3);
			sides[2] = column(1, 1.0f, 3);
			sides[3] = column(1, -1.0f, 3);
			sides[4] = column(2, 1.0f, -1);
			sides[5] = column(2, -1.0f, 3);
		}

		bool Touch(const ZNVector3& middle, float radius) const
		{
			for (int i = 0; i < 6; ++i)
				if (middle.x * sides[i].x + middle.y * sides[i].y + middle.z * sides[i].z + sides[i].away < -radius - 0.01f)
					return false;
			return true;
		}
	};

	float Apart(const ZNVector3& a, const ZNVector3& b)
	{
		const float x = a.x - b.x, y = a.y - b.y, z = a.z - b.z;
		return std::sqrt(x * x + y * y + z * z);
	}

	// So that sums of these are not equal by accident.
	uint64 Mix(uint64 v)
	{
		v = (v ^ (v >> 30)) * 0xbf58476d1ce4e5b9ull;
		v = (v ^ (v >> 27)) * 0x94d049bb133111ebull;
		return v ^ (v >> 31);
	}
}

void ZNDrawList::Collect(const std::vector<ZNGameObject*>& objects)
{
	const ZNGraphicsContext& context = ZNGraphicsContext::GetInstance();
	const ZNGameObject* const selected = context.IsWireframe() ? context.GetSelectedObject() : nullptr;

	bool sameLooks = true;
	size_t count = 0;
	if (items.size() < objects.size())
		items.resize(objects.size());
	Item* const all = items.data();
	for (ZNGameObject* const object : objects)
	{
		ZNMesh* const mesh = object->GetMesh();
		if (!object->IsVisible() || !mesh || mesh->GetIndexCount() == 0)
			continue;
		Item& item = all[count++];
		const uint64 place = object->GetPlaceVersion();
		const uint64 version = Mix(mesh->GetVersion() * 0x9e3779b97f4a7c15ull ^ place);
		const ZNMaterial* const material = object->GetMaterial();
		const bool isSelected = object == selected;
		sameLooks = sameLooks && item.mesh == mesh && item.material == material && item.selected == isSelected;
		if (item.object != object || item.version != version)
		{
			item.world = object->GetWorldMatrix();
			const ZNMatrix4& w = item.world;
			const ZNVector3 at = mesh->GetMiddle();
			item.middle = ZNVector3(at.x * w._11 + at.y * w._21 + at.z * w._31 + w._41, at.x * w._12 + at.y * w._22 + at.z * w._32 + w._42,
			                        at.x * w._13 + at.y * w._23 + at.z * w._33 + w._43);
			float stretch = 0.0f;
			for (int row = 0; row < 3; ++row)
				stretch = (std::max)(stretch, ZNVector3(w.m[row][0], w.m[row][1], w.m[row][2]).Length());
			item.radius = mesh->GetRadius() * stretch;
		}
		item.object = object;
		item.mesh = mesh;
		item.material = material;
		item.version = version;
		item.selected = isSelected;
		item.kinds[static_cast<int>(Kind::Seen)] = material && !object->IsOnlyInMirrors();
		item.kinds[static_cast<int>(Kind::OnlyInMirrors)] = material && object->IsOnlyInMirrors();
		item.kinds[static_cast<int>(Kind::BlocksSun)] = object->GetCastShadow() && material;
		item.kinds[static_cast<int>(Kind::BlocksLamps)] = object->GetCastShadow() && object->GetBlocksLamps();
	}
	if (sameLooks && order.size() == count)
		return;
	items.resize(count);
	order.resize(count);
	for (uint32 i = 0; i < count; ++i)
		order[i] = i;
	std::sort(order.begin(), order.end(), [all = items.data()](uint32 a, uint32 b) {
		return std::make_tuple(all[a].mesh->GetVersion(), all[a].material, all[a].selected, a) < std::make_tuple(all[b].mesh->GetVersion(), all[b].material, all[b].selected, b); });
}

void ZNDrawList::ForEach(Kind kind, const ZNMatrix4& viewProjection, const ZNVector3* eye, float smallest, const std::function<void(const Batch&)>& draw)
{
	const ViewSides sides(viewProjection);
	const Item* const all = items.data();
	const uint32* const sorted = order.data();
	const uint32 count = static_cast<uint32>(order.size());
	runs.clear();
	shown.clear();
	for (uint32 i = 0; i < count;)
	{
		const Item& first = all[sorted[i]];
		Run run = { static_cast<uint32>(shown.size()), 0, FLT_MAX };
		for (; i < count; ++i)
		{
			const Item& item = all[sorted[i]];
			// Shadows do not care for the material.
			if (item.mesh != first.mesh || (eye && (item.material != first.material || item.selected != first.selected)))
				break;
			if (!item.kinds[static_cast<int>(kind)] || !sides.Touch(item.middle, item.radius))
				continue;
			const float away = eye ? (std::max)(Apart(item.middle, *eye) - item.radius, 0.0f) : 1.0f;
			if (item.radius < smallest * away)
				continue;
			run.nearest = (std::min)(run.nearest, away);
			shown.push_back(sorted[i]);
		}
		run.last = static_cast<uint32>(shown.size());
		if (run.last > run.first)
			runs.push_back(run);
	}
	if (eye)
		std::sort(runs.begin(), runs.end(), [](const Run& a, const Run& b) { return a.nearest < b.nearest; });
	for (const Run& run : runs)
	{
		worlds.clear();
		for (uint32 i = run.first; i < run.last; ++i)
			worlds.push_back(all[shown[i]].world);
		const Item& first = all[shown[run.first]];
		draw({ first.mesh, first.material, first.selected, worlds });
	}
}

uint64 ZNDrawList::GetVersion(Kind kind, const ZNMatrix4& viewProjection) const
{
	uint64 version = 0;
	const ViewSides sides(viewProjection);
	const Item* const all = items.data();
	for (size_t i = 0; i < items.size(); ++i)
		if (all[i].kinds[static_cast<int>(kind)] && sides.Touch(all[i].middle, all[i].radius))
			version += all[i].version;   // the order does not matter
	return version;
}

uint64 ZNDrawList::GetVersion(const ZNPointLight& lamp) const
{
	uint64 version = 0;
	const ZNVector3 at = lamp.GetPosition();
	const float reach = lamp.GetRadius();
	const Item* const all = items.data();
	for (size_t i = 0; i < items.size(); ++i)
		if (all[i].kinds[static_cast<int>(Kind::BlocksLamps)] && Apart(all[i].middle, at) < all[i].radius + reach)
			version += all[i].version;
	return version;
}
