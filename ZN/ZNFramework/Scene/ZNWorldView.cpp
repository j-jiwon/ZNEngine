#include "ZNWorldView.h"
#include "BasinMesh.h"
#include "WaterMesh.h"
#include "ZNFramework.h"
#include "ZNFramework/Math/ZNMeshCut.h"
#include "ZNFramework/Simulation/Simulation.h"
#include <algorithm>
#include <cfloat>
#include <cmath>
#include <set>

using namespace ZNFramework;

namespace
{
	ZNMesh* CreateMeshFor(const ZNSim::Shape& shape)
	{
		switch (shape.type)
		{
		case ZNSim::Shape::Type::Box:      return ZNMeshFactory::CreateCube(1.0f);
		case ZNSim::Shape::Type::Cylinder: return ZNMeshFactory::CreateCylinder(1.0f, 1.0f);
		case ZNSim::Shape::Type::Capsule:  return ZNMeshFactory::CreateCapsule(shape.radius, shape.halfLength);
		case ZNSim::Shape::Type::Mesh:     return ZNMeshFactory::CreateFlatShaded(*shape.triangles);
		default:                           return ZNMeshFactory::CreateSphere(1.0f, 32, 32);
		}
	}

	constexpr size_t kMostCopied = 300;    // triangles. More copies cost the GPU more than the draws they save
	constexpr float kAreaSize = 12.0f;   // m. Meshes are merged by area, so that a lamp does not have to draw all of a large building

	constexpr float kAboveFloor = 0.02f;   // m, the color of a room

	constexpr int   kLedLevels = 12;
	constexpr int   kShadeLevels = 40;
	constexpr float kLedOff = 0.12f;       // seconds to go out
	constexpr float kLedHalfHeight = 0.012f;
	constexpr float kLedPitch = 0.2f;      // along a wall

	constexpr float kBeadPitch = 0.22f;    // m between beads. At 60 images a second they can go 6 m/s before they seem to go backwards
	constexpr float kBeadLeast = 0.005f, kBeadMost = 0.018f;   // how much wider than the water in the pipe, m
	constexpr int   kDrops = 240;          // of a shower
	constexpr float kDropStart = 2.0f;     // m/s down
	constexpr float kDropWidth = 0.05f, kDropSpread = 0.17f;   // how far from the middle they start and land, m

	// Always the same for the same number, between 0 and 1.
	float Scatter(int i, int which)
	{
		const float v = std::sin(i * 12.9898f + which * 78.233f) * 43758.5453f;
		return v - std::floor(v);
	}

	constexpr float kBeadsBelowBasin = 0.09f;   // m
	constexpr float kBeadFull = 0.3f;      // l/s, from where on they are the largest

	// 1 while on, then down to 0.
	float Brightness(const TouchGlow& glow, const ZNSim::Object& object)
	{
		if (!glow.shades.empty())
			return std::sqrt(std::clamp(object.power / glow.shades.back().at, 0.0f, 1.0f));
		if (glow.byPower)
			return std::clamp(object.power, 0.0f, 1.0f);
		return std::clamp(1.0f - (object.sinceTouch - glow.seconds) / kLedOff, 0.0f, 1.0f);
	}

	int LevelsOf(const TouchGlow& glow)
	{
		return glow.shades.empty() ? kLedLevels : kShadeLevels;
	}

	// For the unit-sized meshes above.
	ZNVector3 ScaleFor(const ZNSim::Shape& shape)
	{
		switch (shape.type)
		{
		case ZNSim::Shape::Type::Sphere:   return ZNVector3(1.0f, 1.0f, 1.0f) * shape.radius;
		case ZNSim::Shape::Type::Box:      return shape.halfExtents;
		case ZNSim::Shape::Type::Cylinder: return ZNVector3(shape.radius, shape.halfLength, shape.radius);
		default:                           return ZNVector3(1.0f, 1.0f, 1.0f);
		}
	}
}

ZNVector3 TouchGlow::ShadeAt(float part) const
{
	size_t next = 0;
	while (next < shades.size() && shades[next].at < part)
		++next;
	if (next == 0 || next == shades.size())
		return shades.empty() ? color : shades[next ? next - 1 : 0].color;
	const Shade& a = shades[next - 1];
	const Shade& b = shades[next];
	return a.color + (b.color - a.color) * ((part - a.at) / (b.at - a.at));
}

ZNWorldView::ZNWorldView(ZNScene& scene)
	: scene(scene)
{
}

ZNWorldView::~ZNWorldView()
{
	Clear();
}

void ZNWorldView::CopyLooks(const ZNWorldView& other)
{
	looks = other.looks;
	glows = other.glows;
	filter = other.filter;
	merging = other.merging;
	cut = other.cut;
	roomLook = other.roomLook;
	beadLooks = other.beadLooks;
	fixtureWater = other.fixtureWater;
	showerDrops = other.showerDrops;
}

void ZNWorldView::RemoveLights()
{
	for (const auto& light : lights)
		scene.RemovePointLight(light.get());
	lights.clear();
}

