// The air around the Earth, seen from inside or outside. Everything in radii of the Earth, around its middle.
// The light is scattered once: blue by the air itself, white by dust near the ground.

cbuffer cbGlobe : register(b0)
{
    row_major float4x4 viewProjection;   // of an eye at (0, 0, 0)
    float3 eye;    float nightLights;    // in radii of the Earth
    float3 sun;    float showPatches;
    float closeness;                     // 1 near the ground
    float seconds, cloudiness;
    float diving;                        // 1: close to the sea or in it, the ground is that below it
    float3 above; float altitude;        // from the middle of the Earth to the eye; metres above the sea
    float3 waveEye; float sinceUnder;    // the eye, for the waves; seconds since it went under
    float3 moon; float moonRadius;       // from the middle of the Earth, both in radii of the Earth
    float sunRadius, sunDisc;            // as an angle; 1: the sky draws it
    float seasons, showWarmth;           // 1: snow, ice and bare trees; 1: colors for the temperature instead
    float weather, hourShare;            // 1: the clouds are the calculated ones; how much of the hour between them is over
    float weatherHours, padding9;        // for their edges
};

static const float kEarth   = 6371.f;            // km
static const float kAirTop  = 80.f / kEarth;
static const float kAirFall = 8.f / kEarth;      // where there is a third left
static const float kDustFall = 1.2f / kEarth;
static const float3 kAirScatter  = float3(5.8e-3f, 13.5e-3f, 33.1e-3f) * kEarth;
static const float  kDustScatter = 3.0e-3f * kEarth;
static const float  kSunlight = 5.f;

// How much is at these places, from there on out to space towards the sun.
float2 AirTowardsSun(float3 at, float3 sun)
{
    const float along = dot(at, sun);
    const float3 aside = at - sun * along;
    const float far = sqrt(max((1.f + kAirTop) * (1.f + kAirTop) - dot(aside, aside), 0.f)) - along;
    float2 sum = 0.f;
    const int kSteps = 6;
    [unroll] for (int i = 0; i < kSteps; ++i)
    {
        // Closer together at the start, where the air is thicker.
        const float a = float(i) / kSteps, b = float(i + 1) / kSteps;
        const float height = max(length(at + sun * far * (0.5f * (a * a + b * b))) - 1.f, 0.f);
        sum += exp(-height / float2(kAirFall, kDustFall)) * far * (b * b - a * a);
    }
    return sum;
}

float3 LossIn(float2 air)
{
    return exp(-(kAirScatter * air.x + 1.1f * kDustScatter * air.y));
}

// How much of the sun can be seen from there past the Moon. Must match SunLeft in SolarSystem.cpp.
float SunLeft(float3 at, float3 sun)
{
    const float3 toMoon = moon - at;
    const float away = length(toMoon);
    const float apart = length(cross(toMoon, sun)) / away, size = moonRadius / away;
    const float least = abs(size - sunRadius);
    const float share = saturate((size + sunRadius - apart) / (size + sunRadius - least));
    return dot(toMoon, sun) < 0.f ? 1.f : 1.f - min(size * size / (sunRadius * sunRadius), 1.f) * share * share * (3.f - 2.f * share);
}

// What is left of the sunlight there. Nothing in the shadow of the Earth.
float3 SunlightAt(float3 at, float3 sun)
{
    const float along = dot(at, sun);
    const float beside = length(at - sun * along) - 1.f;
    const float shadow = along > 0.f ? 1.f : smoothstep(-0.002f, 0.002f, beside);
    return shadow > 0.f ? shadow * SunLeft(at, sun) * LossIn(AirTowardsSun(at, sun)) : 0.f;
}

// The light of the air between the eye and what is `distance` away. `left`: how much of what is behind
// comes through.
float3 AirLight(float3 eye, float3 way, float distance, float3 sun, out float3 left)
{
    left = 1.f;
    const float along = dot(eye, way);
    const float3 aside = eye - way * along;
    const float inside = (1.f + kAirTop) * (1.f + kAirTop) - dot(aside, aside);
    if (inside <= 0.f)
        return 0.f;
    const float from = max(-along - sqrt(inside), 0.f);
    const float to = min(-along + sqrt(inside), distance);
    if (to <= from)
        return 0.f;

    const int kSteps = 16;
    const float size = (to - from) / kSteps;
    float2 passed = 0.f;
    float3 air = 0.f, dust = 0.f;
    [loop] for (int i = 0; i < kSteps; ++i)
    {
        const float3 at = eye + way * (from + size * (i + 0.5f));
        const float2 here = exp(-max(length(at) - 1.f, 0.f) / float2(kAirFall, kDustFall)) * size;
        const float3 light = SunlightAt(at, sun) * LossIn(passed + 0.5f * here);
        passed += here;
        air += here.x * light;
        dust += here.y * light;
    }
    left = LossIn(passed);

    const float turn = dot(way, sun);
    const float g = 0.76f;
    const float airPhase = 0.0596831f * (1.f + turn * turn);
    const float dustPhase = 0.0795775f * (1.f - g * g) / pow(max(1.f + g * g - 2.f * g * turn, 1e-4f), 1.5f);
    return kSunlight * (air * kAirScatter * airPhase + dust * kDustScatter * dustPhase);
}
