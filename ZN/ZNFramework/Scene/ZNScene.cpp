#include "ZNScene.h"
#include "ZNGameObject.h"
#include "ZNCamera.h"
#include "ZNFramework/Graphics/ZNLight.h"
#include "ZNFramework/Graphics/ZNGraphicsContext.h"
#include "ZNFramework/Graphics/ZNMaterial.h"
#include "ZNFramework/Graphics/ZNMaterialParams.h"
#include "ZNFramework/Graphics/ZNMaterialFactory.h"
#include "ZNFramework/Graphics/ZNMesh.h"
#include "ZNFramework/Graphics/ZNShader.h"
#include "ZNFramework/Graphics/ZNCommandQueue.h"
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

// False whenever a shared instanced draw can't stand in for the per-object one: no instanced
// shader compiled, the Debug panel toggle is off (so before/after can be measured back to back on
// the same scene), or wireframe view mode, whose per-object selection highlight can't be expressed
// by a single draw that shares one material/CB across every instance in it.
bool ZNScene::InstancingUsable(const ZNShader* instancedShader)
{
	if (!instancedShader) return false;
	ZNGraphicsContext& ctx = ZNGraphicsContext::GetInstance();
	if (!ctx.IsInstancingEnabled()) return false;
	ZNCommandQueue* cq = ctx.GetCommandQueue();
	return !(cq && cq->GetViewMode() == ViewMode::Wireframe);
}

// Groups objects that share a Mesh (already 1:1 with Material in this codebase — see
// SceneBinding::Apply / VehicleScene::SpawnCarInstance, both hand every instance the SAME shared
// Mesh*) into instanced batches; anything with a unique Mesh (Ground, EGO, other scenes' one-off
// objects) comes back in `singles` for the unchanged per-object path.
bool ZNScene::Casts(const ZNGameObject& object, Casters casters)
{
	return casters == Casters::All || (object.GetCastShadow() && (casters == Casters::Sun || object.GetBlocksLamps()));
}

void ZNScene::BuildMeshBatches(bool forward, Casters casters,
                               std::vector<MeshBatch>& batches,
                               std::vector<ZNGameObject*>& singles) const
{
	std::unordered_map<ZNMesh*, std::vector<ZNGameObject*>> byMesh;
	ForEachLiveObject(forward, [&](ZNGameObject* obj) {
		if (!obj->IsVisible() || !obj->GetMesh()) return;
		if (!Casts(*obj, casters)) return;
		byMesh[obj->GetMesh()].push_back(obj);
	});

	for (auto& [meshPtr, objs] : byMesh)
	{
		if (objs.size() >= 2)
			batches.push_back({ meshPtr, std::move(objs) });
		else
			for (ZNGameObject* obj : objs) singles.push_back(obj);
	}
}

namespace
{
	// One instanced draw stands in for objs.size() per-object draws, so the stats those draws would
	// have recorded (triangles, vertices) still have to land somewhere for the Stats panel to mean
	// anything — while the draw-call count deliberately goes up by exactly 1.
	void RecordBatchStats(ZNMesh* mesh, size_t instanceCount)
	{
		ZNGameObject::RecordDrawCall(
			static_cast<int>(mesh->GetIndexCount() / 3) * static_cast<int>(instanceCount),
			static_cast<int>(mesh->GetVertexCount()) * static_cast<int>(instanceCount));
	}

	void CollectWorlds(const std::vector<ZNGameObject*>& objs, std::vector<ZNMatrix4>& out)
	{
		out.clear();
		out.reserve(objs.size());
		for (ZNGameObject* obj : objs)
			out.push_back(obj->GetWorldMatrix());
	}
}

