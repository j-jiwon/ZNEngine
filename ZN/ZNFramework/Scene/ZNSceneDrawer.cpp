#include "ZNSceneDrawer.h"
#include "ZNFramework.h"
#include "ZNFramework/Graphics/ZNPipeline.h"
#include "ZNFramework/Graphics/ZNRenderCommands.h"
#include "ZNFramework/Graphics/ZNRenderTexture.h"
#include <map>
#include <utility>

using namespace ZNFramework;

namespace
{
	// These must match simple_scene.hlsli.
	struct ViewConstants
	{
		ZNMatrix4 viewProjection;
		ZNVector4 eye;            // w: 1 to write positions in place of light
		ZNVector4 sunDirection;   // w: light from everywhere
		ZNVector4 sunColor;       // w: how many lamps
	};
	struct MaterialConstants
	{
		ZNVector4 albedo;
		ZNVector4 emissive;
		float     roughness;
		float     metallic;
		float     padding[2];
	};
	struct Lamp
	{
		ZNVector4 position;       // w: how far its light goes
		ZNVector4 color;
		ZNVector4 fading;
	};
	static_assert(sizeof(ViewConstants) == 112 && sizeof(MaterialConstants) == 48 && sizeof(Lamp) == 48);

	ZNVector4 Extend(const ZNVector3& v, float w) { return ZNVector4(v.x, v.y, v.z, w); }
}

ZNSceneDrawer::ZNSceneDrawer()
	: solid(Platform::CreatePipeline({ L"simple_scene.hlsli", TextureFormat::RGBA16F, BlendMode::None, DepthMode::Write }))
	, seeThrough(Platform::CreatePipeline({ L"simple_scene.hlsli", TextureFormat::RGBA16F, BlendMode::Alpha, DepthMode::Read }))
	, white(Platform::CreateTexture())
{
	white->InitSolidColor(255, 255, 255, 255);
}

ZNSceneDrawer::~ZNSceneDrawer() = default;

void ZNSceneDrawer::Draw(ZNRenderCommands& commands, const ZNScene& scene, ZNRenderTexture& target)
{
	// In place of a sky: as bright as the light from all around suggests.
	const ZNDirectionalLight* sun = scene.GetDirectionalLight();
	const float around = sun ? sun->GetAmbientIntensity() : 0.0f;
	const float sky = 0.9f * around * around * around;
	target.SetClearColor(0.8f * sky, 0.9f * sky, sky);
	commands.Begin(target, true);
	Draw(commands, scene, false);
	commands.End();
}

void ZNSceneDrawer::DrawPositions(ZNRenderCommands& commands, const ZNScene& scene, ZNRenderTexture& target)
{
	target.SetClearColor(0.0f, 0.0f, 0.0f, 0.0f);   // nothing there
	commands.Begin(target, true);
	Draw(commands, scene, true);
	commands.End();
}

void ZNSceneDrawer::Draw(ZNRenderCommands& commands, const ZNScene& scene, bool positions)
{
	const ZNCamera* camera = scene.GetCamera();
	if (!camera)
		return;

	std::vector<Lamp> lamps;
	for (const ZNPointLight* light : scene.GetPointLights())
		if (light->IsEnabled() && light->GetIntensity() > 0.0f)
			lamps.push_back({ Extend(light->GetPosition(), light->GetRadius()), Extend(light->GetColor() * light->GetIntensity(), 0.0f),
			                  ZNVector4(light->GetConstantAttenuation(), light->GetLinearAttenuation(), light->GetQuadraticAttenuation(), 0.0f) });

	ViewConstants view = {};
	view.viewProjection = camera->ViewProjectionMatrix();
	view.eye = Extend(camera->GetPosition(), positions ? 1.0f : 0.0f);
	view.sunDirection = ZNVector4(0.0f, -1.0f, 0.0f, 0.3f);
	view.sunColor = ZNVector4(0.0f, 0.0f, 0.0f, static_cast<float>(lamps.size()));
	if (const ZNDirectionalLight* sun = scene.GetDirectionalLight())
	{
		view.sunDirection = Extend(sun->GetDirection(), sun->GetAmbientIntensity());
		view.sunColor = Extend(sun->GetColor() * sun->GetIntensity(), view.sunColor.w);
	}
	if (lamps.empty())
		lamps.emplace_back();   // a buffer cannot be empty

	const auto draw = [&](const ZNMesh& mesh, const ZNMaterial& material, const std::vector<ZNMatrix4>& worlds) {
		const MaterialParams& params = material.GetParams();
		const ZNTexture* albedo = params.useAlbedoTexture > 0.5f ? material.GetTexture(TextureType::Albedo) : nullptr;
		const ZNTexture* emissive = material.GetTexture(TextureType::Emissive);
		const MaterialConstants constants = { params.albedoColor, params.emissiveColor, params.roughness * params.roughnessScale, params.metallic * params.metallicScale };
		commands.SetConstants(0, &view, sizeof(view));
		commands.SetConstants(1, &constants, sizeof(constants));
		commands.SetTexture(0, albedo ? *albedo : *white);
		commands.SetTexture(1, emissive ? *emissive : *white);
		commands.SetBuffer(3, worlds.data(), sizeof(ZNMatrix4), static_cast<uint32>(worlds.size()));
		commands.SetBuffer(4, lamps.data(), sizeof(Lamp), static_cast<uint32>(lamps.size()));
		commands.Draw(mesh, static_cast<uint32>(worlds.size()));
		ZNGameObject::RecordDrawCall(static_cast<int>(mesh.GetIndexCount() / 3 * worlds.size()), static_cast<int>(mesh.GetVertexCount() * worlds.size()));
	};
	const auto shown = [](const ZNGameObject* object) {
		return object->IsVisible() && object->GetMesh() && object->GetMesh()->GetIndexCount() > 0 && object->GetMaterial();
	};

	// What looks the same is drawn together.
	std::map<std::pair<const ZNMesh*, const ZNMaterial*>, std::vector<ZNMatrix4>> groups;
	for (const ZNGameObject* object : scene.GetGameObjects())
		if (shown(object))
			groups[{ object->GetMesh(), object->GetMaterial() }].push_back(object->GetWorldMatrix());
	commands.SetPipeline(*solid);
	for (const auto& [look, worlds] : groups)
		draw(*look.first, *look.second, worlds);

	if (positions)
		return;
	commands.SetPipeline(*seeThrough);
	for (const ZNGameObject* object : scene.GetForwardGameObjects())
		if (shown(object))
			draw(*object->GetMesh(), *object->GetMaterial(), { object->GetWorldMatrix() });
}
