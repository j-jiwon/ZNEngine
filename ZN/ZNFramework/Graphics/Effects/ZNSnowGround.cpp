#include "ZNSnowGround.h"
#include "ZNLighting.h"
#include "ZNSnowfall.h"
#include "ZNFramework.h"
#include "ZNFramework/Graphics/Platform/GraphicsAPI.h"
#include "ZNFramework/Graphics/Snowfall.h"
#include "ZNFramework/Graphics/ZNPipeline.h"
#include "ZNFramework/Graphics/ZNRenderCommands.h"
#include "ZNFramework/Graphics/ZNRenderTexture.h"
#include <algorithm>
#include <cmath>
#include <cstring>

using namespace ZNFramework;

namespace
{
	constexpr uint32 kSize = 1024;        // of the map. Must match snow_map.hlsli
	constexpr float  kStep = 0.00025f;    // m, falls at once
	constexpr int    kStepsAtOnce = 40;   // in a frame, when there is much to make up for
	constexpr int    kSlides = 3;         // per step
	constexpr float  kNarrow = 0.17f;     // m, half as wide as what is too narrow to carry snow of its own

	// These must match snow_map.hlsli and what includes it.
	struct MapConstants    { float low[3], top, size[3], pile; };
	struct OpenConstants   { MapConstants map; int reach, how, unused[2]; };
	struct SettleConstants { MapConstants map; ZNMatrix4 fall; float falls, steepest, creep, seed; };
	struct ViewConstants   { ZNMatrix4 view, projection; };
	struct DustConstants   { MapConstants map; ZNMatrix4 fall; };

	MapConstants MapOf(const Snowfall& snow)
	{
		const ZNVector3 low = snow.middle - snow.size * 0.5f;
		return { { low.x, low.y, low.z }, low.y + snow.size.y, { snow.size.x, snow.size.y, snow.size.z }, snow.pile };
	}
}

ZNSnowGround::ZNSnowGround()
	: open(Platform::CreatePipeline({ L"snow_open.hlsli", TextureFormat::R32F }))
	, settle(Platform::CreatePipeline({ L"snow_settle.hlsli", TextureFormat::R32F }))
{
	// Color, and how rough it is.
	dust.reset(Platform::CreatePipeline({ L"snow_dust.hlsli", TextureFormat::RGBA8, BlendMode::Alpha, DepthMode::None, { TextureFormat::RGBA8 } }));
	surface.reset(Platform::CreatePipeline({ L"snow_ground.hlsli", TextureFormat::RGBA8, BlendMode::None, DepthMode::Write,
		{ TextureFormat::RGBA16F, TextureFormat::R32F, TextureFormat::RGBA16F, TextureFormat::RGBA8, TextureFormat::RG11B10F } }));
}

ZNSnowGround::~ZNSnowGround() = default;

void ZNSnowGround::LookDown(ZNRenderCommands& commands, const Snowfall& snow, const ZNSpotShadows::Casters& casters)
{
	const ZNVector3 top = snow.middle + ZNVector3(0.0f, 0.5f * snow.size.y, 0.0f);
	ZNCamera down;
	down.SetOrthographic(snow.size.x, snow.size.z, 0.0f, snow.size.y);
	down.SetView(top, snow.middle, ZNVector3(0.0f, 0.0f, 1.0f));
	const ZNMatrix4 now = down.ViewProjectionMatrix();
	const uint64 version = casters.in(now);
	if (filled && version == in && std::memcmp(&view, &now, sizeof(now)) == 0)
		return;
	view = now;
	in = version;
	filled = true;

	commands.Begin({}, above.get(), true);
	casters.draw(now);
	commands.End();

	// What is narrow goes: the lowest within reach, and of that the highest.
	const int reach = static_cast<int>(kNarrow / snow.size.x * kSize);
	ZNRenderTexture* from = above.get();
	for (int pass = 0; pass < 2; ++pass)
	{
		ZNRenderTexture* to = pass % 2 ? ground.get() : spare.get();
		const OpenConstants constants = { MapOf(snow), reach, pass };
		commands.Begin({ to }, nullptr);
		commands.SetPipeline(*open);
		commands.SetConstants(0, &constants, sizeof(constants));
		commands.SetTexture(0, *from);
		commands.Draw(3);
		commands.End();
		from = to;
	}
}

void ZNSnowGround::Update(ZNRenderCommands& commands, const Snowfall& snow, const ZNSnowfall& falling, const ZNSpotShadows::Casters& casters)
{
	if (!above)
	{
		above.reset(Platform::CreateRenderTexture(kSize, kSize, TextureFormat::Depth));
		for (auto* map : { &ground, &spare, &deep[0], &deep[1] })
		{
			map->reset(Platform::CreateRenderTexture(kSize, kSize, TextureFormat::R32F, false));
			(*map)->SetClearColor(0.0f, 0.0f, 0.0f, 0.0f);
		}
		settled = 1e9f;
	}
	LookDown(commands, snow, casters);
	if (snow.pile < settled - 1e-6f)
	{
		commands.Begin({ deep[0].get() }, nullptr, true);
		commands.End();
		settled = 0.0f;
	}

	SettleConstants constants = { MapOf(snow), falling.GetFall() };
	const float cell = snow.size.x / kSize;
	constants.steepest = 0.84f * cell;                              // 40 degrees
	constants.creep = 0.018f * kStep / (cell * cell) / kSlides;     // small bumps vanish as it gets deeper
	for (int step = 0; step < kStepsAtOnce && settled + kStep <= snow.pile; ++step)
	{
		for (int slide = 0; slide < kSlides; ++slide)
		{
			constants.falls = slide == 0 ? kStep : 0.0f;
			constants.seed = static_cast<float>(steps % 1024);
			commands.Begin({ deep[1].get() }, nullptr);
			commands.SetPipeline(*settle);
			commands.SetConstants(0, &constants, sizeof(constants));
			commands.SetTexture(0, *deep[0]);
			commands.SetTexture(1, *ground);
			commands.SetTexture(2, falling.GetCover());
			commands.Draw(3);
			commands.End();
			std::swap(deep[0], deep[1]);
		}
		settled += kStep;
		++steps;
	}
}

void ZNSnowGround::Draw(ZNRenderCommands& commands, const Snowfall& snow, const ZNSnowfall& falling, const ZNCamera& camera,
                        const SurfaceTextures& surfaces, ZNRenderTexture& sceneDepth)
{
	const DustConstants thin = { MapOf(snow), falling.GetFall() };
	commands.Begin({ &surfaces.baseColor, &surfaces.arm }, nullptr);
	commands.SetPipeline(*dust);
	commands.SetConstants(0, &thin, sizeof(thin));
	commands.SetTexture(0, surfaces.worldPosition);
	commands.SetTexture(1, surfaces.normal);
	commands.SetTexture(2, falling.GetCover());
	commands.Draw(3);
	commands.End();

	const ViewConstants eye = { camera.ViewMatrix(), camera.ProjectionMatrix() };
	commands.Begin({ &surfaces.baseColor, &surfaces.normal, &surfaces.depth, &surfaces.worldPosition, &surfaces.arm, &surfaces.emissive }, &sceneDepth);
	commands.SetPipeline(*surface);
	commands.SetConstants(0, &thin.map, sizeof(thin.map));
	commands.SetConstants(1, &eye, sizeof(eye));
	commands.SetTexture(0, *deep[0]);
	commands.SetTexture(1, *ground);
	commands.Draw(6 * (kSize / 2) * (kSize / 2));
	commands.End();
}
