#include "Weather.h"
#include <algorithm>
#include <array>
#include <cmath>

using namespace ZNFramework;

namespace
{
	constexpr double kPi = 3.14159265358979323846, kDegree = kPi / 180.0;
	constexpr double kGas = 287.0, kKappa = 2.0 / 7.0, kGravity = 9.81;
	constexpr double kZero = 273.15, kUsual = 280.0;      // kelvin. The usual one is taken out of all temperatures
	constexpr double kSidereal = 7.292116e-5;             // radians a second
	constexpr uint32 kN = Weather::kAcross, kJ = Weather::kDown, kL = Weather::kLayers, kM = 42;
	constexpr double kDay = 86400.0;

	// How fast it gets as warm as the climate says, and how fast it is slowed down near the ground.
	constexpr double kWarming[kL] = { 1.0 / 40.0, 1.0 / 40.0, 1.0 / 40.0, 1.0 / 25.0, 1.0 / 7.0 };   // a day
	constexpr double kSlowing[kL] = { 0.0, 0.0, 0.0, 0.0, 0.7 };
	constexpr double kSmoothing = 0.1;                    // days until the smallest waves are gone
	constexpr double kSteeper = 1.25;                     // than the climate, which the winds have made even already
	constexpr double kTop = 205.0;                        // kelvin, at the least

	constexpr double Border(uint32 k) { return static_cast<double>(k) / kL; }   // above layer k, 0 to 1
	constexpr double Middle(uint32 k) { return (k + 0.5) / kL; }

	struct Tables
	{
		// Rows from the south: sine of the latitude and weights of Gauss, and the waves from pole to pole.
		std::array<double, kJ> sine{}, weight{};
		std::vector<double> p, h;                         // [row][wave], and (1 - sine^2) times how it changes
		std::array<double, kL> between{}, alpha{};        // of the pressure of a layer, as in Simmons and Burridge 1981
		std::vector<double> cosines, sines;

		Tables()
		{
			for (uint32 j = 0; j < kJ; ++j)
			{
				double x = -std::cos(kPi * (j + 0.75) / (kJ + 0.5)), slope = 0.0;
				for (int again = 0; again < 20; ++again)
				{
					double a = 1.0, b = x;
					for (uint32 n = 2; n <= kJ; ++n)
					{
						const double c = ((2.0 * n - 1.0) * x * b - (n - 1.0) * a) / n;
						a = b;
						b = c;
					}
					slope = kJ * (x * b - a) / (x * x - 1.0);
					x -= b / slope;
				}
				sine[j] = x;
				weight[j] = 2.0 / ((1.0 - x * x) * slope * slope);
			}

			constexpr uint32 count = (kM + 1) * (kM + 2) / 2;
			p.resize(kJ * count);
			h.resize(kJ * count);
			const auto epsilon = [](double m, double n) { return std::sqrt((n * n - m * m) / (4.0 * n * n - 1.0)); };
			for (uint32 j = 0; j < kJ; ++j)
			{
				const double x = sine[j], c = std::sqrt(1.0 - x * x);
				double first = std::sqrt(0.5);            // P of m, m
				uint32 at = 0;
				for (uint32 m = 0; m <= kM; ++m)
				{
					if (m > 0)
						first *= c * std::sqrt((2.0 * m + 1.0) / (2.0 * m));
					std::array<double, kM + 3> line{};    // from n = m on
					line[0] = first;
					line[1] = x * std::sqrt(2.0 * m + 3.0) * first;
					for (uint32 n = m + 2; n <= kM + 1; ++n)
						line[n - m] = (x * line[n - m - 1] - epsilon(m, n - 1.0) * line[n - m - 2]) / epsilon(m, n);
					for (uint32 n = m; n <= kM; ++n, ++at)
					{
						p[j * count + at] = line[n - m];
						h[j * count + at] = -static_cast<double>(n) * epsilon(m, n + 1.0) * line[n - m + 1] + (n > m ? (n + 1.0) * epsilon(m, n) * line[n - m - 1] : 0.0);
					}
				}
			}

			for (uint32 k = 0; k < kL; ++k)
			{
				between[k] = k > 0 ? std::log(Border(k + 1) / Border(k)) : 0.0;
				alpha[k] = k > 0 ? 1.0 - Border(k) * kL * between[k] : std::log(2.0);
			}
			for (uint32 i = 0; i < kN; ++i)
			{
				cosines.push_back(std::cos(2.0 * kPi * i / kN));
				sines.push_back(std::sin(2.0 * kPi * i / kN));
			}
		}
	};