void ZNWorldView::SetLook(const std::string& look, ZNMaterial* material, bool seeThrough)
{
	looks[look] = { material, seeThrough };
}

void ZNWorldView::SetGlow(const std::string& look, const TouchGlow& glow, ZNMaterial* led)
{
	glows[look] = { glow, led };
}

ZNMesh* ZNWorldView::MeshFor(const ZNSim::Shape& shape, const std::string& look, ZNMaterial* material)
{
	std::vector<float> measurements = { static_cast<float>(shape.type) };
	if (shape.type == ZNSim::Shape::Type::Capsule)
		measurements.insert(measurements.end(), { shape.radius, shape.halfLength });
	std::unique_ptr<ZNMesh>& mesh = meshes[{ look, measurements, shape.triangles, material }];
	if (!mesh)
	{
		mesh.reset(CreateMeshFor(shape));
		mesh->SetMaterial(material);
	}
	return mesh.get();
}

// Null when the look is empty or unknown.
ZNGameObject* ZNWorldView::Show(const std::string& name, const std::string& look, const ZNSim::Shape& shape, const ZNSim::Pose& pose)
{
	const auto found = looks.find(look);
	if (found == looks.end())
	{
		if (!look.empty())
			ZNLOG_WARN(LogChannel::Scene, "ZNWorldView: '%s' has unknown look '%s', not drawn", name.c_str(), look.c_str());
		return nullptr;
	}

	ZNGameObject* shown = new ZNGameObject();
	shown->SetName(name);
	shown->SetMesh(MeshFor(shape, look, found->second.material));
	shown->SetMaterial(found->second.material);
	shown->GetTransform().scale = ScaleFor(shape);
	shown->GetTransform().position = pose.position + offset;
	shown->GetTransform().rotation = pose.rotation.ToEulerDegrees();
	return shown;
}

namespace
{
	// Meshes have their origin anywhere, a lamp of the house for example where it hangs from the ceiling.
	ZNVector3 MiddleOf(const ZNSim::Shape& shape)
	{
		if (!shape.triangles || shape.triangles->empty())
			return ZNVector3();
		ZNVector3 low = shape.triangles->front(), high = low;
		for (const ZNVector3& corner : *shape.triangles)
		{
			low = ZNVector3((std::min)(low.x, corner.x), (std::min)(low.y, corner.y), (std::min)(low.z, corner.z));
			high = ZNVector3((std::max)(high.x, corner.x), (std::max)(high.y, corner.y), (std::max)(high.z, corner.z));
		}
		return (low + high) * 0.5f;
	}
}

void ZNWorldView::AddLeds(size_t index, const ZNSim::Object& object)
{
	const auto found = glows.find(object.look);
	if (found == glows.end())
		return;
	glowing.push_back({ index, &found->second, object.look, MiddleOf(object.shape) });
	if (found->second.glow.spill > 0.0f && !found->second.led)
		scene.Resolve(handles[index])->SetBlocksLamps(false);
	const size_t own = glowing.size() - 1;
	if (!found->second.glow.shadow)
		scene.Resolve(handles[index])->SetCastShadow(false);
	if (!found->second.led)
	{
		leds.push_back({ own, object.shape, ZNVector3(), handles[index], -1 });
		return;
	}

	const auto add = [&](const ZNSim::Shape& shape, const ZNVector3& offset) {
		ZNGameObject* shown = new ZNGameObject();
		shown->SetName(object.name + " led");
		shown->SetCastShadow(false);
		shown->GetTransform().scale = ScaleFor(shape);
		scene.Resolve(ledRoot)->AddChild(shown);
		leds.push_back({ own, shape, offset, scene.AddGameObject(shown), -1 });
	};
	ZNSim::Shape led;
	if (object.shape.type == ZNSim::Shape::Type::Cylinder)
	{
		led.type = ZNSim::Shape::Type::Cylinder;
		led.radius = 0.74f * object.shape.radius;
		led.halfLength = kLedHalfHeight;
		add(led, ZNVector3(0, object.shape.halfLength + kLedHalfHeight, 0));
	}
	else if (object.shape.type == ZNSim::Shape::Type::Box)
	{
		// A row along the longer side.
		const ZNVector3 half = object.shape.halfExtents;
		const bool alongX = half.x >= half.z;
		const float length = 2.0f * (alongX ? half.x : half.z), width = 0.45f * (alongX ? half.z : half.x);
		const int count = (std::max)(1, static_cast<int>(length / kLedPitch));
		const float pitch = length / count;
		led.type = ZNSim::Shape::Type::Box;
		led.halfExtents = alongX ? ZNVector3(0.36f * pitch, kLedHalfHeight, width) : ZNVector3(width, kLedHalfHeight, 0.36f * pitch);
		for (int i = 0; i < count; ++i)
		{
			const float along = -0.5f * length + (i + 0.5f) * pitch;
			add(led, alongX ? ZNVector3(along, half.y + kLedHalfHeight, 0) : ZNVector3(0, half.y + kLedHalfHeight, along));
		}
	}
}

