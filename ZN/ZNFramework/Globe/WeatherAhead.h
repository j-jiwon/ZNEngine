#pragma once
#include "Weather.h"
#include <condition_variable>
#include <deque>
#include <mutex>
#include <thread>

namespace ZNFramework
{
	// Calculates the weather on a thread of its own, a few hours ahead of what is shown.
	class WeatherAhead
	{
	public:
		static constexpr double kHour = 3600.0;
		static constexpr int    kDaysAlone = 18;     // before the first hour is given out: at first there is no wind
		static constexpr int    kHoursFirst = 200;   // of those that are given out: clouds need them to come together

		// Both must stay until this is gone.
		WeatherAhead(const ClimateYear& climate, double days, const WeatherConditions& conditions = {});
		~WeatherAhead();

		void SetDay(double days);                    // of the climate, see Earth.h. The weather itself goes on from where it is
		bool Take(std::vector<AirCell>& hour);       // the next one. False: not there yet

	private:
		void Run();

		const ClimateYear&               climate;
		WeatherConditions                conditions;
		std::mutex                       lock;
		std::condition_variable          wake;
		std::deque<std::vector<AirCell>> hours;
		double                           day = 0.0;
		bool                             isOver = false;
		std::thread                      thread;     // last: it uses all of the others
	};
}
