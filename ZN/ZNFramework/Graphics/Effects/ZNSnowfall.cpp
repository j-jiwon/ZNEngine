#include "ZNSnowfall.h"
#include "ZNImageLight.h"
#include "ZNFramework.h"
#include "ZNFramework/Graphics/Platform/GraphicsAPI.h"
#include "ZNFramework/Graphics/Snowfall.h"
#include "ZNFramework/Graphics/ZNCubeTexture.h"
#include "ZNFramework/Graphics/ZNPipeline.h"
#include "ZNFramework/Graphics/ZNRenderCommands.h"
#include "ZNFramework/Graphics/ZNRenderTexture.h"
#include <cmath>
#include <cstring>

using namespace ZNFramework;

namespace
{
	constexpr uint32 kCoverSize = 1024;

	// These must match snow.hlsli.
	struct SnowConstants
	{
		ZNMatrix4 viewProjection, fall;
		float eye[3];    int   spots;
		float right[3];  float pixel;
		float up[3];     float time;
		float middle[3]; float haze;
		float size[3];   float ambient;
		float drift[3];  float padding;
		float sunDirection[3], sunIntensity;
		float sunColor[3], padding2;
	};
	static_assert(sizeof(SnowConstants) == 256);
	struct HazeConstants { float forward[3], halfWidth, halfHeight, padding[3], glass[4]; };

	void Set(float (&to)[3], const ZNVector3& from) { to[0] = from.x; to[1] = from.y; to[2] = from.z; }
	// 0 up to `length`.
	float Wrap(float value, float length) { return length > 0.0f ? value - length * std::floor(value / length) : 0.0f; }
}

void Snowfall::Advance(float seconds, const ZNVector3& gust)
{
	// Flakes fall at n / 16 of the speed, and swing a whole number of times in 64 s: see snowfall.hlsli.
	drift += (velocity + gust) * seconds;
	drift = ZNVector3(Wrap(drift.x, size.x), Wrap(drift.y, 16.0f * size.y), Wrap(drift.z, size.z));
	time = Wrap(time + seconds, 64.0f);
}

ZNSnowfall::ZNSnowfall()
	: flakes(Platform::CreatePipeline({ L"snowfall.hlsli", TextureFormat::RGBA16F, BlendMode::Alpha, DepthMode::Read }))
	, haze(Platform::CreatePipeline({ L"snow_haze.hlsli", TextureFormat::RGBA16F }))
	, blur(Platform::CreatePipeline({ L"snow_haze_blur.hlsli", TextureFormat::RGBA16F, BlendMode::Add }))
{}

ZNSnowfall::~ZNSnowfall() = default;

void ZNSnowfall::Update(ZNRenderCommands& commands, const Snowfall& snow, const ZNSpotShadows::Casters& casters)
{
	if (!cover)
		cover.reset(Platform::CreateRenderTexture(kCoverSize, kCoverSize, TextureFormat::Depth));
	const float     reach = 0.5f * snow.size.Length();
	const ZNVector3 way = ZNVector3(snow.velocity).Normalize();
	ZNCamera above;
	above.SetOrthographic(2.0f * reach, 2.0f * reach, 0.0f, 2.0f * reach);
	above.SetView(snow.middle - way * reach, snow.middle, ZNVector3(0.0f, 0.0f, 1.0f));
	const ZNMatrix4 view = above.ViewProjectionMatrix();
	const uint64 version = casters.in(view);
	if (filled && version == in && std::memcmp(&view, &fall, sizeof(view)) == 0)
		return;
	commands.Begin({}, cover.get(), true);
	casters.draw(view);
	commands.End();
	fall = view;
	in = version;
	filled = true;
}

void ZNSnowfall::Draw(ZNRenderCommands& commands, const Snowfall& snow, const ZNCamera& camera, ZNRenderTexture& worldPosition,
                      const ZNSpotShadows& spots, const ZNImageLight& around, ZNRenderTexture& depth, ZNRenderTexture& target,
                      const ZNVector3* onGlass, const ZNVector3* normal)
{
	const float half = std::tan(0.5f * camera.GetFieldOfView());
	SnowConstants constants = {};
	constants.viewProjection = camera.ViewProjectionMatrix();
	constants.fall = fall;
	Set(constants.eye, camera.GetPosition());
	Set(constants.right, camera.GetRight());
	Set(constants.up, camera.GetUp());
	Set(constants.middle, snow.middle);
	Set(constants.size, snow.size);
	Set(constants.drift, snow.drift);
	constants.pixel = 2.0f * half / target.GetHeight();
	constants.time = snow.time;
	constants.haze = snow.haze;
	if (const ZNDirectionalLight* sun = ZNGraphicsContext::GetInstance().GetDirectionalLight())
	{
		Set(constants.sunDirection, sun->GetDirection());
		Set(constants.sunColor, sun->GetColor());
		constants.sunIntensity = sun->GetIntensity();
		constants.ambient = sun->GetAmbientIntensity();
	}
	const std::vector<ZNSpotShadows::Row> lights = spots.ListLights(constants.spots);
	const auto set = [&] {
		commands.SetConstants(0, &constants, sizeof(constants));
		commands.SetBuffer(5, lights.data(), sizeof(ZNSpotShadows::Row), static_cast<uint32>(lights.size()));
		commands.SetTexture(6, spots.GetTexture());
	};

	if (snow.haze > 0.0f && constants.spots > 0)
	{
		HazeConstants view = {};
		Set(view.forward, camera.GetForward());
		view.halfWidth = half * target.GetWidth() / target.GetHeight();
		view.halfHeight = half;
		if (onGlass && normal)
		{
			view.glass[0] = normal->x;
			view.glass[1] = normal->y;
			view.glass[2] = normal->z;
			view.glass[3] = -ZNVector3::Dot(*normal, *onGlass);
		}
		const uint32 width = (target.GetWidth() + 1) / 2, height = (target.GetHeight() + 1) / 2;
		if (!thin)
			thin.reset(Platform::CreateRenderTexture(width, height, TextureFormat::RGBA16F, false));
		else if (thin->GetWidth() != width || thin->GetHeight() != height)
			thin->Resize(width, height);
		commands.Begin({ thin.get() }, nullptr);
		commands.SetPipeline(*haze);
		set();
		commands.SetConstants(1, &view, sizeof(view));
		commands.SetTexture(7, worldPosition);
		commands.Draw(3);
		commands.End();

		commands.Begin({ &target }, nullptr);
		commands.SetPipeline(*blur);
		commands.SetConstants(0, &constants, sizeof(constants));
		commands.SetConstants(1, &view, sizeof(view));
		commands.SetTexture(7, worldPosition);
		commands.SetTexture(9, *thin);
		commands.Draw(3);
		commands.End();
	}

	commands.Begin({ &target }, &depth);
	commands.SetPipeline(*flakes);
	set();
	commands.SetTexture(7, *cover);
	commands.SetTexture(8, around.GetIrradiance());
	commands.Draw(6 * snow.flakes);
	commands.End();
}
