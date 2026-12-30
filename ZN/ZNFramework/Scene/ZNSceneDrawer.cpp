#include "ZNSceneDrawer.h"
#include "ZNFramework.h"
#include "ZNFramework/Graphics/Effects/ZNImageLight.h"
#include "ZNFramework/Graphics/Effects/ZNLampShadows.h"
#include "ZNFramework/Graphics/Effects/ZNLighting.h"
#include "ZNFramework/Graphics/Effects/ZNMirror.h"
#include "ZNFramework/Graphics/Effects/ZNOcclusion.h"
#include "ZNFramework/Graphics/Effects/ZNSky.h"
#include "ZNFramework/Graphics/Effects/ZNSnowfall.h"
#include "ZNFramework/Graphics/Effects/ZNSnowGround.h"
#include "ZNFramework/Graphics/Effects/ZNSpotShadows.h"
#include "ZNFramework/Graphics/Lights/ForwardLight.h"
#include "ZNFramework/Graphics/ZNCubeTexture.h"
#include "ZNFramework/Graphics/ZNPipeline.h"
#include "ZNFramework/Graphics/ZNRenderCommands.h"
#include "ZNFramework/Graphics/ZNRenderTexture.h"
#include <algorithm>
#include <map>
#include <utility>

using namespace ZNFramework;

namespace
{

	enum Surface { BaseColor, Normal, DepthCopy, WorldPosition, Arm, Emissive };
	struct SurfaceInfo { TextureFormat format; float clear[4]; };
	const SurfaceInfo kSurfaces[] = {
		{ TextureFormat::RGBA8,    { 0.0f, 0.0f, 0.0f, 1.0f } },
		{ TextureFormat::RGBA16F,  { 0.0f, 0.0f, 0.0f, 0.0f } },
		{ TextureFormat::R32F,     { 1.0f, 0.0f, 0.0f, 0.0f } },   // far
		{ TextureFormat::RGBA16F,  { 0.0f, 0.0f, 0.0f, 0.0f } },
		{ TextureFormat::RGBA8,    { 0.0f, 0.0f, 0.0f, 0.0f } },
		{ TextureFormat::RG11B10F, { 0.0f, 0.0f, 0.0f, 0.0f } },
	};

	PipelineDesc SurfacePipeline(bool hideBackFaces, bool wireframe)
	{
		PipelineDesc desc = { L"gbuffer_instanced.hlsli", kSurfaces[0].format, BlendMode::None, DepthMode::Write };
		for (size_t i = 1; i < std::size(kSurfaces); ++i)
			desc.moreTargets.push_back(kSurfaces[i].format);
		desc.hideBackFaces = hideBackFaces;
		desc.wireframe = wireframe;
		return desc;
	}

	// These must match the shaders.
	struct ViewConstants      { ZNMatrix4 view, projection; };          // gbuffer_instanced.hlsli, forward_pbr_instanced.hlsli
	struct TransformConstants { ZNMatrix4 world, view, projection; };   // what is drawn after the lighting
	static_assert(sizeof(MaterialParams) == 64);

	bool IsShown(const ZNGameObject& object)
	{
		return object.IsVisible() && object.GetMesh() && object.GetMesh()->GetIndexCount() > 0 && object.GetMaterial();
	}

	void SetAlbedo(ZNRenderCommands& commands, const ZNMaterial& material, const ZNTexture& otherwise)
	{
		if (ZNRenderTexture* rendered = material.GetRenderedAlbedo())
			commands.SetTexture(0, *rendered);
		else if (const ZNTexture* texture = material.GetTexture(TextureType::Albedo))
			commands.SetTexture(0, *texture);
		else
			commands.SetTexture(0, otherwise);
	}