	const Tables& Table()
	{
		static const Tables tables;
		return tables;
	}

	// Columns from longitude 0 to the east. A little aside: they would be on the edges of the squares of the ground.
	LongitudeLatitude PlaceOf(uint32 column, uint32 row)
	{
		const double longitude = column * 360.0 / kN + 0.01;
		return { longitude < 180.0 ? longitude : longitude - 360.0, Weather::LatitudeOf(row) };
	}

	double N(double n) { return n * (n + 1.0) / (kEarthRadius * kEarthRadius); }
}

// Everything at every place: [row][field][column].
struct Weather::Grid
{
	static constexpr uint32 kFields = 5 * kLayers + 3;   // spin, spread, two winds and warmth of each layer; pressure and how it changes
	std::vector<double> values = std::vector<double>(static_cast<size_t>(kDown) * kAcross * kFields);
	double* Row(uint32 j) { return &values[static_cast<size_t>(j) * kAcross * kFields]; }
	const double* Row(uint32 j) const { return &values[static_cast<size_t>(j) * kAcross * kFields]; }
};

double Weather::LatitudeOf(uint32 row) { return std::asin(Table().sine[row]) / kDegree; }

Weather::Weather(const GroundMap& map, const WeatherConditions& given) : ground(map), conditions(given)
{
	Prepare();
	heights.resize(static_cast<size_t>(kAcross) * kDown);
	for (uint32 j = 0; j < kDown; ++j)
		for (uint32 i = 0; i < kAcross; ++i)
		{
			const size_t at = ground.Find(PlaceOf(i, j));
			heights[j * kAcross + i] = conditions.mountains ? kGravity * ground.land[at] * ground.height[at] : 0.0;
		}
	ground0 = FromGrid(heights);
	// Smooth: the waves would ring around a steep one.
	for (uint32 m = 0; m <= kWaves; ++m)
		for (uint32 n = m; n <= kWaves; ++n)
			ground0[At(m, n)] *= std::exp(-2.5 * N(n) / N(kWaves));
	State high = { Wave(kCount * kLayers), Wave(kCount * kLayers), Wave(kCount * kLayers), ground0 };
	Grid grid;
	ToGrid(high, grid);
	for (uint32 j = 0; j < kDown; ++j)
		std::copy_n(grid.Row(j) + static_cast<size_t>(5 * kLayers) * kAcross, kAcross, &heights[static_cast<size_t>(j) * kAcross]);

	const Wave none(kCount * kLayers);
	now = { none, none, none, Wave(kCount) };
	for (uint32 i = 0; i < kCount; ++i)
		now.pressure[i] = -ground0[i] / (kGas * kUsual);
	// Not the same everywhere: from nothing at all no storm would start.
	uint32 random = 1;
	for (uint32 m = 1; m <= 12; ++m)
		for (uint32 n = m; n <= 20; ++n)
		{
			random = random * 1664525u + 1013904223u;
			now.spin[At(m, n) * kLayers + kLayers - 1] = std::polar(1.5e-6, (random >> 8) * 1e-3);
		}
	before = now;
	goal = none;
}

