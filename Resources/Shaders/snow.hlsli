// What falling snow and its haze share: how light reaches a point in the air. See Graphics/Effects/ZNSnowfall.

// Must match SnowConstants in ZNSnowfall.cpp.
cbuffer cbSnow : register(b0)
{
    row_major float4x4 viewProjection;
    row_major float4x4 fall;              // looks along the way it falls
    float3 eye;    int   spots;
    float3 right;  float pixel;           // how large one is, 1 m away
    float3 up;     float time;            // s, starts again after 64
    float3 middle; float haze;            // of the box it falls in
    float3 size;   float ambient;
    float3 drift;  float snowPadding;     // m, how far it has come
    float3 sunDirection; float sunIntensity;
    float3 sunColor;     float snowPadding2;
};

#include "spot_light.hlsli"
StructuredBuffer<SpotLightRows> spotLights : register(t5);
TextureCubeArray spotShadows : register(t6);

SamplerComparisonState shadowSampler : register(s1);

// Less towards the sides and the top of the box.
float InBox(float3 at)
{
    const float3 left = 0.5f * size - abs(at - middle);
    const float high = middle.y + 0.5f * size.y - at.y;
    return saturate(min(left.x, left.z) / 0.8f) * saturate(high / 3.f);
}

// Ice lets most of the light go on in nearly the same direction: against the light it is brightest. 1 on average.
float Scatter(float turn)
{
    const float g = 0.7f;
    return 0.6f + 0.4f * min((1.f - g * g) / pow(abs(1.f + g * g - 2.f * g * turn), 1.5f), 8.f);
}

// From one spotlight, towards the eye.
float3 SpotLightAt(SpotLightData light, float3 at, float3 toEye)
{
    const float3 away = at - light.position;
    const float  distance = max(length(away), 0.01f);
    const float3 ray = away / distance;
    float strength = saturate((dot(ray, normalize(light.direction)) - light.outerCutoff) / max(light.innerCutoff - light.outerCutoff, 1e-4f));
    strength *= light.intensity / (light.attenuationConstant + light.attenuationLinear * distance + light.attenuationQuadratic * distance * distance);
    [branch] if (light.shadow >= 0 && strength > 0.f)
    {
        const float  deep = max(dot(away, light.direction), kSpotNear);
        const float2 place = float2(dot(away, light.right), dot(away, light.up)) / (deep * light.spread);
        const float  scale = light.range / (light.range - kSpotNear);
        strength *= SpotFade(light, distance) * spotShadows.SampleCmpLevelZero(shadowSampler, InSpotShadow(light.shadow, place), scale * (1.f - kSpotNear / deep));
    }
    return light.color * strength * Scatter(dot(ray, toEye));
}