	// All of them at once, or one by one to see what that saves. `set` is called before each draw, for all but
	// the world matrices. `slot`: where the shader reads those.
	template <typename F>
	void Draw(ZNRenderCommands& commands, const ZNMesh& mesh, const std::vector<ZNMatrix4>& worlds, uint32 slot, F&& set)
	{
		const size_t each = ZNGraphicsContext::GetInstance().IsInstancingEnabled() ? worlds.size() : 1;
		for (size_t first = 0; first < worlds.size(); first += each)
		{
			set();
			commands.SetBuffer(slot, &worlds[first], sizeof(ZNMatrix4), static_cast<uint32>(each));
			commands.Draw(mesh, static_cast<uint32>(each));
			ZNGameObject::RecordDrawCall(static_cast<int>(mesh.GetIndexCount() / 3 * each), static_cast<int>(mesh.GetVertexCount() * each));
		}
	}

	// In wireframe everything is gray, and what is selected is yellow.
	MaterialParams ParamsOf(const ZNMaterial& material, bool selected)
	{
		MaterialParams params = material.GetParams();
		if (ZNGraphicsContext::GetInstance().IsWireframe())
		{
			params.albedoColor = selected ? ZNVector4(1.0f, 0.85f, 0.0f, 1.0f) : ZNVector4(0.55f, 0.55f, 0.55f, 1.0f);
			params.metallic = 0.0f;
			params.roughness = 1.0f;
			params.useAlbedoTexture = 0.0f;
		}
		return params;
	}

	bool IsSelected(const ZNGameObject& object)
	{
		const ZNGraphicsContext& context = ZNGraphicsContext::GetInstance();
		return context.IsWireframe() && context.GetSelectedObject() == &object;
	}
}

ZNSceneDrawer::ZNSceneDrawer(uint32 width, uint32 height)
	: byEye(std::make_unique<Seen>(width, height))
	, shadowMap(Platform::CreateRenderTexture(ZNDirectionalLight::kShadowMapSize, ZNDirectionalLight::kShadowMapSize, TextureFormat::Depth))
	, casters(Platform::CreatePipeline({ L"shadow_depth_instanced.hlsli", TextureFormat::Depth, BlendMode::None, DepthMode::Write }))
	, solid(Platform::CreatePipeline(SurfacePipeline(false, false)))
	, solidFront(Platform::CreatePipeline(SurfacePipeline(true, false)))
	, wires(Platform::CreatePipeline(SurfacePipeline(false, true)))
	, seen(Platform::CreatePipeline({ L"forward_pbr_instanced.hlsli", TextureFormat::RGBA8, BlendMode::None, DepthMode::Write }))
	, black(Platform::CreateTexture())
	, white(Platform::CreateTexture())
	, lampShadows(std::make_unique<ZNLampShadows>())
	, spotShadows(std::make_unique<ZNSpotShadows>())
	, imageLight(std::make_unique<ZNImageLight>())
	, lighting(std::make_unique<ZNLighting>())
	, sky(std::make_unique<ZNSky>())
	, mirror(std::make_unique<ZNMirror>())
	, snow(std::make_unique<ZNSnowfall>())
	, snowGround(std::make_unique<ZNSnowGround>())
{
	black->InitSolidColor(0, 0, 0, 0);
	white->InitSolidColor(255, 255, 255, 255);
}

ZNSceneDrawer::~ZNSceneDrawer() = default;

ZNSceneDrawer::Seen::Seen(uint32 width, uint32 height)
	: depth(Platform::CreateRenderTexture(width, height, TextureFormat::Depth))
	, sceneCopy(Platform::CreateRenderTexture(width, height, TextureFormat::RGBA16F, false))
	, occlusion(std::make_unique<ZNOcclusion>(width, height))
{
	for (const SurfaceInfo& info : kSurfaces)
	{
		surfaces.emplace_back(Platform::CreateRenderTexture(width, height, info.format, false));
		surfaces.back()->SetClearColor(info.clear[0], info.clear[1], info.clear[2], info.clear[3]);
	}
}

ZNSceneDrawer::Seen::~Seen() = default;

SurfaceTextures ZNSceneDrawer::GetSurfaces() const { return byEye->GetSurfaces(); }

SurfaceTextures ZNSceneDrawer::Seen::GetSurfaces() const
{
	return { *surfaces[BaseColor], *surfaces[Normal], *surfaces[DepthCopy], *surfaces[WorldPosition], *surfaces[Arm], *surfaces[Emissive] };
}