void Weather::Prepare()
{
	// One step: (1 + dt^2 n(n+1) (heights from warmth times warmth from spread + pressure)) spread = ..
	const Tables& t = Table();
	constexpr double dt = kStepSeconds;
	double both[kLayers][kLayers] = {};
	for (uint32 r = 0; r < kLayers; ++r)
		for (uint32 c = 0; c < kLayers; ++c)
		{
			for (uint32 k = 0; k < kLayers; ++k)
			{
				const double height = k == r ? kGas * t.alpha[k] : k > r ? kGas * t.between[k] : 0.0;
				const double warmth = kKappa * kUsual * (c == k ? t.alpha[k] : c < k ? t.between[k] : 0.0);
				both[r][c] += height * warmth;
			}
			both[r][c] += kGas * kUsual / kLayers;
		}
	implicit.assign(static_cast<size_t>(kWaves + 1) * kLayers * kLayers, 0.0);
	for (uint32 n = 0; n <= kWaves; ++n)
	{
		double a[kLayers][2 * kLayers] = {};
		for (uint32 r = 0; r < kLayers; ++r)
		{
			for (uint32 c = 0; c < kLayers; ++c)
				a[r][c] = (r == c ? 1.0 : 0.0) + dt * dt * N(n) * both[r][c];
			a[r][kLayers + r] = 1.0;
		}
		for (uint32 k = 0; k < kLayers; ++k)   // it has large numbers on its diagonal: no need to look for them
		{
			const double part = 1.0 / a[k][k];
			for (double& value : a[k])
				value *= part;
			for (uint32 r = 0; r < kLayers; ++r)
				if (const double much = a[r][k]; r != k)
					for (uint32 c = 0; c < 2 * kLayers; ++c)
						a[r][c] -= much * a[k][c];
		}
		for (uint32 r = 0; r < kLayers; ++r)
			for (uint32 c = 0; c < kLayers; ++c)
				implicit[(n * kLayers + r) * kLayers + c] = a[r][kLayers + c];
	}
}

// Of many fields side by side, two in each: one as the real part. real[column * fields + field].
void Weather::Turn(double* real, double* imaginary, uint32 fields, bool back)
{
	const Tables& t = Table();
	static thread_local std::vector<double> other;
	other.resize(static_cast<size_t>(2) * kAcross * fields);
	double *fromR = real, *fromI = imaginary, *toR = other.data(), *toI = toR + static_cast<size_t>(kAcross) * fields;
	const double sign = back ? 1.0 : -1.0;
	for (uint32 half = kAcross / 2, times = 1; half >= 1; half /= 2, times *= 2)   // Stockham
	{
		for (uint32 j = 0; j < half; ++j)
		{
			const double c = t.cosines[j * times], s = sign * t.sines[j * times];
			for (uint32 k = 0; k < times; ++k)
			{
				const double *aR = fromR + (j * times + k) * fields, *aI = fromI + (j * times + k) * fields;
				const double *bR = aR + half * times * fields, *bI = aI + half * times * fields;
				double *cR = toR + (2 * j * times + k) * fields, *cI = toI + (2 * j * times + k) * fields;
				double *dR = cR + times * fields, *dI = cI + times * fields;
				for (uint32 f = 0; f < fields; ++f)
				{
					const double sumR = aR[f] + bR[f], sumI = aI[f] + bI[f], offR = aR[f] - bR[f], offI = aI[f] - bI[f];
					cR[f] = sumR;
					cI[f] = sumI;
					dR[f] = c * offR - s * offI;
					dI[f] = c * offI + s * offR;
				}
			}
		}
		std::swap(fromR, toR);
		std::swap(fromI, toI);
	}
	if (fromR != real)
	{
		std::copy(fromR, fromR + static_cast<size_t>(kAcross) * fields, real);
		std::copy(fromI, fromI + static_cast<size_t>(kAcross) * fields, imaginary);
	}
}

