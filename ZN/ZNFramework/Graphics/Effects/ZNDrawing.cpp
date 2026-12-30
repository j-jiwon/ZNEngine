#include "ZNDrawing.h"
#include "ZNLighting.h"
#include "ZNFramework.h"
#include "ZNFramework/Graphics/ZNPipeline.h"
#include "ZNFramework/Graphics/ZNRenderCommands.h"
#include "ZNFramework/Graphics/ZNRenderTexture.h"
#include "ZNFramework/Graphics/ZNTexture.h"
#include "ZNFramework/Graphics/Platform/GraphicsAPI.h"
#include <algorithm>
#include <cmath>
#include <vector>

using namespace ZNFramework;

namespace
{
	// These must match drawing_common.hlsli, drawing_echo.hlsli and drawing_words.hlsli.
	struct DrawingConstants
	{
		float cameraPosition[3], cameraStyle;
		float cameraRight[3],    doorCount;
		float cameraUp[3],       time;
		float cameraForward[3],  padding;
		float halfView[2],       size[2];
		float feet[3],           rush;
		float going[3],          padding2;
	};
	static_assert(sizeof(DrawingConstants) == 112);
	struct EchoConstants { float at[3], age, turn[2], color, padding; };
	struct Word { float at[3], size, sound, tilt, age, lasts; };
	// These must match drawing_weather.hlsli, drawing_cloud.hlsli, drawing_drops.hlsli and drawing_bolt.hlsli.
	struct WeatherConstants
	{
		float cloud[3],    size;
		float velocity[3], there;
		float feet[3],     seconds;
		float toSun[3],    spots;
		float rain,        snow, depthRow[2];
		float storm,       sun, rainbow, flash;
		float strike[3],   strikeNumber;
		float onBody,      padding[3];
	};
	struct Spot { float at[4], wet, white, padding[2]; };
	constexpr float  kBoltLasts = 0.30f;   // s
	constexpr uint32 kDrops = 520 + 300;   // rain and snow
	struct Door { float middle[3], halfWidth, across[3], halfHeight, before, beyond, padding[2]; };

	void Put(float (&to)[3], const ZNVector3& from) { to[0] = from.x; to[1] = from.y; to[2] = from.z; }
}

ZNDrawing::ZNDrawing()
	: pipeline(Platform::CreatePipeline({ L"drawing.hlsli", TextureFormat::RGBA8 }))
	, echo(Platform::CreatePipeline({ L"drawing_echo.hlsli", TextureFormat::RGBA8 }))
	, words(Platform::CreatePipeline({ L"drawing_words.hlsli", TextureFormat::RGBA8 }))
	, solidCloud(Platform::CreatePipeline({ L"drawing_cloud_solid.hlsli", TextureFormat::RGBA8, BlendMode::None, DepthMode::None,
	                                        { TextureFormat::RGBA8, TextureFormat::RGBA16F, TextureFormat::RGBA16F } }))
	, cloud(Platform::CreatePipeline({ L"drawing_cloud.hlsli", TextureFormat::RGBA8, BlendMode::Alpha }))
	, drops(Platform::CreatePipeline({ L"drawing_drops.hlsli", TextureFormat::RGBA8, BlendMode::Alpha }))
	, bolt(Platform::CreatePipeline({ L"drawing_bolt.hlsli", TextureFormat::RGBA8, BlendMode::Alpha }))
{
}
ZNDrawing::~ZNDrawing() = default;

bool ZNDrawing::IsNeeded()
{
	const ZNGraphicsContext& context = ZNGraphicsContext::GetInstance();
	return context.GetCamera() && !context.GetStyleDoors().doors.empty();
}