void ZNSceneDrawer::Resize(uint32 width, uint32 height)
{
	byEye->Resize(width, height);
	inMirror.reset();   // made again when needed
	mirrorPicture.reset();
}

void ZNSceneDrawer::Seen::Resize(uint32 width, uint32 height)
{
	for (const auto& surface : surfaces)
		surface->Resize(width, height);
	depth->Resize(width, height);
	sceneCopy->Resize(width, height);
	occlusion->Resize(width, height);
}

void ZNSceneDrawer::Draw(ZNRenderCommands& commands, const ZNScene& scene, ZNRenderTexture& target)
{
	ZNCamera* camera = scene.GetCamera();
	if (!camera)
	{
		commands.Begin({ &target }, nullptr, true);
		commands.End();
		return;
	}

	lampShadows->Prepare(commands);
	spotShadows->Prepare(commands);
	DrawShadows(commands, scene);
	commands.StartPart("Surroundings");
	DrawSurroundings(commands, scene);
	imageLight->Update(commands, scene.GetEnvironment());
	commands.StartPart("Other cameras");
	DrawOtherCameras(commands, scene);
	DrawMirror(commands, scene);
	DrawSeen(commands, scene, *camera, *byEye, target);
}

void ZNSceneDrawer::DrawMirror(ZNRenderCommands& commands, const ZNScene& scene)
{
	const Mirror& glass = scene.GetMirror();
	ZNCamera& camera = *scene.GetCamera();
	ZNMirror::Area area;
	mirrorShows = !ZNGraphicsContext::GetInstance().IsWireframe() && ZNMirror::FindArea(glass, camera, area);
	if (!mirrorShows)
		return;

	commands.StartPart("Mirror");
	const uint32 width = byEye->depth->GetWidth(), height = byEye->depth->GetHeight();
	if (!inMirror)
	{
		inMirror = std::make_unique<Seen>(width, height);
		inMirror->inMirror = true;
		mirrorPicture.reset(Platform::CreateRenderTexture(width, height, TextureFormat::RGBA16F, false));
	}
	ZNCamera behind;
	behind.SetReflection(camera, glass.middle + glass.normal * 0.01f, glass.normal);
	// A little around it as well: some effects look at the pixels beside.
	const float x = 16.0f / width, y = 16.0f / height;
	commands.SetArea((std::max)(area.left - x, 0.0f), (std::max)(area.top - y, 0.0f), (std::min)(area.right + x, 1.0f), (std::min)(area.bottom + y, 1.0f));
	ZNGraphicsContext& context = ZNGraphicsContext::GetInstance();
	ZNCamera* const before = context.GetCamera();
	context.SetCamera(&behind);
	DrawSeen(commands, scene, behind, *inMirror, *mirrorPicture);
	context.SetCamera(before);
	commands.SetArea();
}

void ZNSceneDrawer::DrawSeen(ZNRenderCommands& commands, const ZNScene& scene, ZNCamera& camera, Seen& seen, ZNRenderTexture& target)
{
	const SurfaceTextures seenHere = seen.GetSurfaces();
	const auto part = [&](const char* name) {
		if (!seen.inMirror)   // all of that is one part
			commands.StartPart(name);
	};
	const Mirror& glass = scene.GetMirror();
	const ZNVector3 person = scene.GetCamera()->GetPosition();
	part("Surfaces");
	DrawSurfaces(commands, scene, camera, seen, false);
	if (scene.GetSnowfall().pile > 0.0f && !ZNGraphicsContext::GetInstance().IsWireframe())
		snowGround->Draw(commands, scene.GetSnowfall(), *snow, camera, seenHere, *seen.depth, seen.inMirror ? &person : nullptr);
	if (seen.inMirror)
		DrawSurfaces(commands, scene, camera, seen, true);   // no snow stays on somebody who moves
	part("Occlusion");
	seen.occlusion->Draw(commands, seenHere.worldPosition, seenHere.normal, *shadowMap);
	part("Lighting");
	lighting->Draw(commands, seenHere, seen.occlusion->GetResult(), *imageLight, *lampShadows, *spotShadows, target, !ZNGraphicsContext::GetInstance().IsWireframe());
	part("Sky");
	sky->Draw(commands, camera, seenHere.depth, scene.GetSkybox(), target);
	if (!seen.inMirror)
	{
		part("Scenery");
		scene.DrawScenery(commands, target);
		if (mirrorShows)
			mirror->Draw(commands, glass, camera, *mirrorPicture, *seen.depth, target);
	}
	part("Water, see-through");
	DrawForward(commands, scene, camera, seen, target);
	if (scene.GetSnowfall().flakes > 0 && !ZNGraphicsContext::GetInstance().IsWireframe())
	{
		part("Snow");
		snow->Draw(commands, scene.GetSnowfall(), camera, seenHere.worldPosition, *spotShadows, *imageLight, *seen.depth, target,
		           seen.inMirror ? &glass.middle : nullptr, seen.inMirror ? &glass.normal : nullptr);
	}
}

