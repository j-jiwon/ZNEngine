#pragma once
#include "Earth.h"
#include <filesystem>
#include <vector>

namespace ZNFramework
{
	// Squares of the same number of degrees, from the south pole and from 180 degrees west. Made by
	// Tools/make_ground_map.py.
	struct GroundMap
	{
		uint32             across = 0, down = 0;
		std::vector<float> land;     // how much of it, 0 to 1
		std::vector<float> height;   // of that land, metres above the sea

		static GroundMap Read(const std::filesystem::path& file);   // throws, with what is wrong
		size_t Find(const LongitudeLatitude& place) const;          // the square it is in
		LongitudeLatitude Middle(uint32 x, uint32 y) const { return { -180.0 + (x + 0.5) * 360.0 / across, -90.0 + (y + 0.5) * 180.0 / down }; }
	};

	struct ClimateConditions
	{
		double tilt = 23.44;      // of the axis, degrees
		double sunlight = 1.0;    // of the real one
	};

	// Snow is counted at these heights: high up it stays longer.
	constexpr float kSnowHeights[4] = { 0.0f, 1500.0f, 3000.0f, 5000.0f };
	constexpr float kColderUp = 0.0065f;   // degrees a metre

	// The mean of a day, in degrees and millimetres of water. No weather: every year is the same.
	struct ClimateCell
	{
		float air = 0.0f, land = 0.0f, sea = 0.0f;   // as if it was at the level of the sea
		float snow[4] = {};

		float LandAt(float height) const { return land - kColderUp * height; }
		float SnowAt(float height) const;
		float Ice() const;                           // how much of the sea it covers, 0 to 1
	};
	float SnowCover(float millimetres);              // of the ground, 0 to 1

	// One year, over and over. Sunlight warms the land and, slowly, the sea. Both share their warmth with
	// the air, which carries it to where it is colder, and it is lost to space. Where it freezes snow falls and
	// the sea gets ice. Both throw the light back, so that it gets colder still.
	// Not in it: rain, clouds that change, currents of the sea. The winds are the usual ones.
	class ClimateYear
	{
	public:
		static constexpr uint32 kSteps = 73;   // five days each

		// Goes around until a year ends as it began. Takes long: not in a frame.
		ClimateYear(const GroundMap& ground, const ClimateConditions& conditions = {});

		const GroundMap& GetGround() const { return ground; }
		const ClimateConditions& GetConditions() const { return conditions; }
		ClimateCell At(uint32 x, uint32 y, double days) const;                  // of this square
		ClimateCell At(const LongitudeLatitude& place, double days) const;      // between the squares
		std::vector<ClimateCell> All(double days) const;

		struct Whole { double temperature = 0.0, north = 0.0, south = 0.0; double snowNorth = 0.0, iceNorth = 0.0, iceSouth = 0.0; };
		Whole Sum(double days) const;                                           // degrees near the ground, km2
		double GetLastChange() const { return lastChange; }                     // in the last year, degrees

	private:
		// Many equations in a row, each with its neighbours.
		struct Line
		{
			Line() = default;
			Line(const std::vector<double>& a, std::vector<double> b, const std::vector<double>& c);
			static Line Ring(uint32 n, double a, double b, double c);
			void Solve(double* d) const;       // into d
			void SolveRing(double* d) const;

			std::vector<double> back, share, part, ends;
			double last = 0.0;
		};

		void Prepare();
		void Step(uint32 step, double seconds, std::vector<ClimateCell>& cells) const;

		GroundMap         ground;
		ClimateConditions conditions;
		std::vector<Line>  around;     // for each row
		Line               fromPole;
		std::vector<uint8> sheets;     // of ice
		std::vector<float> currents;
		std::vector<std::vector<ClimateCell>> year;
		double            lastChange = 0.0;
	};
}
