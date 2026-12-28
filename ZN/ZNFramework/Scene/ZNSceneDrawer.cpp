#include "ZNSceneDrawer.h"
#include "ZNFramework.h"
#include "ZNFramework/Graphics/Effects/ZNImageLight.h"
#include "ZNFramework/Graphics/Effects/ZNLampShadows.h"
#include "ZNFramework/Graphics/Effects/ZNLighting.h"
#include "ZNFramework/Graphics/Effects/ZNOcclusion.h"
#include "ZNFramework/Graphics/Effects/ZNSky.h"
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
	constexpr uint32 kShadowMapSize = 2048;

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

	PipelineDesc SurfacePipeline(bool hideBackFaces)
	{
		PipelineDesc desc = { L"gbuffer_instanced.hlsli", kSurfaces[0].format, BlendMode::None, DepthMode::Write };
		for (size_t i = 1; i < std::size(kSurfaces); ++i)
			desc.moreTargets.push_back(kSurfaces[i].format);
		desc.hideBackFaces = hideBackFaces;
		return desc;
	}

	// These must match the shaders.
	struct ViewConstants      { ZNMatrix4 view, projection; };          // gbuffer_instanced.hlsli
	struct TransformConstants { ZNMatrix4 world, view, projection; };   // water.hlsli, volume.hlsli
	static_assert(sizeof(MaterialParams) == 64);

	bool IsShown(const ZNGameObject& object)
	{
		return object.IsVisible() && object.GetMesh() && object.GetMesh()->GetIndexCount() > 0 && object.GetMaterial();
	}

	void Draw(ZNRenderCommands& commands, const ZNMesh& mesh, const std::vector<ZNMatrix4>& worlds)
	{
		commands.SetBuffer(3, worlds.data(), sizeof(ZNMatrix4), static_cast<uint32>(worlds.size()));
		commands.Draw(mesh, static_cast<uint32>(worlds.size()));
		ZNGameObject::RecordDrawCall(static_cast<int>(mesh.GetIndexCount() / 3 * worlds.size()), static_cast<int>(mesh.GetVertexCount() * worlds.size()));
	}
}

ZNSceneDrawer::ZNSceneDrawer(uint32 width, uint32 height)
	: depth(Platform::CreateRenderTexture(width, height, TextureFormat::Depth))
	, shadowMap(Platform::CreateRenderTexture(kShadowMapSize, kShadowMapSize, TextureFormat::Depth))
	, sceneCopy(Platform::CreateRenderTexture(width, height, TextureFormat::RGBA16F, false))
	, casters(Platform::CreatePipeline({ L"shadow_depth_instanced.hlsli", TextureFormat::Depth, BlendMode::None, DepthMode::Write }))
	, solid(Platform::CreatePipeline(SurfacePipeline(false)))
	, solidFront(Platform::CreatePipeline(SurfacePipeline(true)))
	, water(Platform::CreatePipeline({ L"water.hlsli", TextureFormat::RGBA16F, BlendMode::None, DepthMode::Write }))
	, seeThrough(Platform::CreatePipeline({ L"volume.hlsli", TextureFormat::RGBA16F, BlendMode::Alpha, DepthMode::Read }))
	, black(Platform::CreateTexture())
	, white(Platform::CreateTexture())
	, lampShadows(std::make_unique<ZNLampShadows>())
	, imageLight(std::make_unique<ZNImageLight>())
	, occlusion(std::make_unique<ZNOcclusion>(width, height))
	, lighting(std::make_unique<ZNLighting>())
	, sky(std::make_unique<ZNSky>())
{
	black->InitSolidColor(0, 0, 0, 255);
	white->InitSolidColor(255, 255, 255, 255);
	for (const SurfaceInfo& info : kSurfaces)
	{
		surfaces.emplace_back(Platform::CreateRenderTexture(width, height, info.format, false));
		surfaces.back()->SetClearColor(info.clear[0], info.clear[1], info.clear[2], info.clear[3]);
	}
}

ZNSceneDrawer::~ZNSceneDrawer() = default;

ZNRenderTexture& ZNSceneDrawer::GetPositions() const { return *surfaces[WorldPosition]; }
ZNRenderTexture& ZNSceneDrawer::GetNormals() const { return *surfaces[Normal]; }
ZNRenderTexture& ZNSceneDrawer::GetBaseColors() const { return *surfaces[BaseColor]; }

void ZNSceneDrawer::Resize(uint32 width, uint32 height)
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
	imageLight->Update(commands, scene.GetEnvironment());
	DrawShadows(commands, scene);
	DrawSurfaces(commands, scene);
	occlusion->Draw(commands, GetPositions(), *surfaces[Normal], *shadowMap);
	const SurfaceTextures textures = { *surfaces[BaseColor], *surfaces[Normal], *surfaces[DepthCopy],
	                                   *surfaces[WorldPosition], *surfaces[Arm], *surfaces[Emissive] };
	lighting->Draw(commands, textures, occlusion->GetResult(), *imageLight, *lampShadows, target);
	sky->Draw(commands, *camera, *surfaces[DepthCopy], scene.GetSkybox(), target);
	DrawForward(commands, scene, target);
}