void ZNSceneDrawer::DrawShadows(ZNRenderCommands& commands, const ZNScene& scene)
{
	commands.StartPart("Shadow of the sun");
	commands.Begin({}, shadowMap.get(), true);
	if (const ZNDirectionalLight* sun = scene.GetDirectionalLight())
		DrawCasters(commands, scene, sun->GetLightViewProjectionMatrix(), false);
	commands.End();

	commands.StartPart("Shadows of lamps");
	const auto& lights = scene.GetPointLights();
	const bool any = std::any_of(lights.begin(), lights.end(), [](const ZNPointLight* light) {
		return light && light->GetCastShadow() && light->GetIntensity() > 0.0f; });
	const auto& spots = scene.GetSpotLights();
	const Snowfall& falling = scene.GetSnowfall();
	const bool snows = falling.flakes > 0 || falling.pile > 0.0f;
	if (any || snows || std::any_of(spots.begin(), spots.end(), ZNSpotShadows::CastsShadow))
		scene.FindLampCasters();
	lampShadows->Update(commands, lights, {
		[&](const ZNPointLight& light) { return scene.GetLampShadowVersion(light); },
		[&](const ZNMatrix4& viewProjection) { return scene.GetLampShadowVersion(viewProjection); },
		[&](const ZNMatrix4& viewProjection) { DrawCasters(commands, scene, viewProjection, true); } });
	const ZNSpotShadows::Casters inTheWay = {
		[&](const ZNMatrix4& viewProjection) { return scene.GetLampShadowVersion(viewProjection); },
		[&](const ZNMatrix4& viewProjection) { DrawCasters(commands, scene, viewProjection, true); } };
	spotShadows->Update(commands, spots, inTheWay);
	if (snows)
	{
		commands.StartPart("Snow on the ground");
		snow->Update(commands, falling, inTheWay);
		snowGround->Update(commands, falling, *snow, inTheWay);
	}
}

void ZNSceneDrawer::DrawCasters(ZNRenderCommands& commands, const ZNScene& scene, const ZNMatrix4& viewProjection, bool ofLamp)
{
	commands.SetPipeline(*casters);
	const auto draw = [&](const ZNMesh& mesh, const std::vector<ZNMatrix4>& worlds) {
		::Draw(commands, mesh, worlds, 3, [&] { commands.SetConstants(0, &viewProjection, sizeof(viewProjection)); });
	};
	if (ofLamp)
	{
		scene.ForEachLampCaster(viewProjection, draw);
		return;
	}
	std::map<const ZNMesh*, std::vector<ZNMatrix4>> groups;
	for (const ZNGameObject* object : scene.GetGameObjects())
		if (IsShown(*object) && object->GetCastShadow())
			groups[object->GetMesh()].push_back(object->GetWorldMatrix());
	for (const auto& [mesh, worlds] : groups)
		draw(*mesh, worlds);
}

