#include "ZNScene.h"
#include "ZNGameObject.h"
#include "ZNCamera.h"
#include "ZNFramework/Graphics/ZNLight.h"
#include "ZNFramework/Graphics/ZNGraphicsContext.h"
#include "ZNFramework/Graphics/ZNMesh.h"
#include "ZNFramework/Graphics/ZNCubeTexture.h"
#include "ZNFramework/Graphics/Platform/GraphicsAPI.h"
#include "ZNFramework/Math/ZNMatrix4.h"
#include "ZNFramework/Math/ZNVector3.h"
#include <algorithm>

using namespace ZNFramework;

ZNScene* ZNScene::s_activeScene = nullptr;

// out-of-line: unique_ptr<ZNGameObject> needs the complete type here. frees every gameobject.
ZNScene::~ZNScene() = default;

void ZNScene::Update(float deltaTime)
{
	// Update every live object (both categories), straight from the source of truth.
	for (const auto& slot : objectSlots)
	{
		if (slot.obj)
			slot.obj->Update(deltaTime);
	}

	// Update camera if exists
	if (camera)
	{
		camera->UpdateViewMatrix();
	}
}

void ZNScene::SyncGraphicsContext()
{
	ZNGraphicsContext& ctx = ZNGraphicsContext::GetInstance();
	ctx.SetCamera(camera);
	ctx.SetSpotLights(spotLights);
	ctx.SetPointLights(pointLights);
	ctx.SetDirectionalLight(directionalLight);
	ctx.SetDiscoSources(sceneDiscoSources);
}

// Only meshes that are drawn with a solid look: a house shown see-through lets the light of lamps pass too.
void ZNScene::FindLampCasters() const
{
	uint64 version = 0;
	const auto add = [&](const void* data, size_t bytes) {
		for (size_t i = 0; i < bytes; ++i)
			version = (version ^ static_cast<const uint8_t*>(data)[i]) * 1099511628211ull;
	};
	lampCasters.clear();
	lampCastersSorted = false;
	ForEachLiveObject(false, [&](ZNGameObject* obj) {
		if (!obj->IsVisible() || !obj->GetMesh() || !obj->GetMesh()->GetIndexCount() || !obj->GetCastShadow() || !obj->GetBlocksLamps()) return;
		const uint64    mesh = obj->GetMesh()->GetVersion();
		const ZNMatrix4 world = obj->GetWorldMatrix();
		version = 14695981039346656037ull;   // FNV-1a
		add(&mesh, sizeof(mesh));
		add(&world, sizeof(world));

		const ZNVector3 at = obj->GetMesh()->GetMiddle();
		const auto stretch = [&](int row) { return ZNVector3(world.m[row][0], world.m[row][1], world.m[row][2]).Length(); };
		const ZNVector3 middle(at.x * world._11 + at.y * world._21 + at.z * world._31 + world._41,
		                       at.x * world._12 + at.y * world._22 + at.z * world._32 + world._42,
		                       at.x * world._13 + at.y * world._23 + at.z * world._33 + world._43);
		lampCasters.push_back({ obj->GetMesh(), world, middle, obj->GetMesh()->GetRadius() * (std::max)({ stretch(0), stretch(1), stretch(2) }), version });
	});
}

namespace
{
	// The six sides of a view, facing in: a point is outside when it is behind one of them.
	struct ViewSides
	{
		struct Side { ZNVector3 way; float away; } sides[6];

