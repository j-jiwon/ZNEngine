#include "CloudAbove.h"
#include <algorithm>
#include <cmath>

using namespace ZNFramework;

namespace
{
    constexpr float kAbove = 2.27f;          // m over the feet. The doors are 2.5 m high
    constexpr float kClear = 2.17f;          // never nearer than that, when they jump
    constexpr float kStiff = 9.0f, kSoft = 0.62f, kKeepsUp = 0.55f;   // of the spring between them
    constexpr float kLongest = 1.0f / 60.0f; // s, of a step of the spring
    constexpr float kApart = 0.30f;          // m between places on the ground that get wet
    constexpr size_t kSpots = 24;

    // Goes to `to` by at most this much.
    float Towards(float from, float to, float by) { return from + std::clamp(to - from, -by, by); }
}

void CloudAbove::Update(const ZNVector3& feet, const ZNVector3& velocity, float seconds)
{
    const ZNVector3 over = feet + ZNVector3(0.0f, kAbove, 0.0f);
    if (!began || (over - at).Length() > 4.0f)
    {
        at = over;
        speed = ZNVector3();
        weather.trail.assign(LittleWeather::kTrail, over);
        weather.spots.clear();
        untilTrail = 0.0f;
        began = true;
    }
    for (float left = seconds; left > 0.0f; left -= kLongest)
    {
        const float step = (std::min)(left, kLongest);
        speed = speed + ((over - at) * (kStiff * kStiff) + (velocity * kKeepsUp - speed) * (2.0f * kSoft * kStiff)) * step;
        at = at + speed * step;
    }
    at.y = (std::max)(at.y, feet.y + kClear);

    weather.seconds += seconds;
    weather.there = Towards(weather.there, on ? 1.0f : 0.0f, seconds * 1.6f);
    weather.rain = Towards(weather.rain, on && kind == Kind::Rain ? 1.0f : 0.0f, seconds * 1.4f);
    weather.snow = Towards(weather.snow, on && kind == Kind::Snow ? 1.0f : 0.0f, seconds * 1.4f);
    weather.feet = feet;
    weather.velocity = speed;
    weather.cloud = at + ZNVector3(0.0f, 0.015f * std::sin(weather.seconds * 1.9f), 0.0f);

    // The places it was at, evenly in time: the first one is now.
    untilTrail += seconds;
    while (untilTrail >= LittleWeather::kTrailStep)
    {
        untilTrail -= LittleWeather::kTrailStep;
        weather.trail.insert(weather.trail.begin() + 1, at);
        weather.trail.resize(LittleWeather::kTrail);
    }
    weather.trail[0] = at;
    LeaveOnGround(seconds);
}

void CloudAbove::LeaveOnGround(float seconds)
{
    std::vector<LittleWeather::Spot>& spots = weather.spots;
    for (LittleWeather::Spot& spot : spots)
    {
        spot.wet = (std::max)(spot.wet - seconds / 9.0f, 0.0f);
        spot.white = (std::max)(spot.white - seconds / 14.0f, 0.0f);
    }
    std::erase_if(spots, [](const LittleWeather::Spot& spot) { return spot.wet <= 0.0f && spot.white <= 0.0f; });
    if (weather.there * (weather.rain + weather.snow) < 0.05f || weather.feet.y > 0.6f)
        return;

    const ZNVector3 here(at.x, weather.feet.y, at.z);
    const auto near = std::find_if(spots.begin(), spots.end(), [&](const LittleWeather::Spot& spot) { return (spot.at - here).LengthSq() < kApart * kApart; });
    if (near == spots.end())
    {
        if (spots.size() >= kSpots)
            spots.erase(spots.begin());   // the oldest
        spots.push_back({ here });
    }
    // All that is below the cloud gets more, not only the nearest.
    for (LittleWeather::Spot& spot : spots)
    {
        const float below = 1.0f - (std::min)((spot.at - here).Length() / 0.5f, 1.0f);
        spot.wet = (std::min)(spot.wet + below * weather.rain * seconds * 3.5f, 1.0f);
        spot.white = (std::min)(spot.white + below * weather.snow * seconds * 1.8f, 1.0f);
        if (weather.rain > 0.5f)   // rain takes the snow away
            spot.white = (std::max)(spot.white - below * seconds * 1.5f, 0.0f);
    }
}