void ZNSceneDrawer::DrawSurfaces(ZNRenderCommands& commands, const ZNScene& scene, ZNCamera& camera, Seen& seen, bool worn)
{
	// What looks the same is drawn together.
	std::map<std::tuple<const ZNMesh*, const ZNMaterial*, bool>, std::vector<ZNMatrix4>> groups;
	for (const ZNGameObject* object : scene.GetGameObjects())
		if (IsShown(*object) && object->IsOnlyInMirrors() == worn)
			groups[{ object->GetMesh(), object->GetMaterial(), IsSelected(*object) }].push_back(object->GetWorldMatrix());
	if (worn && groups.empty())
		return;

	const ViewConstants view = { camera.ViewMatrix(), camera.ProjectionMatrix() };
	std::vector<ZNRenderTexture*> targets;
	for (const auto& surface : seen.surfaces)
		targets.push_back(surface.get());

	commands.Begin(targets, seen.depth.get(), !worn);
	commands.SetPipeline(ZNGraphicsContext::GetInstance().IsWireframe() ? *wires : scene.HidesBackFaces() ? *solidFront : *solid);
	for (const auto& [look, worlds] : groups)
	{
		const ZNMaterial& material = *std::get<1>(look);
		const MaterialParams params = ParamsOf(material, std::get<2>(look));
		const auto setTexture = [&](uint32 slot, TextureType type, const ZNTexture& otherwise) {
			const ZNTexture* texture = material.GetTexture(type);
			commands.SetTexture(slot, texture ? *texture : otherwise);
		};
		::Draw(commands, *std::get<0>(look), worlds, 3, [&] {
			commands.SetConstants(0, &view, sizeof(view));
			commands.SetConstants(1, &params, sizeof(params));
			SetAlbedo(commands, material, *black);
			setTexture(1, TextureType::Normal, *black);
			setTexture(2, TextureType::ARM, *black);
			setTexture(4, TextureType::Emissive, *white);   // so that a color alone is enough
		});
	}
	commands.End();
}

const ZNPipeline& ZNSceneDrawer::PipelineOf(const ZNShader& shader)
{
	PipelineDesc desc = shader.GetDesc();
	desc.target = TextureFormat::RGBA16F;
	desc.wireframe = ZNGraphicsContext::GetInstance().IsWireframe();
	std::unique_ptr<ZNPipeline>& known = forward[{ desc.shader, static_cast<int>(desc.blend), static_cast<int>(desc.depth), desc.hideBackFaces, desc.wireframe }];
	if (!known)
		known.reset(Platform::CreatePipeline(desc));
	return *known;
}

void ZNSceneDrawer::DrawSimply(ZNRenderCommands& commands, const ZNScene& scene, ZNCamera& camera, const std::function<bool(ZNGameObject&)>& isLeftOut)
{
	std::map<std::pair<const ZNMesh*, const ZNMaterial*>, std::vector<ZNMatrix4>> groups;
	for (ZNGameObject* object : scene.GetGameObjects())
		if (IsShown(*object) && !object->IsOnlyInMirrors() && !(isLeftOut && isLeftOut(*object)))
			groups[{ object->GetMesh(), object->GetMaterial() }].push_back(object->GetWorldMatrix());

	// The eye is that of this camera.
	ZNGraphicsContext& context = ZNGraphicsContext::GetInstance();
	ZNCamera* const before = context.GetCamera();
	context.SetCamera(&camera);
	const ForwardLight light = ForwardLight::Current(static_cast<float>(ZNDirectionalLight::kShadowMapSize));
	context.SetCamera(before);

	const ViewConstants view = { camera.ViewMatrix(), camera.ProjectionMatrix() };
	commands.SetPipeline(*seen);
	for (const auto& [look, worlds] : groups)
	{
		const ZNMaterial& material = *look.second;
		::Draw(commands, *look.first, worlds, 5, [&] {
			commands.SetConstants(0, &view, sizeof(view));
			commands.SetConstants(1, &material.GetParams(), sizeof(MaterialParams));
			commands.SetConstants(2, &light, sizeof(light));
			SetAlbedo(commands, material, *black);
			commands.SetTexture(3, *shadowMap);
			commands.SetTexture(4, imageLight->GetIrradiance());
		});
	}
}

