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
    constexpr float kRainbow = 14.0f;        // s

    // Goes to `to` by at most this much.
    float Towards(float from, float to, float by) { return from + std::clamp(to - from, -by, by); }
}

void CloudAbove::Update(const ZNVector3& feet, const ZNVector3& velocity, const ZNVector3& across, float seconds)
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
    const bool rains = kind == Kind::Rain || kind == Kind::Thunder;
    if (on && kind == Kind::Sun && weather.rain > 0.3f)   // after the rain
        rainbowLeft = kRainbow;
    rainbowLeft = on && kind == Kind::Sun ? (std::max)(rainbowLeft - seconds, 0.0f) : 0.0f;
    weather.there = Towards(weather.there, on && kind != Kind::Sun ? 1.0f : 0.0f, seconds * 1.6f);
    weather.sun = Towards(weather.sun, on && kind == Kind::Sun && weather.there < 0.4f ? 1.0f : 0.0f, seconds * 1.8f);
    weather.rainbow = Towards(weather.rainbow, rainbowLeft > 0.0f && weather.sun > 0.8f ? 1.0f : 0.0f, seconds * (rainbowLeft > 0.0f ? 0.7f : 1.2f));
    weather.storm = Towards(weather.storm, on && kind == Kind::Thunder ? 1.0f : 0.0f, seconds * 1.4f);
    weather.rain = Towards(weather.rain, on && rains ? 1.0f : 0.0f, seconds * 1.4f);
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
    Thunder(across, seconds);

    // Snow stays on the head while they stand or walk, and is shaken off when they run.
    const float pace = std::sqrt(velocity.x * velocity.x + velocity.z * velocity.z);
    const float falls = 0.04f + 0.07f * pace + 0.9f * weather.rain + 0.35f * weather.sun;
    weather.onBody = std::clamp(weather.onBody + seconds * (weather.snow * 0.24f - (weather.snow > 0.5f && pace < 3.0f ? 0.0f : falls)), 0.0f, 1.0f);
}

float CloudAbove::Random() { return static_cast<float>(random() - random.min()) / static_cast<float>(random.max() - random.min()); }

void CloudAbove::Thunder(const ZNVector3& across, float seconds)
{
    hasStruck = false;
    for (DrawingMarks::Word& word : words)
        word.age += seconds;
    std::erase_if(words, [](const DrawingMarks::Word& word) { return word.age >= word.lasts; });

    weather.sinceStrike += seconds;
    if (weather.storm < 0.9f)
        untilStrike = 0.4f;
    else if ((untilStrike -= seconds) <= 0.0f)
    {
        // A small one that stays above the head, left or right of the middle.
        const float side = Random() < 0.5f ? -1.0f : 1.0f;
        toStrike = across * (side * (0.08f + 0.14f * Random())) + ZNVector3(across.z, 0.0f, -across.x) * 0.22f + ZNVector3(0.0f, -0.35f, 0.0f);
        ++weather.strikes;
        weather.sinceStrike = 0.0f;
        untilStrike = 1.8f + 3.2f * Random();
        hasStruck = true;
        words.push_back({ DrawingMarks::Sound::Bam, weather.cloud + across * (side * 0.62f) + ZNVector3(0.0f, -0.10f, 0.0f), 0.13f, 0.35f * (Random() - 0.5f), 0.0f, 0.8f });
    }
    weather.strike = weather.cloud + toStrike;
    // Twice, as it often does, and then it fades.
    const float t = weather.sinceStrike;
    weather.flash = t < 0.06f ? 1.0f : t < 0.11f ? 0.35f : t < 0.18f ? 1.0f : std::exp(-(t - 0.18f) / 0.10f);
    if (weather.flash < 0.01f)
        weather.flash = 0.0f;
}

void CloudAbove::LeaveOnGround(float seconds)
{
    std::vector<LittleWeather::Spot>& spots = weather.spots;
    for (LittleWeather::Spot& spot : spots)
    {
        spot.wet = (std::max)(spot.wet - seconds * (1.0f + 1.5f * weather.sun) / 9.0f, 0.0f);
        spot.white = (std::max)(spot.white - seconds * (1.0f + 3.0f * weather.sun) / 14.0f, 0.0f);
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