		explicit ViewSides(const ZNMatrix4& viewProjection)
		{
			const auto column = [&](int c, float sign, int with) {
				const auto at = [&](int row) { return sign * viewProjection.m[row][c] + (with < 0 ? 0.0f : viewProjection.m[row][with]); };
				const ZNVector3 way(at(0), at(1), at(2));
				const float length = way.Length();
				return Side{ way * (1.0f / length), at(3) / length };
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
			return std::none_of(std::begin(sides), std::end(sides), [&](const Side& side) {
				return middle.x * side.way.x + middle.y * side.way.y + middle.z * side.way.z + side.away < -radius - 0.01f; });
		}
	};
}

uint64 ZNScene::GetLampShadowVersion(const ZNPointLight& light) const
{
	uint64 version = 0;
	const ZNVector3 at = light.GetPosition();
	for (const LampCaster& caster : lampCasters)
		if ((caster.middle - at).Length() < caster.radius + light.GetRadius())
			version += caster.version;   // the order does not matter
	return version;
}

uint64 ZNScene::GetLampShadowVersion(const ZNMatrix4& viewProjection) const
{
	uint64 version = 0;
	const ViewSides sides(viewProjection);
	for (const LampCaster& caster : lampCasters)
		if (sides.Touch(caster.middle, caster.radius))
			version += caster.version;
	return version;
}

void ZNScene::ForEachLampCaster(const ZNMatrix4& viewProjection, const std::function<void(ZNMesh&, const std::vector<ZNMatrix4>&)>& draw) const
{
	if (!lampCastersSorted)
		std::stable_sort(lampCasters.begin(), lampCasters.end(), [](const LampCaster& a, const LampCaster& b) { return a.mesh->GetVersion() < b.mesh->GetVersion(); });
	lampCastersSorted = true;

	const ViewSides sides(viewProjection);
	std::vector<ZNMatrix4> worlds;
	for (size_t i = 0; i < lampCasters.size();)
	{
		ZNMesh* mesh = lampCasters[i].mesh;
		worlds.clear();
		for (; i < lampCasters.size() && lampCasters[i].mesh == mesh; ++i)
		{
			const LampCaster& caster = lampCasters[i];
			if (sides.Touch(caster.middle, caster.radius))
				worlds.push_back(caster.world);
		}
		if (!worlds.empty())
			draw(*mesh, worlds);
	}
}

void ZNScene::RegisterDebugCamera(ZNCamera* cam, const std::string& name)
{
	if (cam)
		debugCameras.push_back({ cam, name });
}

ZNGameObject* ZNScene::AddModelRoot(const std::string& name, const Transform& modelTransform)
{
	ZNGameObject* root = new ZNGameObject();
	root->SetName(name);
	root->GetTransform() = modelTransform;
	// No mesh -> renders nothing; it only drives child world transforms + Outliner grouping.
	AddGameObject(root);
	return root;
}

// --- object pool -------------------------------------------------------------------------

ZNObjectHandle ZNScene::AdoptObject(ZNGameObject* obj, bool forward)
{
	if (!obj)
		return {};

	uint32 index;
	if (!freeSlots.empty())
	{
		index = freeSlots.back();
		freeSlots.pop_back();
	}
	else
	{
		index = static_cast<uint32>(objectSlots.size());
		objectSlots.emplace_back();
	}

	ObjectSlot& slot = objectSlots[index];
	slot.generation += 1;          // bumped every use -> old handles go stale
	slot.forward = forward;
	slot.obj.reset(obj);           // take ownership

	ZNObjectHandle h{ index, slot.generation };
	obj->SetHandle(h);
	return h;
}

ZNGameObject* ZNScene::Resolve(ZNObjectHandle h) const
{
	if (h.IsNull() || h.index >= objectSlots.size())
		return nullptr;
	const ObjectSlot& slot = objectSlots[h.index];
	if (slot.generation != h.generation || !slot.obj)
		return nullptr;            // stale: slot freed or reused
	return slot.obj.get();
}

void ZNScene::RebuildEnumeration(std::vector<ZNGameObject*>& out, bool forward) const
{
	// Ownership enumeration, derived on demand from objectSlots (the source of truth). Called a
	// handful of times per frame by the UI (Stats/Outliner) — O(pool capacity), negligible here.
	out.clear();
	ForEachLiveObject(forward, [&](ZNGameObject* obj) { out.push_back(obj); });
}

void ZNScene::DestroyObjectInternal(ZNGameObject* obj)
{
	// Children are non-owning raw pointers. Only release objects that this scene actually owns;
	// detach foreign or not-yet-adopted children so they do not retain a dangling parent.
	if (!obj)
		return;
	if (Resolve(obj->GetHandle()) != obj)
	{
		obj->DetachFromParent();
		return;
	}

	// destroy the subtree first (children are separately pool-owned). copy the list because
	// each child's DetachFromParent() mutates it.
	std::vector<ZNGameObject*> kids = obj->GetChildren();
	for (auto* child : kids)
		DestroyObjectInternal(child);

	obj->DetachFromParent();  // so parent's children list doesn't dangle

	const ZNObjectHandle h = obj->GetHandle();
	ObjectSlot& slot = objectSlots[h.index];
	slot.obj.reset();          // free; render passes derive from slots, so it drops out immediately
	freeSlots.push_back(h.index);
}

void ZNScene::Destroy(ZNObjectHandle h)
{
	if (ZNGameObject* obj = Resolve(h))
		DestroyObjectInternal(obj);
}

void ZNScene::Destroy(ZNGameObject* obj)
{
	// only if obj is genuinely a live pool object (guards double-destroy / non-adopted ptr).
	if (obj && Resolve(obj->GetHandle()) == obj)
		DestroyObjectInternal(obj);
}

ZNObjectHandle ZNScene::AddGameObject(ZNGameObject* obj)
{
	if (!obj)
		return {};
	// Adopt into the slot pool only; the render list is derived from slots, not maintained here.
	return AdoptObject(obj, /*forward*/ false);
}

void ZNScene::RemoveGameObject(ZNGameObject* obj)
{
	Destroy(obj);
}

ZNObjectHandle ZNScene::AddForwardGameObject(ZNGameObject* obj)
{
	if (!obj)
		return {};
	return AdoptObject(obj, /*forward*/ true);
}

void ZNScene::RemoveForwardGameObject(ZNGameObject* obj)
{
	Destroy(obj);
}

const std::vector<ZNGameObject*>& ZNScene::GetGameObjects() const
{
	RebuildEnumeration(gameObjects, /*forward*/ false);
	return gameObjects;
}

const std::vector<ZNGameObject*>& ZNScene::GetForwardGameObjects() const
{
	RebuildEnumeration(forwardGameObjects, /*forward*/ true);
	return forwardGameObjects;
}

void ZNScene::SetCamera(ZNCamera* cam)
{
	camera = cam;
}

void ZNScene::AddSpotLight(ZNSpotLight* light)
{
	if (light)
		spotLights.push_back(light);
}

void ZNScene::RemoveSpotLight(ZNSpotLight* light)
{
	auto it = std::find(spotLights.begin(), spotLights.end(), light);
	if (it != spotLights.end())
		spotLights.erase(it);
}

void ZNScene::SetDirectionalLight(ZNDirectionalLight* light)
{
	directionalLight = light;
}

void ZNScene::AddPointLight(ZNPointLight* light)
{
	if (light)
		pointLights.push_back(light);
}

void ZNScene::RemovePointLight(ZNPointLight* light)
{
	auto it = std::find(pointLights.begin(), pointLights.end(), light);
	if (it != pointLights.end())
		pointLights.erase(it);
}

ZNGameObject* ZNScene::FindGameObjectWithTag(const std::string& tag)
{
	// Search all owned objects (both categories), straight from the source of truth.
	for (const auto& slot : objectSlots)
		if (slot.obj && slot.obj->GetTag() == tag)
			return slot.obj.get();
	return nullptr;
}

ZNGameObject* ZNScene::FindGameObjectWithName(const std::string& name)
{
	for (const auto& slot : objectSlots)
		if (slot.obj && slot.obj->GetName() == name)
			return slot.obj.get();
	return nullptr;
}

void ZNScene::AddCubemapCapture(const ZNVector3& position, float nearZ, float farZ, uint32 resolution,
                                const std::vector<ZNGameObject*>& excludeObjects)
{
	// Standard cubemap face basis (Y-up, left-handed): direction to look + up vector per face.
	static const struct { ZNVector3 dir; ZNVector3 up; } kFaces[6] = {
		{ ZNVector3( 1.f,  0.f,  0.f), ZNVector3(0.f, 1.f,  0.f) }, // +X
		{ ZNVector3(-1.f,  0.f,  0.f), ZNVector3(0.f, 1.f,  0.f) }, // -X
		{ ZNVector3( 0.f,  1.f,  0.f), ZNVector3(0.f, 0.f, -1.f) }, // +Y
		{ ZNVector3( 0.f, -1.f,  0.f), ZNVector3(0.f, 0.f,  1.f) }, // -Y
		{ ZNVector3( 0.f,  0.f,  1.f), ZNVector3(0.f, 1.f,  0.f) }, // +Z
		{ ZNVector3( 0.f,  0.f, -1.f), ZNVector3(0.f, 1.f,  0.f) }, // -Z
	};

	std::vector<ZNCamera*> cams;
	for (int i = 0; i < 6; ++i)
	{
		ZNCamera* cam = new ZNCamera();
		cam->SetPosition(position);
		cam->SetView(position, position + kFaces[i].dir, kFaces[i].up);
		cam->SetPerspective(3.14159265f / 2.0f, 1.0f, nearZ, farZ); // 90 deg FOV, square aspect
		cams.push_back(cam);
	}
	cubemapCaptureEntries.push_back({ cams, resolution, excludeObjects });
	environment.reset(Platform::CreateCubeTexture(resolution));   // ZNSceneDrawer fills it
}

void ZNScene::SetEnvCubemapTexture(const std::filesystem::path& panoramaPath, uint32 faceSize)
{
	environment = Platform::LoadCubeTexture(panoramaPath, faceSize, true);
}

void ZNScene::SetSkyboxTexture(const std::filesystem::path& panoramaPath, uint32 faceSize)
{
	skybox = Platform::LoadCubeTexture(panoramaPath, faceSize, true);
}
