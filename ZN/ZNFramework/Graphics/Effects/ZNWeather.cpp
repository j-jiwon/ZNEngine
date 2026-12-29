#include "ZNWeather.h"
#include "ZNFramework/Graphics/ZNPipeline.h"
#include "ZNFramework/Graphics/ZNRenderCommands.h"
#include "ZNFramework/Graphics/ZNRenderTexture.h"
#include "ZNFramework/Graphics/Platform/GraphicsAPI.h"

using namespace ZNFramework;

namespace
{
	constexpr uint32 kAirSize = 512, kCloudsAcross = 2048, kCloudsDown = 1024;

	// Must match wind_lines.hlsli.
	struct LineConstants
	{
		ZNVector3 right;   float halfWidth;
		ZNVector3 up;      float halfHeight;
		ZNVector3 forward; float pixel;
		ZNVector3 eye;     float points;
	};
	static_assert(sizeof(LineConstants) == 64);
	struct LinePoint { ZNVector3 fromEye; float shown; ZNVector3 up; float speed; };
}

ZNWeather::ZNWeather()
	: toPicture(Platform::CreatePipeline({ L"weather_air.hlsli", TextureFormat::RGBA16F }))
	, step(Platform::CreatePipeline({ L"weather_step.hlsli", TextureFormat::RGBA16F }))
	, line(Platform::CreatePipeline({ L"wind_lines.hlsli", TextureFormat::RGBA16F, BlendMode::Alpha }))
	, air(Platform::CreateRenderTexture(kAirSize, kAirSize, TextureFormat::RGBA16F, false))
{
	for (auto& each : clouds)
		each.reset(Platform::CreateRenderTexture(kCloudsAcross, kCloudsDown, TextureFormat::RGBA16F, false));
}

ZNWeather::~ZNWeather() = default;

void ZNWeather::Step(ZNRenderCommands& commands, const std::vector<AirCell>& hour, ZNRenderTexture& climate)
{
	const float size[4] = { static_cast<float>(Weather::kAcross), static_cast<float>(Weather::kDown), 0.0f, 0.0f };
	commands.Begin({ air.get() }, nullptr);
	commands.SetPipeline(*toPicture);
	commands.SetConstants(0, size, sizeof(size));
	commands.SetBuffer(1, hour.data(), sizeof(AirCell), static_cast<uint32>(hour.size()));
	commands.Draw(3);
	commands.End();

	if (hours == 0)
	{
		commands.Begin({ clouds[1].get() }, nullptr, true);
		commands.End();
	}
	std::swap(clouds[0], clouds[1]);
	const float constants[4] = { static_cast<float>(kCloudsAcross), static_cast<float>(kCloudsDown), static_cast<float>(hours % 100000), 0.0f };
	commands.Begin({ clouds[1].get() }, nullptr);
	commands.SetPipeline(*step);
	commands.SetConstants(0, constants, sizeof(constants));
	commands.SetTexture(0, *clouds[0]);
	commands.SetTexture(1, *air);
	commands.SetTexture(2, climate);
	commands.Draw(3);
	commands.End();
	++hours;
}

void ZNWeather::SetTextures(ZNRenderCommands& commands)
{
	commands.SetTexture(5, *clouds[0]);
	commands.SetTexture(6, *clouds[1]);
	commands.SetTexture(7, *air);
}

void ZNWeather::DrawWind(ZNRenderCommands& commands, const WindLines& lines, const GlobeView& view, ZNRenderTexture& target)
{
	const Double3 eye = view.GetEye() * (1.0 / kEarthRadius);
	std::vector<LinePoint> points;
	for (const WindLines::Point& point : lines.GetPoints())
		points.push_back({ (point.at * 1.0006 - eye).ToFloat(), point.shown, point.at.ToFloat(), point.speed });
	if (points.empty())
		return;
	const LineConstants constants = { view.GetRight().ToFloat(), static_cast<float>(view.GetHalfWidth()), view.GetUp().ToFloat(), static_cast<float>(view.GetHalfHeight()),
	                                  view.GetForward().ToFloat(), static_cast<float>(2.0 * view.GetHalfHeight() / target.GetHeight()), eye.ToFloat(), static_cast<float>(WindLines::kPoints) };
	commands.Begin({ &target }, nullptr);
	commands.SetPipeline(*line);
	commands.SetConstants(0, &constants, sizeof(constants));
	commands.SetBuffer(5, points.data(), sizeof(LinePoint), static_cast<uint32>(points.size()));
	commands.Draw(WindLines::kLines * (WindLines::kPoints - 1) * 6);
	commands.End();
}
