#include "ZNPlanets.h"
#include "ZNFramework.h"
#include "GlobeConstants.h"
#include "ZNFramework/Graphics/ZNPipeline.h"
#include "ZNFramework/Graphics/ZNRenderCommands.h"
#include "ZNFramework/Graphics/ZNRenderTexture.h"
#include "ZNFramework/Graphics/Platform/GraphicsAPI.h"
#include <algorithm>
#include <cmath>

using namespace ZNFramework;

namespace
{
	constexpr double kRings = 2.28;      // of Saturn, in its radii
	constexpr double kGlow = 9.0;        // of the Sun

	// These must match planet.hlsli and orbit.hlsli.
	struct PlanetConstants
	{
		float place[4];
		ZNVector3 middle; float kind;
		float toPlanet[3][4];
		ZNVector3 light; float flatness;
		ZNVector3 shade; float shadeRadius;
		float pixel, brightness, turned, glow;
		float away, truly, padding[2];
	};
	struct OrbitConstants
	{
		ZNVector3 right;   float halfWidth;
		ZNVector3 up;      float halfHeight;
		ZNVector3 forward; float pixel;
		ZNVector3 color;   float strength;
		float balls[kBodyCount][4];
	};
	static_assert(sizeof(PlanetConstants) == 144 && sizeof(OrbitConstants) == 240);

	// Where a ball is on the screen, from -1 to 1. False: not on it.
	bool FindPlace(double x, double y, double z, double radius, const SkyConstants& sky, float place[4])
	{
		place[0] = place[1] = -1.0f;
		place[2] = place[3] = 1.0f;
		if (z < -radius)
			return false;
		if (z < 1.05 * radius)
			return true;
		const auto range = [&](double at, double half, float& low, float& high) {
			const double middle = at * z, wide = radius * std::sqrt(at * at + z * z - radius * radius), under = (z * z - radius * radius) * half;
			low = static_cast<float>(std::clamp((middle - wide) / under, -1.0, 1.0));
			high = static_cast<float>(std::clamp((middle + wide) / under, -1.0, 1.0));
			return low < high;
		};
		const bool isWide = range(x, sky.halfWidth, place[0], place[2]);
		return range(y, sky.halfHeight, place[1], place[3]) && isWide;
	}

	double Dot(const Double3& a, const ZNVector3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
}

ZNPlanets::ZNPlanets()
	: surface(Platform::CreatePipeline({ L"planet.hlsli", TextureFormat::RGBA16F, BlendMode::Alpha }))
	, glow(Platform::CreatePipeline({ L"planet.hlsli", TextureFormat::RGBA16F, BlendMode::Add }))
	, line(Platform::CreatePipeline({ L"orbit.hlsli", TextureFormat::RGBA16F, BlendMode::Alpha }))
{
}

ZNPlanets::~ZNPlanets() = default;

void ZNPlanets::DrawBall(ZNRenderCommands& commands, const Ball& ball, const GlobeConstants& globe, const SkyConstants& sky,
                         double earthSize, double seconds, ZNRenderTexture& target)
{
	const double x = Dot(ball.middle, sky.right), y = Dot(ball.middle, sky.up), z = Dot(ball.middle, sky.forward);
	const double away = ball.middle.Length(), pixel = 2.0 * sky.halfHeight / target.GetHeight();   // as an angle
	const double flatness = 1.0 - InfoOf(ball.body).flattening, share = 1.0 / ball.radius;

	PlanetConstants constants = {};
	constants.kind = static_cast<float>(ball.body);
	const Double3 axes[3] = { ball.axes.x, ball.axes.y, ball.axes.z };
	float middle[3], light[3], shade[3];
	for (int i = 0; i < 3; ++i)
	{
		const double stretch = i == 1 ? 1.0 / flatness : 1.0;
		const ZNVector3 row = (axes[i] * stretch).ToFloat();
		constants.toPlanet[i][0] = row.x;
		constants.toPlanet[i][1] = row.y;
		constants.toPlanet[i][2] = row.z;
		middle[i] = static_cast<float>(Double3::Dot(axes[i], ball.middle) * stretch * share);
		light[i] = static_cast<float>(Double3::Dot(axes[i], ball.toSun));
		shade[i] = static_cast<float>(Double3::Dot(axes[i], ball.shade) / InfoOf(ball.body).radius);
	}
	constants.middle = ZNVector3(middle[0], middle[1], middle[2]);
	constants.light = ZNVector3(light[0], light[1], light[2]);
	constants.shade = ZNVector3(shade[0], shade[1], shade[2]);
	constants.shadeRadius = static_cast<float>(ball.shadeRadius / InfoOf(ball.body).radius);
	constants.flatness = static_cast<float>(flatness);
	constants.pixel = static_cast<float>(pixel * away * share);
	constants.brightness = ball.brightness;
	constants.turned = static_cast<float>(std::fmod(seconds, 3600.0));
	// The Earth has no air of its own around it when it is a dot.
	constants.away = ball.body == Body::Earth ? 0.0f : static_cast<float>(std::min(away / (kEarthRadius * earthSize), 1e6));
	constants.truly = static_cast<float>(std::min(away / kEarthRadius, 1e6));

	const auto draw = [&](const ZNPipeline& pipeline, double size) {
		if (!FindPlace(x, y, z, size * ball.radius + 1.5 * pixel * away, sky, constants.place))
			return;
		commands.SetPipeline(pipeline);
		commands.SetConstants(0, &globe, sizeof(globe));
		commands.SetConstants(1, &sky, sizeof(sky));
		commands.SetConstants(2, &constants, sizeof(constants));
		commands.Draw(6);
	};
	draw(*surface, ball.body == Body::Saturn ? kRings : 1.0);
	if (ball.body == Body::Sun)
	{
		constants.glow = static_cast<float>(kGlow);
		draw(*glow, kGlow);
	}
}

void ZNPlanets::DrawOrbits(ZNRenderCommands& commands, const std::vector<Orbit>& orbits, const std::vector<Ball>& balls,
                           const SkyConstants& sky, ZNRenderTexture& target)
{
	constexpr double kUnit = 1e-6;   // 1000 km: the shader squares them
	OrbitConstants constants = { sky.right, sky.halfWidth, sky.up, sky.halfHeight, sky.forward, 2.0f * sky.halfHeight / target.GetHeight() };
	for (size_t i = 0; i < balls.size() && i < kBodyCount; ++i)
	{
		const ZNVector3 middle = (balls[i].middle * kUnit).ToFloat();
		constants.balls[i][0] = middle.x;
		constants.balls[i][1] = middle.y;
		constants.balls[i][2] = middle.z;
		constants.balls[i][3] = static_cast<float>(balls[i].radius * kUnit);
	}
	std::vector<ZNVector4> points;
	for (const Orbit& orbit : orbits)
	{
		if (orbit.points.size() < 2 || orbit.strength <= 0.0f)
			continue;
		points.clear();
		for (const Double3& point : orbit.points)
		{
			const ZNVector3 at = (point * kUnit).ToFloat();
			points.emplace_back(at.x, at.y, at.z, 1.0f);
		}
		constants.color = orbit.color;
		constants.strength = orbit.strength;
		commands.SetPipeline(*line);
		commands.SetConstants(0, &constants, sizeof(constants));
		commands.SetBuffer(5, points.data(), sizeof(ZNVector4), static_cast<uint32>(points.size()));
		commands.Draw(6 * static_cast<uint32>(points.size() - 1));
	}
}