void Weather::ToGrid(const State& state, Grid& grid) const
{
	const Tables& t = Table();
	constexpr uint32 kF = Grid::kFields, kHalf = kF / 2;
	static_assert(kF % 2 == 0);
	std::vector<double> real(static_cast<size_t>(kAcross) * kHalf), imaginary(real.size());
	for (uint32 j = 0; j < kDown; ++j)
	{
		std::fill(real.begin(), real.end(), 0.0);
		std::fill(imaginary.begin(), imaginary.end(), 0.0);
		const double *p = &t.p[static_cast<size_t>(j) * kCount], *h = &t.h[static_cast<size_t>(j) * kCount];
		for (uint32 m = 0; m <= kWaves; ++m)
		{
			Complex sums[kF] = {};
			for (uint32 n = m; n <= kWaves; ++n)
			{
				const uint32 at = At(m, n);
				const double u = n > 0 ? kEarthRadius / (n * (n + 1.0)) : 0.0, across = m * u * p[at], down = u * h[at];
				for (uint32 k = 0; k < kLayers; ++k)
				{
					const Complex spin = state.spin[at * kLayers + k], spread = state.spread[at * kLayers + k];
					sums[k] += spin * p[at];
					sums[kLayers + k] += spread * p[at];
					sums[2 * kLayers + k] += Complex(spread.imag(), -spread.real()) * across + spin * down;
					sums[3 * kLayers + k] += Complex(spin.imag(), -spin.real()) * across - spread * down;
					sums[4 * kLayers + k] += state.warmth[at * kLayers + k] * p[at];
				}
				const Complex pressure = state.pressure[at];
				sums[5 * kLayers] += pressure * p[at];
				sums[5 * kLayers + 1] += Complex(-pressure.imag(), pressure.real()) * (m * p[at]);
				sums[5 * kLayers + 2] += pressure * h[at];
			}
			for (uint32 f = 0; f < kHalf; ++f)
			{
				const Complex a = sums[2 * f], b = sums[2 * f + 1];
				real[m * kHalf + f] = a.real() - (m ? b.imag() : 0.0);
				imaginary[m * kHalf + f] = (m ? a.imag() : 0.0) + b.real();
				if (m > 0)
				{
					real[(kAcross - m) * kHalf + f] = a.real() + b.imag();
					imaginary[(kAcross - m) * kHalf + f] = b.real() - a.imag();
				}
			}
		}
		Turn(real.data(), imaginary.data(), kHalf, true);
		double* row = grid.Row(j);
		for (uint32 i = 0; i < kAcross; ++i)
			for (uint32 f = 0; f < kHalf; ++f)
			{
				row[2 * f * kAcross + i] = real[i * kHalf + f];
				row[(2 * f + 1) * kAcross + i] = imaginary[i * kHalf + f];
			}
	}
}

Weather::Wave Weather::FromGrid(const std::vector<double>& values) const
{
	const Tables& t = Table();
	Wave wave(kCount);
	std::vector<double> real(kAcross), imaginary(kAcross);
	for (uint32 j = 0; j < kDown; ++j)
	{
		std::copy(&values[static_cast<size_t>(j) * kAcross], &values[static_cast<size_t>(j) * kAcross] + kAcross, real.begin());
		std::fill(imaginary.begin(), imaginary.end(), 0.0);
		Turn(real.data(), imaginary.data(), 1, false);
		for (uint32 m = 0; m <= kWaves; ++m)
			for (uint32 n = m; n <= kWaves; ++n)
				wave[At(m, n)] += Complex(real[m], imaginary[m]) * (t.weight[j] * t.p[static_cast<size_t>(j) * kCount + At(m, n)] / kAcross);
	}
	return wave;
}

void Weather::SetClimate(const std::vector<ClimateCell>& cells)
{
	// The square the middle of each place is in is good enough: waves of 42 around are smooth.
	std::vector<double> below(static_cast<size_t>(kAcross) * kDown);
	double sum = 0.0, weights = 0.0;
	for (uint32 j = 0; j < kDown; ++j)
		for (uint32 i = 0; i < kAcross; ++i)
		{
			const size_t at = ground.Find(PlaceOf(i, j));
			const double land = ground.land[at];
			below[j * kAcross + i] = 0.5 * cells[at].air + 0.5 * (land * cells[at].land + (1.0 - land) * cells[at].sea);
			sum += Table().weight[j] * below[j * kAcross + i];
			weights += Table().weight[j];
		}
	const double mean = sum / weights;

	Wave all(kCount * kLayers);
	std::vector<double> layer(below.size());
	for (uint32 k = 0; k < kLayers; ++k)
	{
		for (uint32 j = 0; j < kDown; ++j)
		{
			const double c = 1.0 - Table().sine[j] * Table().sine[j];
			for (uint32 i = 0; i < kAcross; ++i)
			{
				const size_t at = ground.Find(PlaceOf(i, j));
				const double height = conditions.mountains ? ground.land[at] * ground.height[at] : 0.0;
				const double pressure = Middle(k) * std::exp(-kGravity * height / (kGas * kUsual));
				const double warm = kZero + 4.0 + mean + kSteeper * (below[j * kAcross + i] - mean);
				// With the height it gets cold more slowly near the equator, where rain gives its warmth back.
				layer[j * kAcross + i] = std::max((warm - 12.0 * c * std::log(pressure)) * std::pow(pressure, kKappa), kTop) - kUsual;
			}
		}
		const Wave wave = FromGrid(layer);
		for (uint32 i = 0; i < kCount; ++i)
			all[i * kLayers + k] = wave[i];
	}
	if (seconds == 0.0)
		before.warmth = now.warmth = all;
	goal = std::move(all);
}

