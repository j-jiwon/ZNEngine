#pragma once
#include <ZNFramework.h>
#include "ZNFramework/Graphics/DrawingMarks.h"
#include "ZNFramework/Graphics/LittleWeather.h"
#include <random>

// A small cloud that follows somebody a little late, 1 m wide, with weather of its own. Or a small sun.
class CloudAbove
{
public:
    enum class Kind { Rain, Snow, Thunder, Sun };

    // `across`: to the right as seen. Lightning comes out on the side of the eye.
    void Update(const ZNFramework::ZNVector3& feet, const ZNFramework::ZNVector3& velocity, const ZNFramework::ZNVector3& across, float seconds);
    void Reset() { began = false; }   // starts right above them

    const ZNFramework::LittleWeather& Get() const { return weather; }
    bool HasStruck() const { return hasStruck; }   // lightning, in the last Update
    // What it says about that.
    const std::vector<ZNFramework::DrawingMarks::Word>& GetWords() const { return words; }

    bool on = true;
    Kind kind = Kind::Rain;

private:
    void LeaveOnGround(float seconds);
    void Thunder(const ZNFramework::ZNVector3& across, float seconds);
    float Random();   // 0..1

    ZNFramework::LittleWeather weather;
    ZNFramework::ZNVector3 at, speed;   // without the slow up and down
    float untilTrail = 0.0f;            // s
    float untilStrike = 0.0f;           // s
    ZNFramework::ZNVector3 toStrike;    // from the cloud
    float rainbowLeft = 0.0f;           // s
    bool  hasStruck = false;
    std::vector<ZNFramework::DrawingMarks::Word> words;
    std::minstd_rand random;
    bool  began = false;
};
