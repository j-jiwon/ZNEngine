#include "Climate.h"
#include <algorithm>
#include <cmath>
#include <fstream>
#include <nlohmann/json.hpp>
#include <stdexcept>

using namespace ZNFramework;

namespace
{
	constexpr double kPi = 3.14159265358979323846;
	constexpr double kDegree = kPi / 180.0;
	constexpr double kYear = 365.2422, kDay = 86400.0;

	// Watts and joules for a square metre. What is not marked as measured was searched for: with these the
	// temperatures of 19 cities, the snow and the ice of the sea come closest to the real ones.
	constexpr double kSunlight = 1361.0;                  // measured
	constexpr double kLost = 207.0, kLostMore = 2.17;     // to space, at 0 degrees and more for each degree
	constexpr double kCarried = 0.51;                     // by the air to where it is colder
	constexpr double kShared = 12.8;                      // between the air and what is below it, for each degree
	constexpr double kAirHolds = 9.3e6, kLandHolds = 8.1e6, kSeaHolds = 2.56e8, kIceHolds = 1.42e8;   // to be a degree warmer
	constexpr double kSeaCarries = 18.0, kGulfStream = 130.0, kPacific = 68.0;

	constexpr double kThrownBack = 0.30, kMoreAtPoles = 0.084;   // of the light, by the air, clouds and the ground together
	constexpr double kWhite = 0.60;                       // the same over fresh snow
	constexpr double kWhiteLand = 0.48;                   // how much of that is left with trees and hills
	constexpr double kWhiteSea = 0.9;

	constexpr double kSnowfall = 0.52;                    // mm a day, when it is just cold enough
	constexpr double kMelting = 6.6;                      // mm a day for each degree
	constexpr double kMostSnow = 300.0;                   // more becomes ice and flows away

	double Smooth(double from, double to, double at)
	{
		const double share = std::clamp((at - from) / (to - from), 0.0, 1.0);
		return share * share * (3.0 - 2.0 * share);
	}

	double ThrownBack(double latitude) { const double s = std::sin(latitude); return kThrownBack + kMoreAtPoles * 0.5 * (3.0 * s * s - 1.0); }

	// Metres a second to the east, over the year: trade winds, and westerlies in between them and the poles.
	double Wind(double latitude)
	{
		const double a = std::fabs(latitude) / kDegree;
		return -5.0 * std::exp(-std::pow((a - 12.0) / 12.0, 2.0)) + 8.7 * std::exp(-std::pow((a - 48.0) / 13.0, 2.0)) - 2.0 * std::exp(-std::pow((a - 78.0) / 8.0, 2.0));
	}

	// What the sea currents bring, watts for a square metre: warmth of the tropics to both sides, and most of
	// it with the Gulf Stream, on to Norway, and with its brother in the Pacific.
	double Current(const LongitudeLatitude& place)
	{
		const auto hill = [](double at, double middle, double wide) { return std::exp(-std::pow((at - middle) / wide, 2.0)); };
		const double a = std::fabs(place.latitude), pacific = place.longitude < 0.0 ? place.longitude + 360.0 : place.longitude;
		return kSeaCarries * (hill(a, 45.0, 14.0) - 0.8 * hill(a, 0.0, 16.0))
		     + kGulfStream * hill(place.latitude, 60.0, 13.0) * hill(place.longitude - 0.6 * (place.latitude - 60.0), -8.0, 26.0)
		     + kPacific * hill(place.latitude, 52.0, 9.0) * hill(pacific, 215.0, 30.0);
	}

	// Kilometres of it, which stay whatever a few warm years do: Antarctica and Greenland.
	bool IsIceSheet(const LongitudeLatitude& place, double height)
	{
		return place.latitude < -62.0 || (place.latitude > 59.0 && place.longitude > -74.0 && place.longitude < -10.0 && height > 1200.0);
	}

	ClimateCell Mix(const ClimateCell& a, const ClimateCell& b, float share)
	{
		const auto mix = [share](float from, float to) { return from + (to - from) * share; };
		ClimateCell cell = { mix(a.air, b.air), mix(a.land, b.land), mix(a.sea, b.sea) };
		for (int i = 0; i < 4; ++i)
			cell.snow[i] = mix(a.snow[i], b.snow[i]);
		return cell;
	}
}

