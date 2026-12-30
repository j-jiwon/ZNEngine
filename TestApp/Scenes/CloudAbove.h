#pragma once
#include <ZNFramework.h>
#include "ZNFramework/Graphics/LittleWeather.h"

// A small cloud that follows somebody a little late, 1 m wide, with weather of its own.
class CloudAbove
{
public:
    enum class Kind { Rain, Snow };

    void Update(const ZNFramework::ZNVector3& feet, const ZNFramework::ZNVector3& velocity, float seconds);
    void Reset() { began = false; }   // starts right above them

    const ZNFramework::LittleWeather& Get() const { return weather; }

    bool on = true;
    Kind kind = Kind::Rain;

private:
    void LeaveOnGround(float seconds);

    ZNFramework::LittleWeather weather;
    ZNFramework::ZNVector3 at, speed;   // without the slow up and down
    float untilTrail = 0.0f;            // s
    bool  began = false;
};