void Weather::Step()
{
	const Tables& t = Table();
	static thread_local Grid grid;
	ToGrid(now, grid);

	// How everything changes, first at each place and then as waves again.
	constexpr uint32 kF = 6 * kLayers + 2, kHalf = kF / 2;   // two pushes, two flows of warmth, warmth, energy; pressure
	const double turning = 2.0 * kSidereal * conditions.turns;
	State change = { Wave(kCount * kLayers), Wave(kCount * kLayers), Wave(kCount * kLayers), Wave(kCount) };
	std::vector<double> real(static_cast<size_t>(kAcross) * kHalf), imaginary(real.size());
	for (uint32 j = 0; j < kDown; ++j)
	{
		const double* row = grid.Row(j);
		const auto field = [&](uint32 which, uint32 k) { return row + static_cast<size_t>(which * kLayers + k) * kAcross; };
		const double *slopeX = field(5, 1), *slopeY = field(5, 2);
		const double c2 = 1.0 - t.sine[j] * t.sine[j], over = 1.0 / (kEarthRadius * c2), f = turning * t.sine[j];
		for (uint32 i = 0; i < kAcross; ++i)
		{
			double spin[kLayers], spread[kLayers], u[kLayers], v[kLayers], warm[kLayers], blown[kLayers], flow[kLayers], sum[kLayers + 1] = {};
			for (uint32 k = 0; k < kLayers; ++k)
			{
				spin[k] = field(0, k)[i] + f;
				spread[k] = field(1, k)[i];
				u[k] = field(2, k)[i];
				v[k] = field(3, k)[i];
				warm[k] = field(4, k)[i];
				blown[k] = (u[k] * slopeX[i] + v[k] * slopeY[i]) * over;
				flow[k] = blown[k] + spread[k];
				sum[k + 1] = sum[k] + flow[k] / kLayers;
			}
			double through[kLayers + 1] = {};   // the border above layer k, down
			for (uint32 k = 1; k < kLayers; ++k)
				through[k] = Border(k) * sum[kLayers] - sum[k];

			double out[kF];
			double spreadBefore = 0.0;
			for (uint32 k = 0; k < kLayers; ++k)
			{
				const auto carried = [&](const double* x) {
					return 0.5 * kLayers * ((k + 1 < kLayers ? through[k + 1] * (x[k + 1] - x[k]) : 0.0) + (k > 0 ? through[k] * (x[k] - x[k - 1]) : 0.0)); };
				out[k] = v[k] * spin[k] - carried(u) - kGas * warm[k] / kEarthRadius * slopeX[i];
				out[kLayers + k] = -u[k] * spin[k] - carried(v) - kGas * warm[k] / kEarthRadius * slopeY[i];
				out[2 * kLayers + k] = u[k] * warm[k];
				out[3 * kLayers + k] = v[k] * warm[k];
				// Pressed together it gets warmer. What the usual temperature does with the spread is left to the end.
				const double pressed = blown[k] - (t.between[k] * sum[k] * kLayers + t.alpha[k] * flow[k]);
				const double usual = -(t.between[k] * spreadBefore * kLayers + t.alpha[k] * spread[k]);
				spreadBefore += spread[k] / kLayers;
				out[4 * kLayers + k] = warm[k] * spread[k] - carried(warm) + kKappa * (warm[k] * pressed + kUsual * (pressed - usual));
				out[5 * kLayers + k] = 0.5 * (u[k] * u[k] + v[k] * v[k]) / c2;
			}
			double blownAll = 0.0;
			for (const double one : blown)
				blownAll += one / kLayers;
			out[6 * kLayers] = -blownAll;
			out[6 * kLayers + 1] = 0.0;
			for (uint32 g = 0; g < kHalf; ++g)
			{
				real[i * kHalf + g] = out[2 * g];
				imaginary[i * kHalf + g] = out[2 * g + 1];
			}
		}
		Turn(real.data(), imaginary.data(), kHalf, false);

		const double *p = &t.p[static_cast<size_t>(j) * kCount], *h = &t.h[static_cast<size_t>(j) * kCount];
		const double weight = t.weight[j] / kAcross;
		for (uint32 m = 0; m <= kWaves; ++m)
		{
			Complex out[kF];
			const uint32 other = (kAcross - m) % kAcross;
			for (uint32 g = 0; g < kHalf; ++g)
			{
				const Complex a(real[m * kHalf + g], imaginary[m * kHalf + g]), b(real[other * kHalf + g], -imaginary[other * kHalf + g]);
				out[2 * g] = 0.5 * (a + b);
				out[2 * g + 1] = Complex(0.0, -0.5) * (a - b);
			}
			for (uint32 n = m; n <= kWaves; ++n)
			{
				const uint32 at = At(m, n);
				const double P = weight * p[at], across = weight * m * p[at] * over, down = weight * h[at] * over, high = N(n) * P;
				for (uint32 k = 0; k < kLayers; ++k)
				{
					const Complex pushX = out[k], pushY = out[kLayers + k], flowX = out[2 * kLayers + k], flowY = out[3 * kLayers + k];
					change.spin[at * kLayers + k] += Complex(-pushY.imag(), pushY.real()) * across + pushX * down;
					change.spread[at * kLayers + k] += Complex(-pushX.imag(), pushX.real()) * across - pushY * down + out[5 * kLayers + k] * high;
					change.warmth[at * kLayers + k] += out[4 * kLayers + k] * P - Complex(-flowX.imag(), flowX.real()) * across + flowY * down;
				}
				change.pressure[at] += out[6 * kLayers] * P;
			}
		}
	}

	// Two steps at once from the one before. What makes the fast waves, warmth and pressure against spread, is
	// taken as the mean of both ends: they would be too fast for such a step.
	constexpr double dt = kStepSeconds;
	State next = change;
	for (uint32 m = 0; m <= kWaves; ++m)
		for (uint32 n = m; n <= kWaves; ++n)
		{
			const uint32 at = At(m, n);
			const double much = N(n), share = std::pow(N(n) / N(kWaves), 4.0) / (kSmoothing * kDay);
			Complex warmth[kLayers], start[kLayers], middle[kLayers];
			for (uint32 k = 0; k < kLayers; ++k)
				warmth[k] = before.warmth[at * kLayers + k] + dt * change.warmth[at * kLayers + k];
			const Complex pressure = before.pressure[at] + dt * change.pressure[at];
			Complex height = ground0[at] + kGas * kUsual * pressure;
			for (uint32 k = kLayers; k-- > 0;)
			{
				start[k] = before.spread[at * kLayers + k] + dt * (change.spread[at * kLayers + k] + much * (height + kGas * t.alpha[k] * warmth[k]));
				height += kGas * t.between[k] * warmth[k];
			}
			for (uint32 r = 0; r < kLayers; ++r)
			{
				middle[r] = 0.0;
				for (uint32 c = 0; c < kLayers; ++c)
					middle[r] += implicit[(n * kLayers + r) * kLayers + c] * start[c];
			}
			Complex sum = 0.0;
			for (uint32 k = 0; k < kLayers; ++k)
			{
				const uint32 i = at * kLayers + k;
				const double slower = 1.0 / (1.0 + 2.0 * dt * (kSlowing[k] / kDay + share)), warming = 2.0 * dt * kWarming[k] / kDay;
				next.spin[i] = (before.spin[i] + 2.0 * dt * change.spin[i]) * slower;
				next.spread[i] = (2.0 * middle[k] - before.spread[i]) * slower;
				next.warmth[i] = before.warmth[i] + 2.0 * dt * (change.warmth[i] - kKappa * kUsual * (t.between[k] * sum * static_cast<double>(kLayers) + t.alpha[k] * middle[k]));
				next.warmth[i] = (next.warmth[i] + warming * goal[i]) / (1.0 + warming + 2.0 * dt * share);
				sum += middle[k] / static_cast<double>(kLayers);
			}
			next.pressure[at] = n == 0 ? now.pressure[at] : before.pressure[at] + 2.0 * dt * (change.pressure[at] - sum);
		}

	// Even and odd steps would drift apart (Robert, Asselin and Williams).
	constexpr double kFilter = 0.05, kPart = 0.53;
	const auto filter = [&](Wave& a, Wave& b, Wave& c) {
		for (size_t i = 0; i < b.size(); ++i)
		{
			const Complex off = kFilter * (a[i] - 2.0 * b[i] + c[i]);
			a[i] = b[i] + kPart * off;
			b[i] = c[i] + (kPart - 1.0) * off;
		}
	};
	filter(before.spin, now.spin, next.spin);
	filter(before.spread, now.spread, next.spread);
	filter(before.warmth, now.warmth, next.warmth);
	filter(before.pressure, now.pressure, next.pressure);
	seconds += dt;
}