void ZNWorldView::ShowLevel(Led& led, int level)
{
	if (led.level == level)
		return;
	led.level = level;
	const Glowing& own = glowing[led.glowing];
	ZNMaterial* material = MaterialAt(*own.look, own.name, level);
	ZNGameObject* shown = scene.Resolve(led.handle);
	shown->SetMesh(MeshFor(led.shape, own.name + "/" + std::to_string(level), material));
	shown->SetMaterial(material);
}

ZNMaterial* ZNWorldView::MaterialAt(const GlowLook& look, const std::string& name, int level)
{
	std::unique_ptr<ZNMaterial>& material = ledMaterials[{ name, level }];
	if (!material)
	{
		const ZNMaterial* base = look.led ? look.led : looks[name].material;
		const TouchGlow& glow = look.glow;
		const float amount = static_cast<float>(level) / (LevelsOf(glow) - 1);
		const ZNVector3 color = glow.shades.empty() ? glow.color * (glow.idle + (1.0f - glow.idle) * amount)
		                                            : glow.ShadeAt(amount * amount * glow.shades.back().at);
		material.reset(Platform::CreateMaterial());
		material->Init();
		MaterialParams params = base->GetParams();
		params.emissiveColor = ZNVector4(color.x, color.y, color.z, 1.0f);
		material->SetParams(params);
		material->CopyTexturesFrom(base);
	}
	return material.get();
}

// Not what has to move, grow or light up in part.
bool ZNWorldView::CanMerge(const ZNSim::Object& object) const
{
	if (!merging || object.shape.type != ZNSim::Shape::Type::Mesh || object.moves || object.carried || !looks.count(object.look))
		return false;
	const auto glow = glows.find(object.look);
	return glow == glows.end() || (!glow->second.led && glow->second.glow.reach == 0.0f && glow->second.glow.swell == 0.0f);
}

// Whether a cut counts for it at all, and from where to where it goes.
bool ZNWorldView::IsCut(const ZNSim::Object& object, float& lowest, float& highest) const
{
	if (!cut || !cut->looks.count(object.look) || !CanMerge(object) || object.shape.triangles->empty())
		return false;
	// The height of a turned corner is its shadow on the vertical, seen from the object.
	const ZNVector3 up(object.pose.rotation.Rotate(ZNVector3(1, 0, 0)).y, object.pose.rotation.Rotate(ZNVector3(0, 1, 0)).y, object.pose.rotation.Rotate(ZNVector3(0, 0, 1)).y);
	lowest = FLT_MAX;
	highest = -FLT_MAX;
	for (const ZNVector3& corner : *object.shape.triangles)
	{
		const float y = object.pose.position.y + corner.x * up.x + corner.y * up.y + corner.z * up.z;
		lowest = (std::min)(lowest, y);
		highest = (std::max)(highest, y);
	}
	return true;
}

ZNWorldView::Merged& ZNWorldView::MergedFor(const std::string& look, std::pair<int, int> area)
{
	const auto found = std::find_if(mergedLooks.begin(), mergedLooks.end(), [&](const Merged& one) { return one.look == look && one.area == area; });
	if (found != mergedLooks.end())
		return *found;
	const auto glow = glows.find(look);
	mergedLooks.push_back(Merged{ look, glow == glows.end() ? nullptr : &glow->second, area });
	return mergedLooks.back();
}

// Its scene object stays when the piece is empty, because the Outliner may point to it.
void ZNWorldView::ShowPiece(Merged& merged, int level, const std::vector<ZNSim::Object>& objects)
{
	Merged::Piece& piece = merged.pieces[level];
	const Look& look = looks.at(merged.look);
	if (piece.handle.IsNull())
	{
		ZNGameObject* created = new ZNGameObject();
		created->SetName(merged.look);
		created->SetCastShadow(!merged.glow || merged.glow->glow.shadow);
		created->SetBlocksLamps(!merged.glow || merged.glow->glow.spill == 0.0f);
		created->GetTransform().position = offset;
		piece.handle = look.seeThrough ? scene.AddForwardGameObject(created) : scene.AddGameObject(created);
	}

	std::vector<ZNVector3> corners;
	for (size_t i = 0; i < merged.objects.size(); ++i)
		if (merged.levels[i] == level)
		{
			const ZNSim::Object& object = objects[merged.objects[i]];
			float lowest, highest;
			if (!IsCut(object, lowest, highest) || highest <= cut->height)
			{
				ZNMeshFactory::AddCorners(*object.shape.triangles, object.pose.position, object.pose.rotation, corners);
				continue;
			}
			std::vector<ZNVector3> whole;
			Outline edge;
			ZNMeshFactory::AddCorners(*object.shape.triangles, object.pose.position, object.pose.rotation, whole);
			const std::vector<ZNVector3> below = CutAbove(whole, cut->height, edge);
			corners.insert(corners.end(), below.begin(), below.end());
		}
	if (level == 0)
		corners.insert(corners.end(), merged.more.begin(), merged.more.end());
	ZNGameObject* shown = scene.Resolve(piece.handle);
	shown->SetVisible(!corners.empty());
	shown->SetMesh(nullptr);
	piece.mesh.reset(corners.empty() ? nullptr : ZNMeshFactory::CreateFlatShaded(corners));
	if (!piece.mesh)
		return;
	ZNMaterial* material = merged.glow ? MaterialAt(*merged.glow, merged.look, level) : look.material;
	piece.mesh->SetMaterial(material);
	shown->SetMesh(piece.mesh.get());
	shown->SetMaterial(material);
}

