// A small cloud, its shade, and what came down from it on the ground (LittleWeather).
#include "fullscreen.hlsli"
#include "drawing_weather.hlsli"

struct Spot { float4 at; float4 look; };   // look: wet, white
StructuredBuffer<Spot> spots : register(t5);

static const int   PUFFS = 9;
static const float FLAT = 0.42f;           // as high as it is wide
// Round parts of it, for one that is 1 wide to each side.
static const float4 PUFF[PUFFS] =
{
    float4(-0.62f, -0.05f,  0.02f, 0.27f), float4(-0.32f,  0.07f,  0.14f, 0.32f), float4(0.02f,  0.16f, -0.03f, 0.36f),
    float4( 0.36f,  0.06f,  0.10f, 0.31f), float4( 0.66f, -0.07f, -0.02f, 0.25f), float4(-0.28f, -0.02f, -0.24f, 0.30f),
    float4( 0.24f, -0.02f, -0.25f, 0.31f), float4( 0.08f, -0.06f,  0.30f, 0.29f), float4(-0.02f, -0.08f, 0.00f, 0.34f),
};

float Noise3(float3 p)
{
    const float layer = floor(p.y), t = frac(p.y), s = t * t * (3.f - 2.f * t);
    return lerp(Noise(p.xz + 37.17f * layer), Noise(p.xz + 37.17f * (layer + 1.f)), s);
}

// From the middle of the cloud, 1 is as far as it is wide to one side. Below 0 inside.
float Outside(float3 p, float now, float grow)
{
    p.x += 0.10f * cloudWay.x * p.y;       // the lower side stays behind
    p.z += 0.10f * cloudWay.z * p.y;
    float sum = 0.f;
    [unroll] for (int i = 0; i < PUFFS; ++i)
    {
        const float3 middle = PUFF[i].xyz * grow + 0.018f * sin(now * (1.1f + 0.17f * i) + float3(i, 2.f * i, 3.f * i));
        sum += exp(-14.f * (length(p - middle) - PUFF[i].w * grow * (1.f + 0.04f * sin(now * 1.7f + 2.4f * i))));
    }
    const float smooth_ = -log(sum) / 14.f;
    return max(smooth_, -0.26f - p.y + 0.05f * grow);   // flat below
}

float Thickness(float3 p, float now, float grow)
{
    const float outside = Outside(p, now, grow);
    if (outside > 0.14f)
        return 0.f;
    const float3 drift = p + float3(0.05f * now, -0.03f * now, 0.f);
    const float rough = 0.62f * Noise3(drift * 5.5f) + 0.38f * Noise3(drift * 12.f + 4.f) - 0.5f;
    return saturate((0.03f - outside - 0.24f * rough) / 0.13f);
}

float4 RealCloud(Seen seen, float2 pixel)
{
    // The part of the way that is near it.
    const float3 from = (cameraPosition - cloud) / cloudSize;
    const float  middle = -dot(from, seen.way), away2 = dot(from, from) - middle * middle, reach = 1.12f;
    if (away2 > reach * reach || middle < 0.f)
        return 0.f;
    const float half_ = sqrt(reach * reach - away2), first = max(middle - half_, 0.05f);
    const float last = min(middle + half_, seen.distance / cloudSize), step_ = 2.f * half_ / 30.f;
    const float grow = smoothstep(0.f, 1.f, cloudThere) * 0.75f + 0.25f;

    float  left = 1.f;
    float3 sum = 0.f;
    const float gloom = 0.35f * rain;
    [loop] for (float at = first + step_ * PixelNoise(pixel); at < last && left > 0.02f; at += step_)
    {
        const float3 p = from + seen.way * at;
        const float  thick = Thickness(p, seconds, grow);
        if (thick <= 0.f)
            continue;
        // Darker the more of it is towards the sun, and below.
        const float toLight = Thickness(p + toSun * 0.13f, seconds, grow) + 0.8f * saturate(0.10f - Outside(p + toSun * 0.28f, seconds, grow));
        const float light = saturate(exp(-1.1f * toLight) * 0.75f + 0.30f + 0.55f * p.y);
        const float3 color = lerp(float3(0.47f, 0.51f, 0.59f), float3(0.985f, 0.985f, 0.99f), light) * (1.f - gloom * (1.f - 0.45f * light));
        const float gone = left * (1.f - exp(-9.f * thick * step_ * 2.2f));
        sum += color * gone;
        left -= gone;
    }
    const float there = (1.f - left) * saturate(cloudThere * 1.6f);
    return float4(sum / max(1.f - left, 1e-3f), there);
}

// Wet or white ground, and the shade of the cloud.
float4 Below(Seen seen)
{
    if (IsEmpty(seen) || length(seen.at.xz - cloud.xz) > 14.f)
        return 0.f;
    float4 color = 0.f;
    if (seen.normal.y > 0.9f && seen.at.y < below.y + 0.4f)
    {
        float wet = 0.f, white = 0.f;
        [loop] for (int i = 0; i < (int)spotCount; ++i)
        {
            const float away = length(seen.at.xz - spots[i].at.xz) / (1.15f * cloudSize);
            wet = max(wet, spots[i].look.x * saturate(1.45f - away * away * 1.25f));
            white = max(white, spots[i].look.y * saturate(1.45f - away * away * 1.25f));
        }
        const float pixel = 2.f * halfView.y / size.y * seen.distance;
        const float rough = Fbm(seen.at.xz * 9.f, pixel * 9.f) + 0.4f * Fbm(seen.at.xz * 60.f, pixel * 60.f);
        const float isWet = smoothstep(0.30f, 0.62f, wet + 0.35f * rough), isWhite = smoothstep(0.36f, 0.60f, white + 0.55f * rough);
        // Water shows the bright sky when seen from the side.
        const float slant = pow(1.f - saturate(-seen.way.y), 5.f);
        color = float4(lerp(float3(0.10f, 0.11f, 0.13f), float3(0.72f, 0.75f, 0.80f), 0.55f * slant), 0.50f * isWet);
        const float3 snowColor = float3(0.93f, 0.95f, 0.99f) - 0.10f * saturate(-rough * 2.f);
        color = float4(lerp(color.rgb, snowColor, isWhite), lerp(color.a, 0.95f, isWhite));
    }
    // Less light below it.
    const float aside = length(seen.at.xz - cloud.xz) / cloudSize;
    const float shade = 0.20f * cloudThere * smoothstep(1.35f, 0.5f, aside) * step(seen.at.y, cloud.y - 0.2f);
    const float all = color.a + shade * (1.f - color.a);
    return float4(color.rgb * color.a / max(all, 1e-3f), all);
}

float4 PS_Main(VS_OUT input) : SV_Target
{
    const Seen   seen = Look(input.pos.xy);
    const float4 behind = Below(seen), front = cloudThere > 0.01f ? RealCloud(seen, input.pos.xy) : 0.f;
    const float  all = front.a + behind.a * (1.f - front.a);
    if (all < 0.004f)
        discard;
    return float4((front.rgb * front.a + behind.rgb * behind.a * (1.f - front.a)) / all, all);
}
