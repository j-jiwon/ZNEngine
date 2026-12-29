#pragma once
#include "Climate.h"
#include "ZNFramework/Math/ZNVector3.h"
#include <complex>
#include <vector>

namespace ZNFramework
{
	struct WeatherConditions
	{
		double turns = 1.0;       // of the Earth in a day
		bool   mountains = true;
	};

	// The air of one hour at one place. Winds are in metres a second, on the axes of the Earth.
	struct AirCell
	{
		ZNVector3 wind;           // a few kilometres up, where the clouds are
		float     rising = 0.0f;  // at the same height, hectopascals an hour. Sinks when negative
		ZNVector3 below;          // near the ground
		float     pressure = 0.0f;   // at the level of the sea, hectopascals
	};

	// Air on a ball that turns, in five layers. It is warmed as the climate of the day says: more at the
	// equator than at the poles. From that alone it starts to blow, is turned aside, and breaks up into the highs
	// and lows of the weather. (The primitive equations, with waves around the ball in place of squares:
	// Hoskins and Simmons 1975, warmed as in Held and Suarez 1994.)
	// It is a weather, not that of a real day. Not in it: water, and the warmth that rain gives back.
	class Weather
	{
	public:
		static constexpr uint32 kAcross = 128, kDown = 64;   // columns from longitude 0, rows from the south, see LatitudeOf
		static constexpr uint32 kLayers = 5;
		static constexpr double kStepSeconds = 1800.0;

		Weather(const GroundMap& ground, const WeatherConditions& conditions = {});

		// Until the next call it is warmed like this. One for each square of the ground.
		void SetClimate(const std::vector<ClimateCell>& cells);
		void Step();

		double GetSeconds() const { return seconds; }
		static double LatitudeOf(uint32 row);                 // degrees
		std::vector<AirCell> Look() const;
		// Metres a second to the east and to the north, of each layer from the top, around the whole Earth.
		struct Mean { double east[kLayers] = {}, north[kLayers] = {}; double pressure = 0.0; };
		std::vector<Mean> Means() const;
		double Energy() const;                                // of the winds, joules for a kilogram

	private:
		static constexpr uint32 kWaves = 42;
		static constexpr uint32 kCount = (kWaves + 1) * (kWaves + 2) / 2;
		using Complex = std::complex<double>;
		using Wave = std::vector<Complex>;                    // kCount, or kCount times kLayers

		struct State { Wave spin, spread, warmth, pressure; };   // vorticity, divergence, temperature, log of it
		struct Grid;

		void Prepare();
		static uint32 At(uint32 m, uint32 n) { return m * (2 * kWaves + 3 - m) / 2 + (n - m); }
		void ToGrid(const State& state, Grid& grid) const;
		Wave FromGrid(const std::vector<double>& values) const;
		static void Turn(double* real, double* imaginary, uint32 fields, bool back);   // Fourier, over kAcross

		GroundMap         ground;
		WeatherConditions conditions;
		State             before, now;
		Wave              ground0;                            // height times gravity
		std::vector<double> heights;                          // the same at each place
		Wave              goal;                               // temperature it is drawn to
		std::vector<double> implicit;                         // for each n, layers by layers
		double            seconds = 0.0;
	};
}