void ZNWorldView::SyncMerged(const std::vector<ZNSim::Object>& objects)
{
	for (Merged& merged : mergedLooks)
	{
		if (!merged.glow)
			continue;
		std::set<int> changed;
		for (size_t i = 0; i < merged.objects.size(); ++i)
		{
			const TouchGlow& glow = merged.glow->glow;
			const int level = static_cast<int>(std::lround(Brightness(glow, objects[merged.objects[i]]) * (LevelsOf(glow) - 1)));
			if (merged.levels[i] == level)
				continue;
			changed.insert({ merged.levels[i], level });
			merged.levels[i] = level;
		}
		for (const int level : changed)
			ShowPiece(merged, level, objects);
	}
}

void ZNWorldView::Clear()
{
	// Backwards, because the scene reuses the last freed slot first: this keeps the objects in file order.
	for (size_t i = volumeHandles.size(); i-- > 0;)
		scene.Destroy(volumeHandles[i]);
	for (size_t i = leds.size(); i-- > 0;)
		if (glowing[leds[i].glowing].look->led)   // else it is one of the objects below
			scene.Destroy(leds[i].handle);
	scene.Destroy(ledRoot);
	ledRoot = {};
	scene.Destroy(beadRoot);   // and all beads with it
	beadRoot = {};
	streams.clear();
	fixtures.clear();
	for (size_t i = mergedLooks.size(); i-- > 0;)
		for (const auto& [level, piece] : mergedLooks[i].pieces)
			scene.Destroy(piece.handle);
	mergedLooks.clear();
	for (size_t i = handles.size(); i-- > 0;)
		scene.Destroy(handles[i]);
	RemoveLights();
	volumeHandles.clear();
	handles.clear();
	glowing.clear();
	leds.clear();
	waters.clear();
}

void ZNWorldView::Build(const ZNSim::World& world)
{
	Clear();
	std::map<std::pair<std::string, const void*>, size_t> uses;   // of a mesh, by look
	for (const ZNSim::Object& object : world.GetObjects())
		if (object.shape.triangles && (!filter || filter(object)))
			++uses[{ object.look, object.shape.triangles.get() }];
	for (const ZNSim::Object& object : world.GetObjects())
	{
		const bool passes = !filter || filter(object);
		float lowest = 0.0f, highest = 0.0f;
		const bool canBeCut = passes && IsCut(object, lowest, highest);
		if (canBeCut && lowest >= cut->height)
		{
			handles.push_back({});
			continue;
		}
		const bool cutHere = canBeCut && highest > cut->height;
		if (passes && CanMerge(object) && (cutHere || (uses[{ object.look, object.shape.triangles.get() }] - 1) * object.shape.triangles->size() / 3 <= kMostCopied))
		{
			// See-through ones stay in one piece: they would be drawn over each other in another order.
			std::pair<int, int> area;
			if (!looks[object.look].seeThrough)
			{
				const ZNVector3 middle = object.pose.position + object.pose.rotation.Rotate(MiddleOf(object.shape));
				area = { static_cast<int>(std::floor(middle.x / kAreaSize)), static_cast<int>(std::floor(middle.z / kAreaSize)) };
			}
			Merged* merged = &MergedFor(object.look, area);
			if (cutHere && !looks[object.look].seeThrough && looks.count(cut->cap))
			{
				std::vector<ZNVector3> whole;
				Outline edge;
				ZNMeshFactory::AddCorners(*object.shape.triangles, object.pose.position, object.pose.rotation, whole);
				CutAbove(whole, cut->height, edge);
				FillOutline(edge, cut->height, MergedFor(cut->cap, {}).more);   // a deque: the other one stays where it is
			}
			if (merged->glow)
				glowing.push_back({ handles.size(), merged->glow, object.look, MiddleOf(object.shape) });   // for the light around it
			merged->objects.push_back(handles.size());
			merged->levels.push_back(0);
			handles.push_back({});
			continue;
		}
		ZNGameObject* shown = passes ? Show(object.name, object.look, object.shape, object.pose) : nullptr;
		if (!shown)
			handles.push_back({});
		else
			handles.push_back(looks[object.look].seeThrough ? scene.AddForwardGameObject(shown) : scene.AddGameObject(shown));
	}
	if (roomLook)
		for (const ZNSim::Room& room : world.GetRooms())
			if (const std::string look = roomLook(room); looks.count(look))
			{
				Outline around;
				for (size_t i = 0; i < room.outline.size(); ++i)
					around.push_back({ room.outline[i], room.outline[(i + 1) % room.outline.size()] });
				FillOutline(around, room.floor + kAboveFloor, MergedFor(look, {}).more);
			}
	settled.assign(handles.size(), false);
	for (Merged& merged : mergedLooks)
		ShowPiece(merged, 0, world.GetObjects());
	if (!glows.empty())
	{
		ledRoot = scene.AddModelRoot("LEDs", Transform())->GetHandle();
		for (size_t i = 0; i < handles.size(); ++i)
			if (scene.Resolve(handles[i]))
				AddLeds(i, world.GetObjects()[i]);
		for (Led& led : leds)
			ShowLevel(led, 0);
		for (size_t i = 0; i < spillLights; ++i)
		{
			lights.emplace_back(Platform::CreatePointLight());
			lights.back()->SetIntensity(0.0f);
			scene.AddPointLight(lights.back().get());
		}
	}
	if (!beadLooks.empty() || fixtureWater)
		beadRoot = scene.AddModelRoot("Water", Transform())->GetHandle();
	AddBeads(world);
	AddFixtures(world);
	for (const ZNSim::Volume& volume : world.GetVolumes())
	{
		ZNGameObject* shown = Show(volume.name, volume.look, volume.shape, volume.pose);
		const ZNSim::Surface& surface = world.GetSurfaces()[volumeHandles.size()];
		if (shown && !surface.height.empty())
		{
			Water water{ volumeHandles.size(), std::unique_ptr<ZNMesh>(Platform::CreateMesh()) };
			BuildWaterVertices(volume, surface, 1.0f, waterVertices);
			water.mesh->Init(waterVertices, BuildWaterIndices(surface));
			water.mesh->SetMaterial(shown->GetMaterial());
			shown->SetMesh(water.mesh.get());
			shown->GetTransform().scale = ZNVector3(1.0f, 1.0f, 1.0f);
			waters.push_back(std::move(water));
		}
		volumeHandles.push_back(shown ? scene.AddForwardGameObject(shown) : ZNObjectHandle{});
	}
}