GroundMap GroundMap::Read(const std::filesystem::path& file)
{
	std::ifstream stream(file);
	if (!stream)
		throw std::runtime_error(file.string() + ": not there");
	const nlohmann::json json = nlohmann::json::parse(stream);
	GroundMap map;
	map.across = json.at("across").get<uint32>();
	map.down = json.at("down").get<uint32>();
	map.land = json.at("land").get<std::vector<float>>();
	map.height = json.at("height").get<std::vector<float>>();
	if (map.across < 4 || map.down < 4 || map.land.size() != static_cast<size_t>(map.across) * map.down || map.height.size() != map.land.size())
		throw std::runtime_error(file.string() + ": the numbers do not fit its size");
	for (float& share : map.land)
		share *= 0.01f;
	return map;
}

size_t GroundMap::Find(const LongitudeLatitude& place) const
{
	const uint32 x = static_cast<uint32>(std::max((place.longitude + 180.0) / 360.0 * across, 0.0)) % across;
	return static_cast<size_t>(std::clamp((place.latitude + 90.0) / 180.0 * down, 0.0, down - 1.0)) * across + x;
}

float ZNFramework::SnowCover(float millimetres)
{
	return static_cast<float>(Smooth(0.0, 18.0, millimetres));
}

float ClimateCell::SnowAt(float height) const
{
	for (int i = 1; i < 4; ++i)
		if (height < kSnowHeights[i])
			return snow[i - 1] + (snow[i] - snow[i - 1]) * std::max(height - kSnowHeights[i - 1], 0.0f) / (kSnowHeights[i] - kSnowHeights[i - 1]);
	return snow[3];
}

float ClimateCell::Ice() const
{
	return static_cast<float>(1.0 - Smooth(-4.5, -1.5, sea));
}

ClimateYear::ClimateYear(const GroundMap& map, const ClimateConditions& given) : ground(map), conditions(given)
{
	Prepare();
	std::vector<ClimateCell> cells(ground.land.size());
	for (uint32 y = 0; y < ground.down; ++y)
		for (uint32 x = 0; x < ground.across; ++x)
		{
			ClimateCell& cell = cells[y * ground.across + x];
			const double s = std::sin(ground.Middle(x, y).latitude * kDegree);
			cell.air = cell.land = cell.sea = static_cast<float>(28.0 - 48.0 * s * s);
		}

	year.resize(kSteps);
	constexpr int kMostYears = 40;
	for (int i = 0; i < kMostYears; ++i)
	{
		const std::vector<ClimateCell> before = cells;
		for (uint32 step = 0; step < kSteps; ++step)
		{
			year[step] = cells;
			Step(step, kYear * kDay / kSteps, cells);
		}
		lastChange = 0.0;
		for (size_t c = 0; c < cells.size(); ++c)
			lastChange = std::max(lastChange, static_cast<double>(std::max(std::fabs(cells[c].sea - before[c].sea), std::fabs(cells[c].land - before[c].land))));
		if (i > 4 && lastChange < 0.02)
			break;
	}
}

