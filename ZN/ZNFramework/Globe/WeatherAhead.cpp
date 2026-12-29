#include "WeatherAhead.h"

using namespace ZNFramework;

namespace
{
	constexpr size_t kMostAhead = 24;
	constexpr double kDay = 86400.0;
}

WeatherAhead::WeatherAhead(const ClimateYear& year, double days, const WeatherConditions& given) : climate(year), conditions(given), day(days)
{
	thread = std::thread([this] { Run(); });
}

WeatherAhead::~WeatherAhead()
{
	{
		const std::lock_guard guard(lock);
		isOver = true;
	}
	wake.notify_all();
	thread.join();
}

void WeatherAhead::SetDay(double days)
{
	const std::lock_guard guard(lock);
	day = days;
}

bool WeatherAhead::Take(std::vector<AirCell>& hour)
{
	{
		const std::lock_guard guard(lock);
		if (hours.empty())
			return false;
		hour = std::move(hours.front());
		hours.pop_front();
	}
	wake.notify_all();
	return true;
}

void WeatherAhead::Run()
{
	Weather weather(climate.GetGround(), conditions);
	double warmedFor = -1e9;
	for (;;)
	{
		double now;
		{
			std::unique_lock guard(lock);
			wake.wait(guard, [&] { return isOver || hours.size() < kMostAhead; });
			if (isOver)
				return;
			now = day;
		}
		if (std::fabs(now - warmedFor) >= 1.0)
		{
			weather.SetClimate(climate.All(now));
			warmedFor = now;
		}
		for (const double until = weather.GetSeconds() + kHour; weather.GetSeconds() < until;)
			weather.Step();
		if (weather.GetSeconds() <= kDaysAlone * kDay)
			continue;
		std::vector<AirCell> hour = weather.Look();
		const std::lock_guard guard(lock);
		hours.push_back(std::move(hour));
	}
}