void ZNWorldView::Sync(const ZNSim::Simulation& simulation)
{
	const auto& volumes = simulation.GetWorld().GetVolumes();
	for (size_t i = 0; i < (std::min)(volumes.size(), volumeHandles.size()); ++i)
		if (ZNGameObject* shown = scene.Resolve(volumeHandles[i]))
			shown->SetVisible(volumes[i].on);
	for (Water& water : waters)
		if (volumes[water.volume].on)
		{
			BuildWaterVertices(volumes[water.volume], simulation.GetWorld().GetSurfaces()[water.volume], simulation.GetBlend(), waterVertices);
			water.mesh->UpdateVertices(waterVertices);
		}

	const auto& objects = simulation.GetWorld().GetObjects();
	for (size_t i = 0; i < (std::min)(objects.size(), handles.size()); ++i)
	{
		ZNGameObject* shown = scene.Resolve(handles[i]);
		if (!shown)
			continue;
		shown->SetVisible(!objects[i].hidden);
		if (settled[i] && !objects[i].moves && !objects[i].carried)
			continue;
		settled[i] = true;
		const ZNSim::Pose pose = simulation.GetBlendedPose(objects[i]);
		shown->GetTransform().position = pose.position + offset;
		shown->GetTransform().rotation = pose.rotation.ToEulerDegrees();
	}

	SyncMerged(objects);
	SyncLeds(simulation);
	SyncBeads(simulation);
	SyncFixtures(simulation);
}

void ZNWorldView::AddFixtures(const ZNSim::World& world)
{
	if (!fixtureWater)
		return;
	using Type = ZNSim::PipePart::Type;
	const std::vector<ZNSim::PipePart>& parts = world.GetPlumbing();
	const auto passes = [&](const std::string& name) {
		const ZNSim::Object* object = world.Find(name);
		return !object || !filter || filter(*object);
	};
	std::map<std::string, Fixture> found;   // by the point the water falls to
	for (size_t i = 0; i < parts.size(); ++i)
	{
		if (parts[i].type == Type::Tap)
			found[parts[i].to].taps.push_back(static_cast<int>(i));
		else if (parts[i].type == Type::Cistern)
			found[parts[i].to].cistern = static_cast<int>(i);
		else if (parts[i].type == Type::Basin)
			found[parts[i].from].basin = static_cast<int>(i);
	}

	const auto show = [&](const std::string& name, ZNMesh* mesh, ZNMaterial* material, bool forward) {
		ZNGameObject* shown = new ZNGameObject();
		shown->SetName(name);
		shown->SetMesh(mesh);
		shown->SetMaterial(material);
		shown->SetCastShadow(false);
		shown->SetVisible(false);
		scene.Resolve(beadRoot)->AddChild(shown);
		return forward ? scene.AddForwardGameObject(shown) : scene.AddGameObject(shown);
	};
	const auto create = [&](const std::vector<uint32>& indices) {
		std::unique_ptr<ZNMesh> mesh(Platform::CreateMesh());
		mesh->Init(waterVertices, indices);
		mesh->SetMaterial(fixtureWater);
		return mesh;
	};
	for (auto& [point, fixture] : found)
	{
		if (!passes(fixture.basin >= 0 ? parts[fixture.basin].to : point))
			continue;
		if (fixture.basin >= 0)
		{
			const ZNSim::PipePart& basin = parts[fixture.basin];
			BuildBasinVertices(basin, 0.0f, {}, waterVertices);
			fixture.surface = create(BuildBasinIndices());
			fixture.surfaceHandle = show(basin.to + " water", fixture.surface.get(), fixtureWater, true);
			scene.Resolve(fixture.surfaceHandle)->GetTransform().position = basin.position + offset;
		}
		if (!fixture.taps.empty() && !parts[fixture.taps[0]].sprays)
		{
			BuildJetVertices(0.1f, 0.1f, 0.0f, waterVertices);
			fixture.jet = create(BuildJetIndices());
			fixture.jetHandle = show(point + " jet", fixture.jet.get(), fixtureWater, true);
			scene.Resolve(fixture.jetHandle)->GetTransform().position = parts[fixture.taps[0]].position + offset;
		}
		else if (!fixture.taps.empty() && showerDrops)
		{
			ZNSim::Shape sphere;
			sphere.type = ZNSim::Shape::Type::Sphere;
			sphere.radius = 0.004f;
			for (int i = 0; i < kDrops; ++i)
				fixture.drops.push_back(show(point + " drop", MeshFor(sphere, "drop", showerDrops), showerDrops, false));
		}
		fixtures.push_back(std::move(fixture));
	}
}