void ClimateYear::Step(uint32 step, double seconds, std::vector<ClimateCell>& cells) const
{
	const uint32 across = ground.across, down = ground.down;
	const double days = (step + 0.5) * kYear / kSteps;

	// Where the sun is on its way (Astronomical Almanac), and how far.
	const double g = (357.528 + 0.9856003 * days) * kDegree;
	const double way = (280.460 + 0.9856474 * days + 1.915 * std::sin(g) + 0.020 * std::sin(2.0 * g)) * kDegree;
	const double away = 1.00014 - 0.01671 * std::cos(g);
	const double sunLatitude = std::asin(std::sin(conditions.tilt * kDegree) * std::sin(way));

	std::vector<double> air(cells.size());
	const double dy = kPi / down;
	for (uint32 y = 0; y < down; ++y)
	{
		const double latitude = -0.5 * kPi + (y + 0.5) * dy;
		// The mean of the day: long days in summer, none in the winter of the poles.
		const double half = std::acos(std::clamp(-std::tan(latitude) * std::tan(sunLatitude), -1.0, 1.0));
		const double light = kSunlight * conditions.sunlight / (away * away) / kPi
			* (half * std::sin(latitude) * std::sin(sunLatitude) + std::cos(latitude) * std::cos(sunLatitude) * std::sin(half));
		const double thrown = ThrownBack(latitude);

		for (uint32 x = 0; x < across; ++x)
		{
			const size_t at = static_cast<size_t>(y) * across + x;
			ClimateCell& cell = cells[at];
			const double land = ground.land[at], height = ground.height[at];
			const auto warm = [&](float& temperature, double holds, double back, double more) {
				const double keeps = holds / seconds;
				temperature = static_cast<float>((keeps * temperature + light * (1.0 - back) + more - kLost + kShared * cell.air) / (keeps + kLostMore + kShared)); };

			const double white = SnowCover(cell.SnowAt(static_cast<float>(height))), ice = cell.Ice();
			warm(cell.land, kLandHolds, thrown + (kWhite - thrown) * kWhiteLand * white, 0.0);
			warm(cell.sea, kSeaHolds + (kIceHolds - kSeaHolds) * ice, thrown - 0.01 + (kWhite - thrown) * kWhiteSea * ice, currents[at]);

			// Some days are colder than the mean and some warmer.
			for (int i = 0; i < 4; ++i)
			{
				const double temperature = cell.LandAt(kSnowHeights[i]);
				constexpr double kChanges = 7.0;
				const double cold = 1.0 - Smooth(-kChanges, kChanges, temperature - 0.5), below = std::max(-temperature, 0.0) / 14.0;
				const double above = temperature > kChanges ? temperature : temperature > -kChanges ? (temperature + kChanges) * (temperature + kChanges) / (4.0 * kChanges) : 0.0;
				// The colder the air the less water is in it.
				const double change = kSnowfall * cold / (1.0 + below + 0.5 * below * below) - kMelting * above * (1.0 - cold);
				cell.snow[i] = static_cast<float>(std::clamp(cell.snow[i] + change * seconds / kDay, 0.0, kMostSnow));
				if (sheets[at])
					cell.snow[i] = static_cast<float>(kMostSnow);
			}

			const double keeps = kAirHolds / seconds;
			air[at] = (keeps * cell.air + kShared * (land * cell.land + (1.0 - land) * cell.sea)) / (keeps + kShared);
		}
	}

	// The air: first around, with the wind, then from pole to pole.
	std::vector<double> line(std::max(across, down));
	for (uint32 y = 0; y < down; ++y)
		around[y].SolveRing(&air[static_cast<size_t>(y) * across]);
	for (uint32 x = 0; x < across; ++x)
	{
		for (uint32 y = 0; y < down; ++y)
			line[y] = air[y * across + x];
		fromPole.Solve(line.data());
		for (uint32 y = 0; y < down; ++y)
			cells[y * across + x].air = static_cast<float>(line[y]);
	}
}

void ClimateYear::Prepare()
{
	const double seconds = kYear * kDay / kSteps, dy = kPi / ground.down;
	const uint32 across = ground.across, down = ground.down;
	sheets.resize(ground.land.size());
	currents.resize(ground.land.size());
	std::vector<double> low(down), middle(down), high(down);
	for (uint32 y = 0; y < down; ++y)
	{
		const double latitude = -0.5 * kPi + (y + 0.5) * dy, wide = 2.0 * kPi / across * std::cos(latitude);
		const double spread = kCarried * seconds / kAirHolds / (wide * wide), blown = Wind(latitude) * seconds / (kEarthRadius * wide);
		around.push_back(Line::Ring(across, -spread - std::max(blown, 0.0), 1.0 + 2.0 * spread + std::fabs(blown), -spread - std::max(-blown, 0.0)));

		const double share = kCarried * seconds / kAirHolds / (dy * dy * std::cos(latitude));
		low[y] = y > 0 ? -share * std::cos(latitude - 0.5 * dy) : 0.0;
		high[y] = y + 1 < down ? -share * std::cos(latitude + 0.5 * dy) : 0.0;
		middle[y] = 1.0 - low[y] - high[y];
		for (uint32 x = 0; x < across; ++x)
		{
			const size_t at = static_cast<size_t>(y) * across + x;
			sheets[at] = IsIceSheet(ground.Middle(x, y), ground.height[at]);
			currents[at] = static_cast<float>(Current(ground.Middle(x, y)));
		}
	}
	fromPole = Line(low, middle, high);
}

// a x[i-1] + b x[i] + c x[i+1] = d. All but d is known before, for many of them.
ClimateYear::Line::Line(const std::vector<double>& a, std::vector<double> b, const std::vector<double>& c) : back(c), share(a), part(b.size())
{
	for (size_t i = 0; i < b.size(); ++i)
	{
		share[i] = i > 0 ? a[i] * part[i - 1] : 0.0;
		if (i > 0)
			b[i] -= share[i] * c[i - 1];
		part[i] = 1.0 / b[i];
	}
}