void ZNScene::Render()
{
	// Runs inside GBufferPass, before lighting and ForwardRenderPass read the context.
	SyncGraphicsContext();

	ZNGraphicsContext& ctx = ZNGraphicsContext::GetInstance();
	ZNShader* singleShader = hideBackFaces ? ctx.GetGBufferFrontShader() : ctx.GetGBufferShader();
	ZNShader* instancedShader = hideBackFaces ? ctx.GetGBufferFrontInstancedShader() : ctx.GetGBufferInstancedShader();
	if (hideBackFaces && singleShader)
		singleShader->Bind();   // GBufferPass has bound the normal one

	if (!InstancingUsable(instancedShader))
	{
		ForEachLiveObject(false, [](ZNGameObject* obj) { obj->Render(); });
		return;
	}

	std::vector<MeshBatch>     batched;
	std::vector<ZNGameObject*> singles;
	BuildMeshBatches(false, Casters::All, batched, singles);

	// Draw every batch first, all under one PSO bind...
	if (!batched.empty())
	{
		instancedShader->Bind();

		std::vector<ZNMatrix4> worldMatrices;
		for (auto& batch : batched)
		{
			CollectWorlds(batch.objects, worldMatrices);
			batch.mesh->RenderInstanced(worldMatrices);
			RecordBatchStats(batch.mesh, batch.objects.size());
		}
	}

	// ...then restore the per-object GBuffer PSO before the per-object path, which (via
	// Material::Bind()) assumes it's already bound and never rebinds it itself in MRT mode.
	if (!singles.empty())
	{
		if (!batched.empty())
		{
			if (singleShader) singleShader->Bind();
		}
		for (ZNGameObject* obj : singles)
			obj->Render();
	}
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
		if (!obj->IsVisible() || !obj->GetMesh() || !obj->GetMesh()->GetIndexCount() || !Casts(*obj, Casters::Lamps)) return;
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

void ZNScene::RenderShadow(const ZNMatrix4& lightViewProj, ZNShader* shadowShader, bool ofLamp)
{
	const Casters casters = ofLamp ? Casters::Lamps : Casters::Sun;
	// Shadow casters come from the deferred (opaque) list. Forward/transparent objects (glass,
	// windows) intentionally cast no shadow.
	ZNShader* instancedShader = ZNGraphicsContext::GetInstance().GetShadowInstancedShader();

	if (!InstancingUsable(instancedShader))
	{
		ForEachLiveObject(false, [&](ZNGameObject* obj) { if (Casts(*obj, casters)) obj->RenderShadow(lightViewProj, shadowShader); });
		return;
	}

	if (ofLamp)
	{
		ForEachLampCaster(lightViewProj, [&](ZNMesh& mesh, const std::vector<ZNMatrix4>& worlds) {
			mesh.RenderShadowInstanced(lightViewProj, instancedShader, worlds);
			RecordBatchStats(&mesh, worlds.size());
		});
		return;
	}

	// castShadow is filtered up front here instead, so a mesh shared by both casters and
	// non-casters batches only its casters.
	std::vector<MeshBatch>     batched;
	std::vector<ZNGameObject*> singles;
	BuildMeshBatches(false, casters, batched, singles);

	std::vector<ZNMatrix4> worldMatrices;
	for (auto& batch : batched)
	{
		CollectWorlds(batch.objects, worldMatrices);
		batch.mesh->RenderShadowInstanced(lightViewProj, instancedShader, worldMatrices);
		RecordBatchStats(batch.mesh, batch.objects.size());
	}

	// Mesh::RenderShadow() binds the per-object shadow PSO itself, so no restore is needed here.
	for (ZNGameObject* obj : singles)
		obj->RenderShadow(lightViewProj, shadowShader);
}

void ZNScene::RenderForward()
{
	// ZNGraphicsContext was already synced by Render() earlier this frame (GBufferPass precedes
	// ForwardRenderPass, and nothing in between rebinds camera/lights), so no re-push here.
	// Water first: it reads what is behind it, and what is see-through can then be drawn over it.
	const auto readsScene = [](const ZNGameObject* obj) { return obj->GetMaterial() && obj->GetMaterial()->ReadsScene(); };
	ForEachLiveObject(true, [&](ZNGameObject* obj) { if (readsScene(obj)) obj->Render(); });
	ForEachLiveObject(true, [&](ZNGameObject* obj) { if (!readsScene(obj)) obj->Render(); });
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

void ZNScene::AddOffscreenCamera(ZNCamera* cam, ZNRenderTexture* rt,
                                  const std::string& resourceName, ZNShader* forwardShader,
                                  ZNShader* forwardInstancedShader)
{
	offscreenCamEntries.push_back({ cam, rt, resourceName, forwardShader, forwardInstancedShader, {} });
	const size_t idx = offscreenCamEntries.size() - 1;

	ZNCommandQueue* cmdQ = ZNGraphicsContext::GetInstance().GetCommandQueue();
	if (!cmdQ)
		return;   // ZNSceneDrawer draws it
	cmdQ->AddOffscreenCamera(cam, rt, resourceName, [this, idx]()
	{
		// Every scene's offscreen passes stay registered (eager init); skip the geometry work
		// unless this scene is the active one. The RT keeps its last frame, which is never shown
		// while the scene is inactive (each scene draws only its own thumbnails).
		if (!IsActiveScene()) return;

		OffscreenCamEntry& entry = offscreenCamEntries[idx];

		// Offscreen passes run before the active scene's GBuffer pass, so the global
		// lighting context may still belong to the previously active scene. Push this
		// callback owner's lighting explicitly while preserving the offscreen camera
		// that OffscreenCameraPass installed immediately before invoking us.
		ZNGraphicsContext& ctx = ZNGraphicsContext::GetInstance();
		ctx.SetSpotLights(spotLights);
		ctx.SetPointLights(pointLights);
		ctx.SetDirectionalLight(directionalLight);
		ctx.SetDiscoSources(sceneDiscoSources);

		// Lookup or lazily create the forward material standing in for a main-pass one, so this
		// pass shades with the object's real params through entry.forwardShader.
		auto forwardMaterialFor = [&entry](ZNMaterial* mainMat) -> ZNMaterial*
		{
			auto it = entry.matCache.find(mainMat);
			if (it != entry.matCache.end())
			{
				// Sync params so Inspector edits to the main material are reflected.
				it->second->SetParams(mainMat->GetParams());
				return it->second;
			}
			MaterialParams p = mainMat->GetParams();
			ZNMaterial* fwdMat = ZNMaterialFactory::CreatePBR(
				entry.forwardShader, p.albedoColor, p.metallic, p.roughness, p.ao);
			fwdMat->SetParams(p);        // sync useAlbedoTexture and other fields
			fwdMat->CopyTexturesFrom(mainMat);
			entry.matCache[mainMat] = fwdMat;
			return fwdMat;
		};

		// Temporarily override the mesh material, render, then restore.
		auto renderWith = [&](ZNGameObject* obj, ZNMaterial* fwdMat, auto&& draw)
		{
			ZNMaterial* origMat = obj->GetMaterial();
			obj->GetMesh()->SetMaterial(fwdMat);
			draw();
			obj->GetMesh()->SetMaterial(origMat);
		};

		if (!InstancingUsable(entry.forwardInstancedShader))
		{
			ForEachLiveObject(false, [&](ZNGameObject* obj)
			{
				if (!obj->IsVisible() || !obj->GetMesh()) return;
				ZNMaterial* mainMat = obj->GetMaterial();
				if (!mainMat) return;
				ZNMaterial* fwdMat = forwardMaterialFor(mainMat);
				renderWith(obj, fwdMat, [&] { obj->Render(); });
			});
			return;
		}

		std::vector<MeshBatch>     batched;
		std::vector<ZNGameObject*> singles;
		BuildMeshBatches(false, Casters::All, batched, singles);

		std::vector<ZNMatrix4> worldMatrices;
		for (auto& batch : batched)
		{
			// Mesh and Material are 1:1 here, so one stand-in material covers the whole batch.
			ZNGameObject* first   = batch.objects.front();
			ZNMaterial*   mainMat = first->GetMaterial();
			if (!mainMat) { for (ZNGameObject* o : batch.objects) singles.push_back(o); continue; }

			ZNMaterial* fwdMat = forwardMaterialFor(mainMat);
			CollectWorlds(batch.objects, worldMatrices);

			// Material::Bind() binds its own shader during a forward pass, so the batch's shader
			// has to be the instanced one for the duration of the draw. Restoring it to
			// entry.forwardShader afterwards keeps the cached material usable by the per-object
			// path below (and by the next frame, if the toggle flips).
			fwdMat->SetShader(entry.forwardInstancedShader);
			renderWith(first, fwdMat, [&] { batch.mesh->RenderForwardInstanced(worldMatrices); });
			fwdMat->SetShader(entry.forwardShader);

			RecordBatchStats(batch.mesh, batch.objects.size());
		}

		for (ZNGameObject* obj : singles)
		{
			ZNMaterial* mainMat = obj->GetMaterial();
			if (!mainMat) continue;
			ZNMaterial* fwdMat = forwardMaterialFor(mainMat);
			renderWith(obj, fwdMat, [&] { obj->Render(); });
		}
	});
}

void ZNScene::AddCubemapCapture(const ZNVector3& position, float nearZ, float farZ,
                                 uint32 resolution, const std::string& resourceName,
                                 ZNShader* forwardShader,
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
	cubemapCaptureEntries.push_back({ cams, resolution, forwardShader, excludeObjects, {} });
	const size_t idx = cubemapCaptureEntries.size() - 1;

	// Directions with no scene geometry show this scene's own skybox. Not the globally active one: this
	// one-shot capture runs on the first frame regardless of which scene is active (that leak is what made
	// MirrorBall's reflection pick up another scene's background).
	ZNCommandQueue* cmdQ = ZNGraphicsContext::GetInstance().GetCommandQueue();
	if (!cmdQ)
	{
		environment.reset(Platform::CreateCubeTexture(resolution));   // ZNSceneDrawer draws it
		return;
	}
	environment = cmdQ->AddCubemapCapture(cams, resolution, resourceName, [this]() { return skybox.get(); }, [this, idx](uint32)
	{
		CubemapCaptureEntry& entry = cubemapCaptureEntries[idx];

		// CubeCapturePass executes before GBufferPass in the render graph, which is the
		// only place ZNScene::Render() (and thus SetSpotLights/SetDirectionalLight) normally
		// runs. Since this capture is one-shot on the very first frame, ZNGraphicsContext's
		// light data would otherwise still be unset — so set it explicitly here.
		ZNGraphicsContext& ctx = ZNGraphicsContext::GetInstance();
		ctx.SetSpotLights(spotLights);
		ctx.SetPointLights(pointLights);
		ctx.SetDirectionalLight(directionalLight);

		ForEachLiveObject(false, [&](ZNGameObject* obj)
		{
			if (!obj->IsVisible() || !obj->GetMesh()) return;
			if (std::find(entry.excludeObjects.begin(), entry.excludeObjects.end(), obj) != entry.excludeObjects.end())
				return;

			ZNMaterial* mainMat = obj->GetMaterial();
			if (!mainMat) return;

			ZNMaterial* fwdMat = nullptr;
			auto it = entry.matCache.find(mainMat);
			if (it == entry.matCache.end())
			{
				MaterialParams p = mainMat->GetParams();
				fwdMat = ZNMaterialFactory::CreatePBR(
					entry.forwardShader, p.albedoColor, p.metallic, p.roughness, p.ao);
				fwdMat->SetParams(p);
				fwdMat->CopyTexturesFrom(mainMat);
				entry.matCache[mainMat] = fwdMat;
			}
			else
			{
				fwdMat = it->second;
			}

			ZNMaterial* origMat = obj->GetMaterial();
			obj->GetMesh()->SetMaterial(fwdMat);
			obj->Render();
			obj->GetMesh()->SetMaterial(origMat);
		});
	});
}

void ZNScene::SetEnvCubemapTexture(const std::filesystem::path& panoramaPath, uint32 faceSize)
{
	environment = Platform::LoadCubeTexture(panoramaPath, faceSize, true);
}

void ZNScene::ApplyEnvCubemap()
{
	if (ZNCommandQueue* queue = ZNGraphicsContext::GetInstance().GetCommandQueue())   // none on the Mac
		queue->SetEnvironment(environment.get());
}

void ZNScene::SetSkyboxTexture(const std::filesystem::path& panoramaPath, uint32 faceSize)
{
	skybox = Platform::LoadCubeTexture(panoramaPath, faceSize, true);
}

void ZNScene::ApplySkybox()
{
	if (ZNCommandQueue* queue = ZNGraphicsContext::GetInstance().GetCommandQueue())
		queue->SetSkybox(skybox.get());
}

void ZNScene::SetBloom(float threshold, float intensity)
{
	bloomThreshold = threshold;
	bloomIntensity = intensity;

	// Only the active scene owns the global slot; the rest just record their numbers for
	// ApplyBloom() to push on switch-in.
	if (IsActiveScene())
		ApplyBloom();
}

void ZNScene::ApplyBloom()
{
	ZNCommandQueue* cmdQ = ZNGraphicsContext::GetInstance().GetCommandQueue();
	if (!cmdQ) return;
	cmdQ->SetBloomThreshold(bloomThreshold);
	cmdQ->SetBloomIntensity(bloomIntensity);
}