std::vector<AirCell> Weather::Look() const
{
	const Tables& t = Table();
	Grid grid;
	ToGrid(now, grid);
	std::vector<AirCell> cells(static_cast<size_t>(kAcross) * kDown);
	for (uint32 j = 0; j < kDown; ++j)
	{
		const double* row = grid.Row(j);
		const auto field = [&](uint32 which, uint32 k) { return row + static_cast<size_t>(which * kLayers + k) * kAcross; };
		const double c = std::sqrt(1.0 - t.sine[j] * t.sine[j]), over = 1.0 / (kEarthRadius * c * c);
		for (uint32 i = 0; i < kAcross; ++i)
		{
			const double cosine = t.cosines[i], sine = t.sines[i];
			const auto wind = [&](uint32 k) {
				const double east = field(2, k)[i] / c, north = field(3, k)[i] / c;
				return ZNVector3(static_cast<float>(-sine * east - t.sine[j] * cosine * north), static_cast<float>(c * north), static_cast<float>(cosine * east - t.sine[j] * sine * north)); };
			AirCell& cell = cells[j * kAcross + i];
			constexpr uint32 kClouds = 3;
			cell.wind = wind(kClouds);
			cell.below = wind(kLayers - 1);
			// How fast the pressure on it falls, between the third layer and the fourth.
			double sum = 0.0;
			for (uint32 k = 0; k < kClouds; ++k)
				sum += (field(1, k)[i] + (field(2, k)[i] * field(5, 1)[i] + field(3, k)[i] * field(5, 2)[i]) * over) / kLayers;
			const double pressure = 1013.0 * std::exp(field(5, 0)[i]);
			const double blown = 0.5 * over * ((field(2, 2)[i] + field(2, 3)[i]) * field(5, 1)[i] + (field(3, 2)[i] + field(3, 3)[i]) * field(5, 2)[i]);
			cell.rising = static_cast<float>(3600.0 * pressure * (sum - Border(kClouds) * blown));
			const double warm = field(4, kLayers - 1)[i] + kUsual;
			// As if there were air in place of the land, 6.5 degrees warmer for each kilometre further down.
			const double height = std::max(heights[j * kAcross + i], 0.0);
			cell.pressure = static_cast<float>(pressure * std::exp(height / (kGas * (warm + 4.0 + 0.00325 * height / kGravity))));
		}
	}
	return cells;
}