void ZNDrawing::Draw(ZNRenderCommands& commands, ZNRenderTexture& picture, const SurfaceTextures& surfaces, ZNRenderTexture& target)
{
	const ZNGraphicsContext& context = ZNGraphicsContext::GetInstance();
	const StyleDoors& style = context.GetStyleDoors();
	const ZNCamera& camera = *context.GetCamera();

	// The nearest first: the way to a pixel leads through them in this order.
	std::vector<StyleDoor> sorted = style.doors;
	const ZNVector3 eye = camera.GetPosition();
	std::sort(sorted.begin(), sorted.end(), [&](const StyleDoor& a, const StyleDoor& b) { return (a.middle - eye).LengthSq() < (b.middle - eye).LengthSq(); });
	std::vector<Door> doors;
	for (const StyleDoor& from : sorted)
	{
		Door& door = doors.emplace_back();
		Put(door.middle, from.middle);
		Put(door.across, from.across);
		door.halfWidth = from.halfWidth;
		door.halfHeight = from.halfHeight;
		door.before = static_cast<float>(from.before);
		door.beyond = static_cast<float>(from.beyond);
	}

	DrawingConstants constants = {};
	Put(constants.cameraPosition, camera.GetPosition());
	Put(constants.cameraRight, camera.GetRight());
	Put(constants.cameraUp, camera.GetUp());
	Put(constants.cameraForward, camera.GetForward());
	constants.cameraStyle = static_cast<float>(style.camera);
	constants.doorCount = static_cast<float>(doors.size());
	constants.time = context.GetWaterTime();
	const ZNMatrix4 projection = camera.ProjectionMatrix();
	constants.halfView[0] = 1.0f / projection.value[0];
	constants.halfView[1] = 1.0f / projection.value[5];
	constants.size[0] = static_cast<float>(target.GetWidth());
	constants.size[1] = static_cast<float>(target.GetHeight());

	const DrawingMarks& marks = context.GetDrawingMarks();
	Put(constants.feet, marks.feet);
	Put(constants.going, marks.way);
	constants.rush = marks.rush;

	const LittleWeather& weather = context.GetLittleWeather();
	WeatherConstants weatherConstants = {};
	Put(weatherConstants.cloud, weather.cloud);
	Put(weatherConstants.velocity, weather.velocity);
	Put(weatherConstants.feet, weather.feet);
	weatherConstants.size = weather.size;
	weatherConstants.there = weather.there;
	weatherConstants.seconds = weather.seconds;
	weatherConstants.rain = weather.rain;
	weatherConstants.snow = weather.snow;
	weatherConstants.storm = weather.storm;
	weatherConstants.sun = weather.sun;
	weatherConstants.rainbow = weather.rainbow;
	weatherConstants.flash = weather.flash;
	weatherConstants.onBody = weather.onBody;
	Put(weatherConstants.strike, weather.strike);
	weatherConstants.strikeNumber = static_cast<float>(weather.strikes % 100);
	ZNVector3 toSun(0.0f, 1.0f, 0.0f);
	if (const ZNDirectionalLight* sun = context.GetDirectionalLight())
		toSun = (sun->GetDirection() * -1.0f).Normalize();
	Put(weatherConstants.toSun, toSun);
	weatherConstants.depthRow[0] = projection.value[10];
	weatherConstants.depthRow[1] = projection.value[14];

	const auto prepare = [&](const ZNPipeline& with) {
		commands.SetPipeline(with);
		commands.SetTexture(0, picture);
		commands.SetTexture(1, surfaces.baseColor);
		commands.SetTexture(2, surfaces.normal);
		commands.SetTexture(3, surfaces.worldPosition);
		commands.SetBuffer(4, doors.data(), sizeof(Door), static_cast<uint32>(doors.size()));
		commands.SetConstants(0, &constants, sizeof(constants));
	};
	const bool above = weather.there > 0.0f || weather.sun > 0.0f || weather.rainbow > 0.0f;
	if (above)
	{
		commands.Begin({ &picture, &surfaces.baseColor, &surfaces.normal, &surfaces.worldPosition }, nullptr);
		commands.SetPipeline(*solidCloud);
		commands.SetTexture(6, surfaces.depth);
		commands.SetBuffer(4, doors.data(), sizeof(Door), static_cast<uint32>(doors.size()));
		commands.SetConstants(0, &constants, sizeof(constants));
		commands.SetConstants(1, &weatherConstants, sizeof(weatherConstants));
		commands.Draw(3);
		commands.End();
	}
	commands.Begin(target);
	prepare(*pipeline);
	commands.Draw(3);
	for (const DrawingMarks::Echo& from : marks.echoes)
	{
		EchoConstants own = {};
		Put(own.at, from.at);
		own.age = from.age;
		own.turn[0] = std::sin(from.heading);
		own.turn[1] = std::cos(from.heading);
		own.color = static_cast<float>(from.color);
		prepare(*echo);
		commands.SetConstants(1, &own, sizeof(own));
		commands.Draw(*from.mesh);
	}
	if (above || weather.onBody > 0.0f || !weather.spots.empty())
	{
		std::vector<Spot> spots;
		for (const LittleWeather::Spot& from : weather.spots)
			spots.push_back({ { from.at.x, from.at.y, from.at.z }, from.wet, from.white });
		weatherConstants.spots = static_cast<float>(spots.size());
		if (spots.empty())
			spots.emplace_back();   // a buffer is never empty
		prepare(*cloud);
		commands.SetConstants(1, &weatherConstants, sizeof(weatherConstants));
		commands.SetBuffer(5, spots.data(), sizeof(Spot), static_cast<uint32>(spots.size()));
		commands.Draw(3);

		if (weather.there > 0.0f && weather.rain + weather.snow > 0.0f && weather.trail.size() == LittleWeather::kTrail)
		{
			std::vector<ZNVector4> trail;
			for (const ZNVector3& from : weather.trail)
				trail.emplace_back(from.x, from.y, from.z, 0.0f);
			prepare(*drops);
			commands.SetConstants(1, &weatherConstants, sizeof(weatherConstants));
			commands.SetBuffer(5, trail.data(), sizeof(ZNVector4), static_cast<uint32>(trail.size()));
			commands.Draw(6 * kDrops);
		}
		if (weather.there > 0.0f && weather.sinceStrike < kBoltLasts)
		{
			prepare(*bolt);
			commands.SetConstants(1, &weatherConstants, sizeof(weatherConstants));
			commands.Draw(6);
		}
	}
	if (!marks.words.empty())
	{
		std::vector<Word> all;
		for (const DrawingMarks::Word& from : marks.words)
		{
			Word& word = all.emplace_back();
			Put(word.at, from.at);
			word.size = from.size;
			word.sound = static_cast<float>(from.sound);
			word.tilt = from.tilt;
			word.age = from.age;
			word.lasts = from.lasts;
		}
		if (!letters)
		{
			letters.reset(Platform::CreateTexture());
			letters->Init((GetResourcePath() / L"Textures" / L"sound_words.png").wstring(), false);
		}
		prepare(*words);
		commands.SetTexture(6, *letters);
		commands.SetBuffer(5, all.data(), sizeof(Word), static_cast<uint32>(all.size()));
		commands.Draw(6 * static_cast<uint32>(all.size()));
	}
	commands.End();
}
