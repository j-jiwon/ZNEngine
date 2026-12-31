#pragma once
#include <vector>

// Sounds of the weather and of steps in snow, calculated from how they come about: many small bursts at
// random moments, and none of them with a pitch that can be heard. Another seed gives another one of the same kind.
namespace WeatherSounds
{
    // These two go round and round without a seam. Two with different seeds make left and right.
    std::vector<float> Rain(unsigned seed, float seconds);
    std::vector<float> NightWind(unsigned seed, float seconds);

    std::vector<float> Thunder(unsigned seed);
    std::vector<float> SnowStep(unsigned seed);
}