void ClimateYear::Line::Solve(double* d) const
{
	const size_t n = part.size();
	for (size_t i = 1; i < n; ++i)
		d[i] -= share[i] * d[i - 1];
	d[n - 1] *= part[n - 1];
	for (size_t i = n - 1; i-- > 0;)
		d[i] = (d[i] - back[i] * d[i + 1]) * part[i];
}

// The same numbers everywhere, and the last is beside the first (Sherman and Morrison).
ClimateYear::Line ClimateYear::Line::Ring(uint32 n, double a, double b, double c)
{
	std::vector<double> middle(n, b);
	middle[0] += b;
	middle[n - 1] += a * c / b;
	Line line(std::vector<double>(n, a), middle, std::vector<double>(n, c));
	line.ends.assign(n, 0.0);
	line.ends[0] = -b;
	line.ends[n - 1] = c;
	line.Solve(line.ends.data());
	line.last = -a / b;
	return line;
}

void ClimateYear::Line::SolveRing(double* d) const
{
	const size_t n = part.size();
	Solve(d);
	const double much = (d[0] + last * d[n - 1]) / (1.0 + ends[0] + last * ends[n - 1]);
	for (size_t i = 0; i < n; ++i)
		d[i] -= much * ends[i];
}

ClimateCell ClimateYear::At(uint32 x, uint32 y, double days) const
{
	const double at = (days / kYear - std::floor(days / kYear)) * kSteps;
	const uint32 step = std::min(static_cast<uint32>(at), kSteps - 1);
	const size_t cell = static_cast<size_t>(y) * ground.across + x;
	return Mix(year[step][cell], year[(step + 1) % kSteps][cell], static_cast<float>(at - step));
}

ClimateCell ClimateYear::At(const LongitudeLatitude& place, double days) const
{
	const double x = (place.longitude + 180.0) / 360.0 * ground.across - 0.5, y = std::clamp((place.latitude + 90.0) / 180.0 * ground.down - 0.5, 0.0, ground.down - 1.0);
	const double left = std::floor(x);
	const uint32 x0 = static_cast<uint32>(static_cast<int>(left) + static_cast<int>(ground.across)) % ground.across, x1 = (x0 + 1) % ground.across;
	const uint32 y0 = static_cast<uint32>(y), y1 = std::min(y0 + 1, ground.down - 1);
	const float across = static_cast<float>(x - left), up = static_cast<float>(y - y0);
	return Mix(Mix(At(x0, y0, days), At(x1, y0, days), across), Mix(At(x0, y1, days), At(x1, y1, days), across), up);
}

std::vector<ClimateCell> ClimateYear::All(double days) const
{
	std::vector<ClimateCell> cells;
	cells.reserve(ground.land.size());
	for (uint32 y = 0; y < ground.down; ++y)
		for (uint32 x = 0; x < ground.across; ++x)
			cells.push_back(At(x, y, days));
	return cells;
}

ClimateYear::Whole ClimateYear::Sum(double days) const
{
	Whole whole;
	double areas = 0.0;
	for (uint32 y = 0; y < ground.down; ++y)
	{
		const bool isNorth = 2 * y >= ground.down;
		const double low = -0.5 * kPi + y * kPi / ground.down;
		const double area = 2.0 * kPi / ground.across * (std::sin(low + kPi / ground.down) - std::sin(low)) * kEarthRadius * kEarthRadius * 1e-6;
		for (uint32 x = 0; x < ground.across; ++x)
		{
			const ClimateCell cell = At(x, y, days);
			const size_t at = static_cast<size_t>(y) * ground.across + x;
			const double land = ground.land[at], here = land * cell.LandAt(ground.height[at]) + (1.0 - land) * cell.sea;
			(isNorth ? whole.north : whole.south) += here * area;
			if (isNorth)
				whole.snowNorth += land * SnowCover(cell.SnowAt(ground.height[at])) * area;
			(isNorth ? whole.iceNorth : whole.iceSouth) += (1.0 - land) * cell.Ice() * area;
			areas += area;
		}
	}
	whole.temperature = (whole.north + whole.south) / areas;
	whole.north /= 0.5 * areas;
	whole.south /= 0.5 * areas;
	return whole;
}
