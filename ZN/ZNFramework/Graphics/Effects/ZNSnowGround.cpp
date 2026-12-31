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
	constexpr uint32 kSize = 2048;        // of the map. Must match snow_map.hlsli
	constexpr float  kStep = 0.00025f;    // m, falls at once
	constexpr int    kStepsAtOnce = 16;   // in a frame, when there is much to make up for
	constexpr int    kSlides = 3;         // per step
	constexpr uint32 kPressedSize = 2048; // of the map of footprints. Must match snow_map.hlsli
	constexpr float  kFills = 0.05f;      // m of new snow until about a third of a print is left
	constexpr int    kFineSize = 384;     // places of the map, near the eye. Must match snow_ground.hlsli
	constexpr size_t kShoes = 8;          // at once
	constexpr float  kNarrow = 0.17f;     // m, half as wide as what is too narrow to carry snow of its own

	// These must match snow_map.hlsli and what includes it.
	struct MapConstants    { float low[3], top, size[3], pile; };
	struct OpenConstants   { MapConstants map; int reach, how, stride, unused; };
	struct SettleConstants { MapConstants map; ZNMatrix4 fall; float falls, steepest, creep, seed; };
	struct ViewConstants   { ZNMatrix4 view, projection; };
	struct Shoe            { float place[2], ahead[2]; float left, depth, unused[2]; };
	struct PressConstants  { MapConstants map; float stays, evens; int shoes, unused; Shoe shoe[kShoes]; };
	struct GroundConstants { MapConstants map; int traces, fine, fineFirst[2]; };
	struct DustConstants   { MapConstants map; ZNMatrix4 fall; float eye[3], unused; };

	MapConstants MapOf(const Snowfall& snow)
	{
		const ZNVector3 low = snow.middle - snow.size * 0.5f;
		return { { low.x, low.y, low.z }, low.y + snow.size.y, { snow.size.x, snow.size.y, snow.size.z }, snow.pile };
	}
}

ZNSnowGround::ZNSnowGround()
	: open(Platform::CreatePipeline({ L"snow_open.hlsli", TextureFormat::R32F }))
	, settle(Platform::CreatePipeline({ L"snow_settle.hlsli", TextureFormat::R32F }))
	, press(Platform::CreatePipeline({ L"snow_press.hlsli", TextureFormat::R32F }))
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

	// Joints between stones close: the highest close by. Then what is narrow goes: the lowest within reach, and of
	// that the highest.
	const int joint = 4, narrow = static_cast<int>(kNarrow / snow.size.x * kSize);
	const int reach[] = { joint, joint + narrow, narrow };
	ZNRenderTexture* from = above.get();
	for (int pass = 0; pass < 3; ++pass)
	{
		ZNRenderTexture* to = pass % 2 ? spare.get() : ground.get();
		const OpenConstants constants = { MapOf(snow), reach[pass], pass, 2 };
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
		for (auto& map : pressed)
		{
			map.reset(Platform::CreateRenderTexture(kPressedSize, kPressedSize, TextureFormat::R32F, false));
			map->SetClearColor(0.0f, 0.0f, 0.0f, 0.0f);
		}
		settled = 1e9f;
	}
	LookDown(commands, snow, casters);
	const bool startsAgain = snow.pile < settled - 1e-6f;
	if (startsAgain)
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
			commands.SetTexture(3, *above);
			commands.Draw(3);
			commands.End();
			std::swap(deep[0], deep[1]);
		}
		settled += kStep;
		++steps;
	}
	Press(commands, snow, startsAgain);
}

void ZNSnowGround::Press(ZNRenderCommands& commands, const Snowfall& snow, bool startsAgain)
{
	if (startsAgain)
	{
		commands.Begin({ pressed[0].get() }, nullptr, true);
		commands.End();
		pressedAt = snow.pile;
		tracesUntil = -1.0f;
	}
	const float fell = snow.pile - pressedAt;
	const bool traces = snow.pile < tracesUntil;
	if (!traces)
		pressedAt = snow.pile;
	if (snow.steps.empty() && (!traces || fell < 0.0005f))
		return;

	PressConstants constants = { MapOf(snow) };
	if (traces)
	{
		constants.stays = std::exp(-fell / kFills);
		constants.evens = (std::min)(fell * 200.0f, 0.8f);
	}
	constants.shoes = static_cast<int>((std::min)(snow.steps.size(), kShoes));
	for (int i = 0; i < constants.shoes; ++i)
	{
		const Footstep& step = snow.steps[i];
		constants.shoe[i] = { { step.at.x, step.at.z }, { std::sin(step.yaw), std::cos(step.yaw) }, step.left ? 1.0f : -1.0f,
			(std::min)(0.35f * snow.pile, 0.05f) * step.weight };
	}
	commands.Begin({ pressed[1].get() }, nullptr);
	commands.SetPipeline(*press);
	commands.SetConstants(0, &constants, sizeof(constants));
	commands.SetTexture(0, *pressed[0]);
	commands.Draw(3);
	commands.End();
	std::swap(pressed[0], pressed[1]);
	pressedAt = snow.pile;
	if (constants.shoes > 0)
		tracesUntil = snow.pile + 6.0f * kFills;
}

void ZNSnowGround::Draw(ZNRenderCommands& commands, const Snowfall& snow, const ZNSnowfall& falling, const ZNCamera& camera,
                        const SurfaceTextures& surfaces, ZNRenderTexture& sceneDepth, const ZNVector3* nearest)
{
	const ZNVector3 eyeAt = camera.GetPosition();
	const DustConstants thin = { MapOf(snow), falling.GetFall(), { eyeAt.x, eyeAt.y, eyeAt.z } };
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
	GroundConstants constants = { thin.map, snow.pile < tracesUntil };
	const auto start = [](float part) { return std::clamp(static_cast<int>(part * kSize) - kFineSize / 2, 0, static_cast<int>(kSize) - kFineSize) / 4 * 4; };
	// Where the eye looks at the ground, if that is near.
	const ZNVector3 ahead = camera.GetForward();
	const float far = ahead.y < -0.05f ? (std::min)((eyeAt.y - thin.map.low[1]) / -ahead.y, 2.5f) : 2.5f;
	const ZNVector3 seen = nearest ? *nearest : eyeAt + ahead * far;
	constants.fineFirst[0] = start((seen.x - thin.map.low[0]) / snow.size.x);
	constants.fineFirst[1] = start(1.0f - (seen.z - thin.map.low[2]) / snow.size.z);
	for (constants.fine = 0; constants.fine <= 1; ++constants.fine)
	{
		commands.SetConstants(0, &constants, sizeof(constants));
		commands.SetConstants(1, &eye, sizeof(eye));
		commands.SetTexture(0, *deep[0]);
		commands.SetTexture(1, *ground);
		commands.SetTexture(2, *pressed[0]);
		commands.Draw(constants.fine ? 6 * kFineSize * kFineSize : 6 * (kSize / 4) * (kSize / 4));
	}
	commands.End();
}
