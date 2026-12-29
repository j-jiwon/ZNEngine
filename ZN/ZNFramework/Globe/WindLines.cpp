#include "WindLines.h"
#include <algorithm>
#include <cmath>

using namespace ZNFramework;

namespace
{
	constexpr double kPi = 3.14159265358979323846;
	constexpr double kFaster = 4.0e-3;       // than the wind, for each metre the eye is away
	constexpr double kKeep = 0.09;           // seconds between two points
	constexpr double kFade = 0.5;            // seconds, at the start and the end
}

ZNVector3 WindLines::WindAt(const std::vector<AirCell>& hour, const Double3& at)
{
	const double column = std::atan2(at.z, at.x) / (2.0 * kPi) * Weather::kAcross + Weather::kAcross;
	// The rows of Gauss are nearly this far apart.
	const double row = std::clamp((std::asin(std::clamp(at.y, -1.0, 1.0)) / kPi + 0.5) * (Weather::kDown + 0.5) - 0.75, 0.0, Weather::kDown - 1.0);
	const uint32 x0 = static_cast<uint32>(column), y0 = std::min(static_cast<uint32>(row), Weather::kDown - 2);
	const float right = static_cast<float>(column - x0), up = static_cast<float>(row - y0);
	const auto cell = [&](uint32 x, uint32 y) { return hour[static_cast<size_t>(y0 + y) * Weather::kAcross + (x0 + x) % Weather::kAcross].below; };
	return (cell(0, 0) * (1.0f - right) + cell(1, 0) * right) * (1.0f - up) + (cell(0, 1) * (1.0f - right) + cell(1, 1) * right) * up;
}

double WindLines::Random()
{
	random = random * 1664525u + 1013904223u;
	return (random >> 8) / 16777216.0;
}

void WindLines::Start(Line& line, const Double3& middle, double far)
{
	// Anywhere on the cap around the middle, evenly.
	const double height = 1.0 - Random() * (1.0 - std::cos(far)), turn = 2.0 * kPi * Random(), side = std::sqrt(std::max(1.0 - height * height, 0.0));
	const Double3 a = Double3::Cross(middle, std::fabs(middle.y) < 0.9 ? Double3{ 0.0, 1.0, 0.0 } : Double3{ 1.0, 0.0, 0.0 }).Normalized(), b = Double3::Cross(middle, a);
	const Double3 at = middle * height + a * (side * std::cos(turn)) + b * (side * std::sin(turn));
	std::fill(std::begin(line.points), std::end(line.points), at);
	line.age = 0.0f;
	line.life = static_cast<float>(1.5 + 2.5 * Random());
}

void WindLines::Update(const std::vector<AirCell>& hour, const GlobeView& view, double seconds)
{
	if (hour.empty() || view.IsDiving())
		return;
	const Double3 middle = ToPosition(view.GetPlace()).Normalized();
	const double away = std::max(view.GetEye().Length() - kEarthRadius, 1000.0);
	const double far = std::min(std::acos(kEarthRadius / (kEarthRadius + away)), 2.2 * view.GetDistance() / kEarthRadius);
	const bool isNew = lines.empty();
	if (isNew)
		lines.resize(kLines);
	sinceKept += seconds;
	const bool keeps = sinceKept >= kKeep;
	if (keeps)
		sinceKept = std::fmod(sinceKept, kKeep);
	const double metres = kFaster * std::min(view.GetDistance(), 2.0e7) * seconds, least = std::cos(1.15 * far);
	for (Line& line : lines)
	{
		line.age += static_cast<float>(seconds);
		if (isNew || line.age >= line.life || Double3::Dot(line.points[kPoints - 1], middle) < least)
		{
			Start(line, middle, far);
			if (isNew)
				line.age = static_cast<float>(line.life * Random());
			continue;
		}
		Double3& front = line.points[kPoints - 1];
		if (keeps)
			std::copy(line.points + 1, line.points + kPoints, line.points);
		const ZNVector3 wind = WindAt(hour, front);
		const Double3 flow = { wind.x, wind.y, wind.z };
		line.speed = static_cast<float>(flow.Length());
		front = (front + flow * (metres / kEarthRadius)).Normalized();
	}
}

std::vector<WindLines::Point> WindLines::GetPoints() const
{
	std::vector<Point> points;
	points.reserve(lines.size() * kPoints);
	for (const Line& line : lines)
	{
		const float shown = static_cast<float>(std::clamp(std::min(line.age, line.life - line.age) / kFade, 0.0, 1.0));
		for (uint32 i = 0; i < kPoints; ++i)
			points.push_back({ line.points[i], shown * i / (kPoints - 1), line.speed });
	}
	return points;
}
