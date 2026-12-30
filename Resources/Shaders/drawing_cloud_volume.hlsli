// The small cloud as a volume, for drawing_cloud.hlsli and drawing_cloud_solid.hlsli.
#include "drawing_weather.hlsli"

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

// Round caps next to each other, 1 in the middle of each and lower between them. One in each cell, not quite in its middle.
float Caps(float3 p)
{
    const float3 cell = floor(p - 0.5f);
    float nearest = 4.f;
    [unroll] for (int i = 0; i < 8; ++i)
    {
        const float3 at = floor(cell + float3(i & 1, (i >> 1) & 1, i >> 2) + 0.5f);
        const float3 own = float3(Hash(at.xy + 17.f * at.z), Hash(at.yz + 31.f * at.x + 5.f), Hash(at.zx + 23.f * at.y + 9.f));
        const float3 to = p - at - 0.5f - 0.55f * (own - 0.5f);
        nearest = min(nearest, dot(to, to));
    }
    return 1.f - nearest;
}

// Its surface when it is solid, as a heap of small round lumps, flat below. `lumps`: how much they stand out.
float OutsideOfLumps(float3 p, float now, float grow, float lumps)
{
    const float outside = Outside(p, now, grow);
    if (outside > 0.25f)
        return outside;
    return outside - lumps * 0.17f * (Caps(p * 3.7f + float3(0.f, -0.05f * now, 0.f)) - 0.55f) * smoothstep(-0.30f, -0.14f, p.y);
}

float Thickness(float3 p, float now, float grow, bool solid)
{
    if (solid)
        return saturate(0.5f - OutsideOfLumps(p, now, grow, 1.f) / 0.05f);
    const float outside = Outside(p, now, grow);
    if (outside > 0.14f)
        return 0.f;
    const float3 drift = p + float3(0.05f * now, -0.03f * now, 0.f);
    const float rough = 0.62f * Noise3(drift * 5.5f) + 0.38f * Noise3(drift * 12.f + 4.f) - 0.5f;
    return saturate((0.03f - outside - 0.24f * rough) / 0.13f);
}

struct Cloud
{
    float4 color;       // a: how much of what is behind it is hidden
    float  distance;    // to where half of that is, 0 when there is less
};

// Looks through it up to `farthest`, starting `jitter` steps later.
Cloud LookThrough(float3 way, float farthest, float now, float steps, float jitter, bool solid)
{
    Cloud seen = (Cloud)0;
    // The part of the way that is near it.
    const float3 from = (cameraPosition - cloud) / cloudSize;
    const float  middle = -dot(from, way), away2 = dot(from, from) - middle * middle, reach = 1.12f;
    if (away2 > reach * reach || middle < 0.f)
        return seen;
    const float half_ = sqrt(reach * reach - away2), first = max(middle - half_, 0.05f);
    const float last = min(middle + half_, farthest / cloudSize), step_ = 2.f * half_ / steps;
    const float grow = smoothstep(0.f, 1.f, cloudThere) * 0.75f + 0.25f, whole = saturate(cloudThere * 1.6f);

    float  left = 1.f;
    float3 sum = 0.f;
    const float gloom = 0.35f * rain + 0.28f * storm;
    [loop] for (float at = first + step_ * jitter; at < last && left > 0.02f; at += step_)
    {
        const float3 p = from + way * at;
        const float  thick = Thickness(p, now, grow, solid);
        if (thick <= 0.f)
            continue;
        // Darker the more of it is towards the sun, and below.
        const float toLight = Thickness(p + toSun * 0.13f, now, grow, solid) + 0.8f * saturate(0.10f - Outside(p + toSun * 0.28f, now, grow));
        const float light = saturate(exp(-1.1f * toLight) * 0.75f + 0.30f + 0.55f * p.y);
        float3 color = lerp(float3(0.47f, 0.51f, 0.59f), float3(0.985f, 0.985f, 0.99f), light) * (1.f - gloom * (1.f - 0.45f * light));
        // Lightning lights it from within, below.
        color = lerp(color, float3(0.93f, 0.93f, 1.f), flash * saturate(0.75f - 1.6f * p.y));
        const float gone = left * (1.f - exp(-9.f * thick * step_ * 2.2f));
        const float before = (1.f - left) * whole, after = (1.f - left + gone) * whole;
        if (before < 0.5f && after >= 0.5f)
            seen.distance = (at - step_ * (after - 0.5f) / (after - before)) * cloudSize;
        sum += color * gone;
        left -= gone;
    }
    seen.color = float4(sum / max(1.f - left, 1e-3f), (1.f - left) * whole);
    return seen;
}

// ---- Sun and rainbow -----------------------------------------------------------------------------------

float SunSize() { return 0.15f * sun * (1.f + 0.6f * sun * (1.f - sun)); }   // swings a little over it when it comes

// Where the way goes through the upright plane of the rainbow, an arch around the sun above the head: x from its left end to
// its right one, y from its inside to its outside, both 0..1 there. z: how far away.
float3 OnRainbow(float3 way)
{
    const float3 behind = normalize(float3(cameraForward.x, 0.f, cameraForward.z));
    const float3 middle = cloud - float3(0.f, 0.04f, 0.f) + 0.06f * behind;
    const float  ahead = dot(way, behind), away = dot(middle - cameraPosition, behind) / (ahead > 0.01f ? ahead : 0.01f);
    const float3 from = cameraPosition + way * away - middle;
    const float2 at = float2(dot(from, float3(behind.z, 0.f, -behind.x)), from.y);
    return float3((atan2(at.x, at.y) + 1.57f) / 3.14f, (length(at) - 0.35f) / 0.19f, away);
}
bool IsOnRainbow(float3 at) { return at.x > 0.f && at.x < rainbow && at.y > 0.f && at.y < 1.f && at.z > 0.1f; }

// All of it at one depth.
int StyleOfCloud(float3 way) { return StyleAt(cameraPosition + way * dot(cloud - cameraPosition, way)); }