void ZNWorldView::SyncFixtures(const ZNSim::Simulation& simulation)
{
	const std::vector<ZNSim::PipePart>& parts = simulation.GetWorld().GetPlumbing();
	const std::vector<ZNSim::PipeFlow>& flows = simulation.GetWorld().GetPipeFlows();
	const double now = simulation.GetTime() - (1.0 - simulation.GetBlend()) * ZNSim::Simulation::kStepSeconds;
	for (Fixture& fixture : fixtures)
	{
		float liters = 0.0f;
		for (const int tap : fixture.taps)
			liters += flows[tap].liters;
		const float passed = static_cast<float>(std::clamp(now - fixture.time, 0.0, 0.5));
		fixture.time = now;
		// The waves repeat after a while anyway; a small number keeps them smooth.
		const float time = static_cast<float>(std::fmod(now, 600.0));

		float surface = 0.0f;   // where the falling water ends
		if (fixture.basin >= 0)
		{
			const ZNSim::PipePart& basin = parts[fixture.basin];
			const ZNSim::PipeFlow& flow = flows[fixture.basin];
			const bool flushing = fixture.cistern >= 0 && simulation.GetWorld().IsControlOn(parts[fixture.cistern].control);
			const float ripples = flushing || flow.sucking ? 0.006f : 0.005f * std::sqrt((std::min)(liters / 0.2f, 1.0f));
			const float swirl = flushing || flow.sucking ? 1.0f : 0.0f;
			fixture.ripples += (ripples - fixture.ripples) * (std::min)(3.0f * passed, 1.0f);
			fixture.swirl += (swirl - fixture.swirl) * (std::min)(5.0f * passed, 1.0f);
			if (fixture.ripples < 5e-5f)
				fixture.ripples = 0.0f;
			if (fixture.swirl < 0.01f)
				fixture.swirl = 0.0f;

			BasinMotion motion{ ZNVector3(), fixture.ripples, fixture.swirl, time };
			if (!fixture.taps.empty())
				motion.middle = parts[fixture.taps[0]].position - basin.position;
			surface = basin.position.y + (std::max)(flow.depth, BasinWallAt(basin, motion.middle.x, motion.middle.z));
			const bool wet = flow.depth > 0.002f;
			scene.Resolve(fixture.surfaceHandle)->SetVisible(wet);
			if (wet && (fixture.ripples > 0.0f || fixture.swirl > 0.0f || flow.depth != fixture.depth))
			{
				BuildBasinVertices(basin, flow.depth, motion, waterVertices);
				fixture.surface->UpdateVertices(waterVertices);
				// The one just built may still have had the last of the ripples in it.
				fixture.depth = fixture.ripples > 0.0f || fixture.swirl > 0.0f ? -1.0f : flow.depth;
			}
			else if (wet && fixture.depth < 0.0f)
				fixture.depth = flow.depth;
		}
		if (fixture.jet)
		{
			const ZNSim::PipePart& tap = parts[fixture.taps[0]];
			const float length = fixture.basin >= 0 ? tap.position.y - surface : 0.3f;
			const bool shown = liters > 0.0f && length > 0.005f;
			scene.Resolve(fixture.jetHandle)->SetVisible(shown);
			if (shown)
			{
				BuildJetVertices(liters, length, time, waterVertices);
				fixture.jet->UpdateVertices(waterVertices);
			}
		}
		if (!fixture.drops.empty())
		{
			const ZNSim::PipePart& tap = parts[fixture.taps[0]];
			const ZNVector3 way = tap.landing - tap.position;
			const float gravity = 9.81f, fall = (std::sqrt(kDropStart * kDropStart - 2.0f * gravity * way.y) - kDropStart) / gravity;
			const int count = static_cast<int>(kDrops * (std::min)(liters / 0.2f, 1.0f));
			for (int i = 0; i < kDrops; ++i)
			{
				ZNGameObject* drop = scene.Resolve(fixture.drops[i]);
				drop->SetVisible(i < count);
				if (i >= count)
					continue;
				const float at = time / fall + Scatter(i, 0), part = at - std::floor(at), flown = part * fall;
				const float turn = 6.2832f * Scatter(i, 1), wide = std::sqrt(Scatter(i, 2)) * (kDropWidth + (kDropSpread - kDropWidth) * part);
				drop->GetTransform().position = tap.position + offset
					+ ZNVector3(way.x * part + wide * std::cos(turn), -kDropStart * flown - 0.5f * gravity * flown * flown, way.z * part + wide * std::sin(turn));
				drop->GetTransform().scale = ZNVector3(0.0035f, 0.016f, 0.0035f);
			}
		}
	}
}