void ZNSceneDrawer::DrawSurroundings(ZNRenderCommands& commands, const ZNScene& scene)
{
	ZNCubeTexture* const target = scene.GetEnvironment();
	if (scene.GetCubemapCaptures().empty() || !drawnSurroundings.insert(target).second)
		return;

	imageLight->Update(commands, nullptr);   // not the light of the scene before
	const ZNScene::CubemapCaptureEntry& capture = scene.GetCubemapCaptures().back();
	if (!surroundingsDepth)
		surroundingsDepth.reset(Platform::CreateRenderTexture(capture.resolution, capture.resolution, TextureFormat::Depth));
	else if (surroundingsDepth->GetWidth() != capture.resolution)
		surroundingsDepth->Resize(capture.resolution, capture.resolution);
	for (uint32 side = 0; side < 6; ++side)
	{
		sky->DrawSide(commands, scene.GetSkybox(), *target, side);
		commands.Begin(*target, side, *surroundingsDepth);
		DrawSimply(commands, scene, *capture.cams[side], [&](ZNGameObject& object) {
			return std::find(capture.excludeObjects.begin(), capture.excludeObjects.end(), &object) != capture.excludeObjects.end(); });
		commands.End();
	}
}

void ZNSceneDrawer::DrawOtherCameras(ZNRenderCommands& commands, const ZNScene& scene)
{
	for (const ZNScene::OffscreenCamEntry& other : scene.GetOffscreenCameras())
	{
		commands.Begin(*other.rt, true);
		DrawSimply(commands, scene, *other.cam, {});
		commands.End();
	}
}

void ZNSceneDrawer::DrawForward(ZNRenderCommands& commands, const ZNScene& scene, ZNCamera& camera, Seen& seen, ZNRenderTexture& target)
{
	// Water first: it reads what is behind it, and what is see-through can then be drawn over it.
	std::vector<const ZNGameObject*> waters, others;
	for (const ZNGameObject* object : scene.GetForwardGameObjects())
		if (IsShown(*object) && object->GetMaterial()->GetShader())
			(object->GetMaterial()->ReadsScene() ? waters : others).push_back(object);
	for (const ZNGameObject* mark : ZNGraphicsContext::GetInstance().GetMarks())
		if (IsShown(*mark) && mark->GetMaterial()->GetShader())
			others.push_back(mark);
	if (waters.empty() && others.empty())
		return;

	const ForwardLight light = ForwardLight::Current(static_cast<float>(ZNDirectionalLight::kShadowMapSize));
	const auto draw = [&](const ZNGameObject& object) {
		const TransformConstants transform = { object.GetWorldMatrix(), camera.ViewMatrix(), camera.ProjectionMatrix() };
		commands.SetConstants(0, &transform, sizeof(transform));
		const MaterialParams params = ParamsOf(*object.GetMaterial(), IsSelected(object));
		commands.SetConstants(1, &params, sizeof(params));
		commands.Draw(*object.GetMesh());
		ZNGameObject::RecordDrawCall(object.GetMesh()->GetIndexCount() / 3, object.GetMesh()->GetVertexCount());
	};

	if (!waters.empty())
		commands.Copy(target, *seen.sceneCopy);
	commands.Begin({ &target }, seen.depth.get());
	const ZNPipeline* current = nullptr;
	const auto use = [&](const ZNGameObject& object) {
		const ZNPipeline& needed = PipelineOf(*object.GetMaterial()->GetShader());
		if (current != &needed)
			commands.SetPipeline(needed);
		current = &needed;
	};
	for (const ZNGameObject* object : waters)
	{
		use(*object);
		commands.SetTexture(0, *seen.sceneCopy);
		commands.SetTexture(1, *seen.surfaces[WorldPosition]);
		commands.SetTexture(2, scene.GetSkybox() ? *scene.GetSkybox() : imageLight->GetPrefiltered());
		commands.SetTexture(4, imageLight->GetIrradiance());
		commands.SetConstants(2, &light, sizeof(light));
		draw(*object);
	}
	const ForwardLamps lamps = ForwardLamps::Current();
	for (const ZNGameObject* object : others)
	{
		use(*object);
		SetAlbedo(commands, *object->GetMaterial(), *black);
		commands.SetConstants(2, &light, sizeof(light));
		commands.SetConstants(3, &lamps, sizeof(lamps));
		draw(*object);
	}
	commands.End();
}
