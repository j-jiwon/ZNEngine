#include "noise.hlsli"

// The net of light that waves throw on what is below them: bright where the edges of slowly moving
// cells meet. 1 on average.
float LightNet(float2 p, float time)
{
    const float2 cell = floor(p), f = frac(p);
    float nearest = 8.f, second = 8.f;
    [unroll] for (int y = -1; y <= 1; ++y)
    [unroll] for (int x = -1; x <= 1; ++x)
    {
        const float2 other = float2(x, y);
        const float2 middle = other + 0.5f + 0.42f * sin(time * 0.9f + 6.2831853f * Hash2(cell + other)) - f;
        const float away = dot(middle, middle);
        if (away < nearest) { second = nearest; nearest = away; }
        else second = min(second, away);
    }
    return exp(-7.f * (sqrt(second) - sqrt(nearest)));
}

float Caustics(float2 at, float time)
{
    const float2 bent = at + 0.12f * float2(sin(at.y * 2.3f + time * 0.7f), sin(at.x * 2.7f - time * 0.6f));
    const float net = LightNet(bent * 1.9f, time) * 0.65f + LightNet(bent.yx * 2.9f + 7.f, time * 1.2f) * 0.35f;
    return 0.55f + 1.25f * net * net + 0.6f * net;
}

// What is left of each color after a metre. The strongest color of the water goes furthest.
float3 WaterLoss(float3 color, float density)
{
    const float3 shade = color / max(max(color.r, max(color.g, color.b)), 1e-3f);
    return density * (1.05f - 0.95f * shade);
}
