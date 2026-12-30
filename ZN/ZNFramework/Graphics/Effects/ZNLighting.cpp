#include "ZNLighting.h"
#include "ZNImageLight.h"
#include "ZNLampShadows.h"
#include "ZNSpotShadows.h"
#include "ZNFramework.h"
#include "ZNFramework/Graphics/Platform/GraphicsAPI.h"
#include "ZNFramework/Graphics/ZNCubeTexture.h"
#include "ZNFramework/Graphics/ZNPipeline.h"
#include "ZNFramework/Graphics/ZNRenderCommands.h"
#include "ZNFramework/Graphics/ZNRenderTexture.h"
#include <cmath>
#include <vector>

using namespace ZNFramework;

namespace
{
	constexpr size_t kSpots = 8, kPoints = 16;
	constexpr int    kDiscos = 4;

	// These must match deferred_lighting.hlsli.
	struct Spot  { float position[3], intensity, direction[3], inner, color[3], outer, attenuation[3], shadow, right[3], spread, up[3], range; };
	struct Point { float position[3], intensity, color[3], radius, attenuation[3], shadow; };
	struct Disco { float center[3], facets, rotation[3], brightness; };
	struct LightingConstants
	{
		float sunDirection[3], sunIntensity;
		float sunColor[3], ambient;
		float eye[3];
		int   spots;
		int   unlit, points, discos, padding;
		Disco disco[kDiscos];
	};
	static_assert(sizeof(LightingConstants) <= 256);

	void Set(float (&to)[3], const ZNVector3& from) { to[0] = from.x; to[1] = from.y; to[2] = from.z; }
	float CosDegrees(float angle) { return cos(angle * 3.14159f / 180.0f); }
}

ZNLighting::ZNLighting() : pipeline(Platform::CreatePipeline({ L"deferred_lighting.hlsli", TextureFormat::RGBA16F })) {}
ZNLighting::~ZNLighting() = default;

void ZNLighting::Draw(ZNRenderCommands& commands, const SurfaceTextures& surface, ZNRenderTexture& occlusion,
                      const ZNImageLight& around, const ZNLampShadows& lampShadows, const ZNSpotShadows& spotShadows,
                      ZNRenderTexture& target, bool lit)
{
	const ZNGraphicsContext& context = ZNGraphicsContext::GetInstance();
	LightingConstants constants = {};
	constants.unlit = lit ? 0 : 1;
	if (ZNCamera* camera = context.GetCamera())
		Set(constants.eye, camera->GetPosition());
	if (const ZNDirectionalLight* sun = context.GetDirectionalLight())
	{
		Set(constants.sunDirection, sun->GetDirection());
		Set(constants.sunColor, sun->GetColor());
		constants.sunIntensity = sun->GetIntensity();
		constants.ambient = sun->GetAmbientIntensity();
	}

	std::vector<Spot> spots;
	for (const ZNLight* light : context.GetSpotLights())
	{
		if (!light || light->GetType() != LightType::Spot || spots.size() == kSpots)
			continue;
		const ZNSpotLight& from = static_cast<const ZNSpotLight&>(*light);
		Spot& spot = spots.emplace_back();
		Set(spot.position, from.GetPosition());
		Set(spot.direction, from.GetDirection());
		Set(spot.color, from.GetColor());
		spot.intensity = from.GetIntensity();
		spot.inner = CosDegrees(from.GetInnerCutoffAngle());
		spot.outer = CosDegrees(from.GetOuterCutoffAngle());
		spot.attenuation[0] = from.GetConstantAttenuation();
		spot.attenuation[1] = from.GetLinearAttenuation();
		spot.attenuation[2] = from.GetQuadraticAttenuation();
		spot.shadow = static_cast<float>(spotShadows.SlotOf(&from));
		const ZNSpotShadows::View view(from);
		if (spot.shadow >= 0.0f)
			Set(spot.direction, view.forward);
		Set(spot.right, view.right);
		Set(spot.up, view.up);
		spot.spread = view.spread;
		spot.range = view.range;
	}

	std::vector<Point> points;
	for (const ZNPointLight* light : context.GetPointLights())
	{
		if (!light || light->GetIntensity() <= 0.0f || points.size() == kPoints)
			continue;
		const int shadow = lampShadows.SlotOf(light);
		if (shadow == ZNLampShadows::NotYet)   // for a frame or two
			continue;
		Point& point = points.emplace_back();
		Set(point.position, light->GetPosition());
		Set(point.color, light->GetColor());
		point.intensity = light->GetIntensity();
		point.radius = light->GetRadius();
		point.attenuation[0] = light->GetConstantAttenuation();
		point.attenuation[1] = light->GetLinearAttenuation();
		point.attenuation[2] = light->GetQuadraticAttenuation();
		point.shadow = static_cast<float>(shadow);
	}
	for (const DiscoSource& source : context.GetDiscoSources())
	{
		if (constants.discos == kDiscos)
			break;
		Disco& disco = constants.disco[constants.discos++];
		Set(disco.center, source.center);
		Set(disco.rotation, source.rotationDeg);
		disco.facets = source.facetGridN;
		disco.brightness = source.brightness;
	}
	constants.spots = static_cast<int>(spots.size());
	constants.points = static_cast<int>(points.size());
	spots.resize((std::max<size_t>)(spots.size(), 1));   // a buffer cannot be empty
	points.resize((std::max<size_t>)(points.size(), 1));

	commands.Begin({ &target }, nullptr);
	commands.SetPipeline(*pipeline);
	commands.SetTexture(0, surface.baseColor);
	commands.SetTexture(1, surface.normal);
	commands.SetTexture(2, surface.worldPosition);
	commands.SetTexture(3, surface.arm);
	commands.SetTexture(4, surface.emissive);
	commands.SetTexture(5, occlusion);
	commands.SetTexture(6, around.GetIrradiance());
	commands.SetTexture(7, around.GetPrefiltered());
	commands.SetTexture(8, around.GetTable());
	commands.SetTexture(9, lampShadows.GetTexture());
	commands.SetTexture(10, lampShadows.GetTexture());
	commands.SetBuffer(11, spots.data(), sizeof(Spot), static_cast<uint32>(spots.size()));
	commands.SetBuffer(12, points.data(), sizeof(Point), static_cast<uint32>(points.size()));
	commands.SetTexture(13, spotShadows.GetTexture());
	commands.SetTexture(14, spotShadows.GetTexture());
	commands.SetConstants(0, &constants, sizeof(constants));
	commands.Draw(3);
	commands.End();
}