void ZNWorldView::AddBeads(const ZNSim::World& world)
{
	if (beadLooks.empty())
		return;
	std::unordered_map<std::string, const ZNSim::Object*> passing;
	for (const ZNSim::Object& object : world.GetObjects())
		if (!filter || filter(object))
			passing.emplace(object.name, &object);

	std::set<std::string> basins;   // the points below them
	for (const ZNSim::PipePart& part : world.GetPlumbing())
		if (part.type == ZNSim::PipePart::Type::Basin)
			basins.insert(part.to);
	ZNSim::Shape sphere;
	sphere.type = ZNSim::Shape::Type::Sphere;
	sphere.radius = 0.02f;
	for (size_t i = 0; i < world.GetPlumbing().size(); ++i)
	{
		const ZNSim::PipePart& pipe = world.GetPlumbing()[i];
		const auto look = beadLooks.find(pipe.look);
		if (look == beadLooks.end() || std::none_of(pipe.objects.begin(), pipe.objects.end(), [&](const std::string& name) { return passing.count(name) != 0; }))
			continue;
		Stream stream{ i };
		stream.reached.push_back(0.0f);
		for (size_t k = 1; k < pipe.path.size(); ++k)
			stream.reached.push_back(stream.reached.back() + (pipe.path[k] - pipe.path[k - 1]).Length());
		// Not where the pipe ends in a basin: they would stick out of its bottom.
		stream.to = stream.reached.back();
		if (basins.count(pipe.from))
			stream.from = (std::min)(kBeadsBelowBasin, stream.to);
		if (basins.count(pipe.to))
			stream.to = (std::max)(stream.to - kBeadsBelowBasin, stream.from);
		for (ZNMaterial* material : look->second.materials)
			stream.shades.push_back(MeshFor(sphere, "/water", material));
		const int count = static_cast<int>(stream.reached.back() / kBeadPitch) + 1;
		for (int k = 0; k < count; ++k)
		{
			ZNGameObject* bead = new ZNGameObject();
			bead->SetName(pipe.name + " water");
			bead->SetMesh(stream.shades.front());
			bead->SetMaterial(look->second.materials.front());
			bead->SetCastShadow(false);
			bead->SetVisible(false);
			scene.Resolve(beadRoot)->AddChild(bead);
			stream.beads.push_back(scene.AddGameObject(bead));
		}
		streams.push_back(std::move(stream));
	}
}

void ZNWorldView::SyncBeads(const ZNSim::Simulation& simulation)
{
	const ZNSim::World& world = simulation.GetWorld();
	for (Stream& stream : streams)
	{
		const ZNSim::PipePart& pipe = world.GetPlumbing()[stream.pipe];
		const ZNSim::PipeFlow& flow = world.GetPipeFlows()[stream.pipe];
		const bool flowing = flow.speed != 0.0f;
		if (!flowing && !stream.shown)
			continue;
		stream.shown = flowing;

		const float amount = std::sqrt((std::min)(std::fabs(flow.liters) / kBeadFull, 1.0f));
		const float radius = pipe.radius + kBeadLeast + (kBeadMost - kBeadLeast) * amount;
		// Between two steps, like everything else.
		const double run = flow.run - flow.speed * (1.0 - simulation.GetBlend()) * ZNSim::Simulation::kStepSeconds;
		float at = static_cast<float>(run - std::floor(run / kBeadPitch) * kBeadPitch);
		size_t part = 1;
		const BeadLook& look = beadLooks.at(pipe.look);
		for (const ZNObjectHandle handle : stream.beads)
		{
			ZNGameObject* bead = scene.Resolve(handle);
			bead->SetVisible(flowing && at >= stream.from && at < stream.to);
			if (bead->IsVisible())
			{
				while (part + 1 < stream.reached.size() && stream.reached[part] < at)
					++part;
				const float along = (at - stream.reached[part - 1]) / (stream.reached[part] - stream.reached[part - 1]);
				bead->GetTransform().position = pipe.path[part - 1] + (pipe.path[part] - pipe.path[part - 1]) * along + offset;
				bead->GetTransform().scale = ZNVector3(1.0f, 1.0f, 1.0f) * radius;
				if (stream.shades.size() > 1 && !flow.along.empty())
				{
					const size_t piece = (std::min)(static_cast<size_t>(at / stream.reached.back() * flow.along.size()), flow.along.size() - 1);
					const float  warm = std::clamp((flow.along[piece] - look.low) / (look.high - look.low), 0.0f, 1.0f);
					const size_t shade = static_cast<size_t>(std::lround(warm * (stream.shades.size() - 1)));
					bead->SetMesh(stream.shades[shade]);
					bead->SetMaterial(look.materials[shade]);
				}
			}
			at += kBeadPitch;
		}
	}
}