std::vector<Weather::Mean> Weather::Means() const
{
	Grid grid;
	ToGrid(now, grid);
	std::vector<Mean> means(kDown);
	const std::vector<AirCell> cells = Look();
	for (uint32 j = 0; j < kDown; ++j)
	{
		const double c = std::sqrt(1.0 - Table().sine[j] * Table().sine[j]);
		for (uint32 i = 0; i < kAcross; ++i)
		{
			for (uint32 k = 0; k < kLayers; ++k)
			{
				means[j].east[k] += grid.Row(j)[static_cast<size_t>(2 * kLayers + k) * kAcross + i] / (c * kAcross);
				means[j].north[k] += grid.Row(j)[static_cast<size_t>(3 * kLayers + k) * kAcross + i] / (c * kAcross);
			}
			means[j].pressure += cells[j * kAcross + i].pressure / kAcross;
		}
	}
	return means;
}

double Weather::Energy() const
{
	Grid grid;
	ToGrid(now, grid);
	double sum = 0.0;
	for (uint32 j = 0; j < kDown; ++j)
		for (uint32 i = 0; i < kAcross; ++i)
			for (uint32 k = 0; k < kLayers; ++k)
			{
				const double u = grid.Row(j)[static_cast<size_t>(2 * kLayers + k) * kAcross + i], v = grid.Row(j)[static_cast<size_t>(3 * kLayers + k) * kAcross + i];
				sum += Table().weight[j] * 0.25 * (u * u + v * v) / ((1.0 - Table().sine[j] * Table().sine[j]) * kAcross * kLayers);
			}
	return sum;
}