void ZNSceneDrawer::DrawShadows(ZNRenderCommands& commands, const ZNScene& scene)
{
	commands.Begin({}, shadowMap.get(), true);
	if (const ZNDirectionalLight* sun = scene.GetDirectionalLight())
		DrawCasters(commands, scene, sun->GetLightViewProjectionMatrix(), false);
	commands.End();

	const auto& lights = scene.GetPointLights();
	const bool any = std::any_of(lights.begin(), lights.end(), [](const ZNPointLight* light) {
		return light && light->GetCastShadow() && light->GetIntensity() > 0.0f; });
	if (any)
		scene.FindLampCasters();
	lampShadows->Update(commands, lights, {
		[&](const ZNPointLight& light) { return scene.GetLampShadowVersion(light); },
		[&](const ZNMatrix4& viewProjection) { return scene.GetLampShadowVersion(viewProjection); },
		[&](const ZNMatrix4& viewProjection) { DrawCasters(commands, scene, viewProjection, true); } });
}

void ZNSceneDrawer::DrawCasters(ZNRenderCommands& commands, const ZNScene& scene, const ZNMatrix4& viewProjection, bool ofLamp)
{
	commands.SetPipeline(*casters);
	const auto draw = [&](const ZNMesh& mesh, const std::vector<ZNMatrix4>& worlds) {
		commands.SetConstants(0, &viewProjection, sizeof(viewProjection));
		::Draw(commands, mesh, worlds);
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

void ZNSceneDrawer::DrawSurfaces(ZNRenderCommands& commands, const ZNScene& scene)
{
	// What looks the same is drawn together.
	std::map<std::pair<const ZNMesh*, const ZNMaterial*>, std::vector<ZNMatrix4>> groups;
	for (const ZNGameObject* object : scene.GetGameObjects())
		if (IsShown(*object))
			groups[{ object->GetMesh(), object->GetMaterial() }].push_back(object->GetWorldMatrix());

	ZNCamera& camera = *scene.GetCamera();
	const ViewConstants view = { camera.ViewMatrix(), camera.ProjectionMatrix() };
	std::vector<ZNRenderTexture*> targets;
	for (const auto& surface : surfaces)
		targets.push_back(surface.get());

	commands.Begin(targets, depth.get(), true);
	commands.SetPipeline(scene.HidesBackFaces() ? *solidFront : *solid);
	for (const auto& [look, worlds] : groups)
	{
		const ZNMaterial& material = *look.second;
		const auto setTexture = [&](uint32 slot, TextureType type, const ZNTexture& otherwise) {
			const ZNTexture* texture = material.GetTexture(type);
			commands.SetTexture(slot, texture ? *texture : otherwise);
		};
		commands.SetConstants(0, &view, sizeof(view));
		commands.SetConstants(1, &material.GetParams(), sizeof(MaterialParams));
		setTexture(0, TextureType::Albedo, *black);
		setTexture(1, TextureType::Normal, *black);
		setTexture(2, TextureType::ARM, *black);
		setTexture(4, TextureType::Emissive, *white);   // so that a color alone is enough
		::Draw(commands, *look.first, worlds);
	}
	commands.End();
}

void ZNSceneDrawer::DrawForward(ZNRenderCommands& commands, const ZNScene& scene, ZNRenderTexture& target)
{
	// Water first: it reads what is behind it, and what is see-through can then be drawn over it.
	std::vector<const ZNGameObject*> waters, others;
	for (const ZNGameObject* object : scene.GetForwardGameObjects())
		if (IsShown(*object))
			(object->GetMaterial()->ReadsScene() ? waters : others).push_back(object);
	if (waters.empty() && others.empty())
		return;

	ZNCamera& camera = *scene.GetCamera();
	const ForwardLight light = ForwardLight::Current(static_cast<float>(kShadowMapSize));
	const auto draw = [&](const ZNGameObject& object) {
		const TransformConstants transform = { object.GetWorldMatrix(), camera.ViewMatrix(), camera.ProjectionMatrix() };
		commands.SetConstants(0, &transform, sizeof(transform));
		commands.SetConstants(1, &object.GetMaterial()->GetParams(), sizeof(MaterialParams));
		commands.Draw(*object.GetMesh());
		ZNGameObject::RecordDrawCall(object.GetMesh()->GetIndexCount() / 3, object.GetMesh()->GetVertexCount());
	};

	if (!waters.empty())
		commands.Copy(target, *sceneCopy);
	commands.Begin({ &target }, depth.get());
	if (!waters.empty())
		commands.SetPipeline(*water);
	for (const ZNGameObject* object : waters)
	{
		commands.SetTexture(0, *sceneCopy);
		commands.SetTexture(1, GetPositions());
		commands.SetTexture(2, scene.GetSkybox() ? *scene.GetSkybox() : imageLight->GetPrefiltered());
		commands.SetTexture(4, imageLight->GetIrradiance());
		commands.SetConstants(2, &light, sizeof(light));
		draw(*object);
	}
	if (!others.empty())
		commands.SetPipeline(*seeThrough);
	for (const ZNGameObject* object : others)
		draw(*object);
	commands.End();
}