void ZNWorldView::SyncLeds(const ZNSim::Simulation& simulation)
{
	const auto& objects = simulation.GetWorld().GetObjects();
	for (Led& led : leds)
	{
		const Glowing& own = glowing[led.glowing];
		const TouchGlow& glow = own.look->glow;
		const ZNSim::Object& object = objects[own.object];
		const ZNSim::Pose pose = simulation.GetBlendedPose(object);
		const ZNVector3 position = pose.position + pose.rotation.Rotate(led.offset);
		float brightness = Brightness(glow, object);
		if (glow.reach > 0.0f && brightness > 0.0f)
		{
			const ZNVector3 apart = position - object.touchPoint;
			brightness *= std::clamp(1.5f - 1.5f * std::sqrt(apart.x * apart.x + apart.z * apart.z) / glow.reach, 0.0f, 1.0f);
		}
		ShowLevel(led, static_cast<int>(std::lround(brightness * (LevelsOf(glow) - 1))));
		if (own.look->led)
		{
			Transform& transform = scene.Resolve(led.handle)->GetTransform();
			transform.position = position + offset;
			transform.rotation = pose.rotation.ToEulerDegrees();
		}
	}

	struct Spill { ZNVector3 position; const TouchGlow* glow; float strength, order; size_t object; };
	std::vector<Spill> spills;
	for (const Glowing& own : glowing)
	{
		const TouchGlow& glow = own.look->glow;
		const ZNSim::Object& object = objects[own.object];
		const float brightness = Brightness(glow, object);
		if (glow.swell > 0.0f)
		{
			const float left = std::clamp(1.0f - object.sinceTouch / (glow.seconds + kLedOff), 0.0f, 1.0f);
			const ZNVector3 scale = ScaleFor(object.shape);
			const float grown = 1.0f + glow.swell * left * left;
			scene.Resolve(handles[own.object])->GetTransform().scale = ZNVector3(scale.x * grown, scale.y, scale.z * grown);
		}
		if (glow.spill > 0.0f && brightness > 0.001f)   // not 0: a little current is left in switched off circuits
			spills.push_back({ glow.reach > 0.0f ? object.touchPoint : object.pose.position + object.pose.rotation.Rotate(own.middle), &glow, glow.spill * brightness, glow.spill * brightness, own.object });
	}
	const size_t shown = (std::min)(spills.size(), lights.size());
	// More than there are lights: those near the camera. They keep their light, or their shadows would be drawn again.
	if (const ZNCamera* camera = scene.GetCamera(); camera && spills.size() > lights.size())
		for (Spill& spill : spills)
		{
			const float apart = (spill.position + offset - camera->GetPosition()).Length() / (std::max)(spill.glow->spillReach, 0.1f);
			spill.order /= 1.0f + apart * apart;
		}
	std::partial_sort(spills.begin(), spills.begin() + shown, spills.end(), [](const Spill& a, const Spill& b) { return a.order > b.order; });
	spills.resize(shown);
	lightOf.resize(lights.size(), SIZE_MAX);
	std::vector<const Spill*> given(lights.size());
	for (size_t i = 0; i < lights.size(); ++i)
		for (Spill& spill : spills)
			if (spill.object == lightOf[i])
				given[i] = &spill;
	for (const Spill& spill : spills)
		if (std::find(given.begin(), given.end(), &spill) == given.end())
			*std::find(given.begin(), given.end(), nullptr) = &spill;
	for (size_t i = 0; i < lights.size(); ++i)
	{
		lights[i]->SetIntensity(given[i] ? given[i]->strength : 0.0f);
		lightOf[i] = given[i] ? given[i]->object : SIZE_MAX;
		if (!given[i])
			continue;
		const TouchGlow& glow = *given[i]->glow;
		lights[i]->SetColor(glow.color);
		lights[i]->SetCastShadow(glow.lampShadows);
		lights[i]->SetRadius(glow.spillReach);
		lights[i]->SetAttenuation(1.0f, 0.0f, 48.0f / (glow.spillReach * glow.spillReach));
		// LEDs are set into something: their light starts above it.
		lights[i]->SetPosition(given[i]->position + offset + ZNVector3(0.0f, glow.byPower ? 0.0f : 0.3f, 0.0f));
	}
}
