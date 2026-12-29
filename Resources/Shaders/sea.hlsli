// The sea: its surface from above and from below, and what is in it. For globe.hlsli and globe_sea.hlsli, which
// draw the same picture together: the one the bottom and the land, the other where there is none.
#include "atmosphere.hlsli"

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
};

float Random(int3 cell)
{
    const uint3 c = uint3(cell & 63);
    uint h = c.x * 73856093u ^ c.y * 19349663u ^ c.z * 83492791u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return float((h ^ (h >> 16)) & 0xffffu) / 65535.f;
}

// How steep random hills are there (xyz) and how high (w, 0 to 1), the same again after 64 cells in every direction.
float4 Hills(float3 at)
{
    const float3 cell = floor(at), f = at - cell;
    const float3 u = f * f * f * (f * (f * 6.f - 15.f) + 10.f), du = 30.f * f * f * (f * (f - 2.f) + 1.f);
    const int3 c = int3(cell);
    const float a = Random(c), b = Random(c + int3(1, 0, 0)), d = Random(c + int3(0, 1, 0)), e = Random(c + int3(1, 1, 0));
    const float g = Random(c + int3(0, 0, 1)), h = Random(c + int3(1, 0, 1)), k = Random(c + int3(0, 1, 1)), l = Random(c + int3(1, 1, 1));
    const float4 x = lerp(float4(a, d, g, k), float4(b, e, h, l), u.x);   // along x, at each corner of y and z
    const float4 dx = float4(b, e, h, l) - float4(a, d, g, k);
    const float2 y = lerp(x.xz, x.yw, u.y);
    return float4(du * float3(lerp(lerp(dx.x, dx.y, u.y), lerp(dx.z, dx.w, u.y), u.z), lerp(x.y - x.x, x.w - x.z, u.z), y.y - y.x), lerp(y.x, y.y, u.z));
}

// Waves of the sea: how it slants there. All of them are the same again after 4096 m in every direction and
// 600 s, so that there is no seam. `flattened`: the slant (squared) of those smaller than a pixel.
float3 WaveSlant(float3 at, float pixel, out float flattened)
{
    static const float3 kWays[8] = { float3(1, 0, 1), float3(-1, 1, 0), float3(0, -1, 1), float3(1, 1, -1), float3(-1, 0, 1), float3(1, -1, 0), float3(0, 1, 1), float3(-1, -1, 0) };
    float3 slant = 0.f;
    flattened = 0.f;
    float size = 64.f, steep = 0.03f;   // of the largest waves; the smaller ones are steeper
    [unroll] for (int i = 0; i < 8; ++i)
    {
        const float seen = saturate(1.5f - 3.f * pixel / size);
        [branch] if (seen > 0.f)
        {
            // Large waves run faster, as on deep water.
            const float around = 64.f * size, speed = max(round(1.2f * sqrt(size) * 600.f / around), 1.f) * around / 600.f;
            slant += steep * seen * Hills((at + kWays[i] * speed * seconds) / size + 0.37f * i).xyz;
        }
        flattened += 0.3f * steep * steep * (1.f - seen * seen);
        size *= 0.5f;
        steep *= 1.15f;
    }
    return slant;
}


// What a metre of water takes away: of a beam of light, and of all the light from above. Red goes first.
static const float3 kBeamLoss = float3(0.24f, 0.068f, 0.055f);
static const float3 kDayLoss = float3(0.20f, 0.052f, 0.028f);
static const float3 kDeepSea = float3(0.010f, 0.032f, 0.060f);   // of the light of the day, seen from above

struct Day { float height; float3 beam, sky, night; };   // of the sun; its light, that of the sky and a little by night

Day DayAt(float3 up)
{
    Day day;
    day.height = dot(up, sun);
    day.beam = 3.0f * SunlightAt(up * 1.00002f, sun);
    day.sky = 0.12f * smoothstep(-0.12f, 0.25f, day.height) * float3(0.7f, 0.85f, 1.1f);
    day.night = float3(0.010f, 0.015f, 0.024f) * (1.f + 9.f * closeness);   // so that the ground is not lost entirely
    return day;
}

// Metres to the surface of the sea, along a line from the eye. Negative: it does not get there.
float DistanceToSea(float3 way, float height)
{
    // Not in radii of the Earth: a metre would be lost.
    const float along = (kEarth * 1000.f + height) * dot(way, above);
    const float product = height * (2000.f * kEarth + height);
    const float inside = along * along - product;
    if (inside < 0.f)
        return -1.f;
    if (height >= 0.f)
        return along < 0.f ? product / (-along + sqrt(inside)) : -1.f;
    return along > 0.f ? -product / (along + sqrt(inside)) : -along + sqrt(inside);
}

// `color` is that of the water, already lit. `away`: from the eye to the surface.
float3 SeaFromAbove(float3 color, float3 up, float3 way, float3 wave, float pixel, Day day, float shadow, float sea)
{
    float flattened;
    const float3 slant = WaveSlant(wave, pixel, flattened);
    const float3 water = normalize(up - (slant - up * dot(slant, up)));
    const float facing = saturate(-dot(water, way));
    // From the side the waves hide the flattest places, so it is never a full mirror.
    const float mirror = 0.02f + 0.6f * pow(1.f - facing, 5.f);
    color += sea * mirror * (day.sky * 2.f - color * 0.5f);

    const float3 middle = normalize(sun - way);
    const float straight = saturate(dot(water, middle));
    const float rough = 0.02f + flattened;
    const float spread = exp((1.f - 1.f / max(straight * straight, 1e-4f)) / rough) / (3.1416f * rough * pow(max(straight, 0.05f), 4.f));
    return color + sea * day.beam * 3.1416f * shadow * 0.022f * min(spread, 40.f) / (4.f * max(facing, 0.15f)) * saturate(day.height * 8.f);
}

// The air between the eye and the ground.
float3 ThroughAir(float3 color, float3 up, float3 way, float distance)
{
    float3 left;
    float3 air = AirLight(eye, way, distance, sun, left);
    // Straight down less than there would be: eyes get used to it, and forests stay green.
    const float slant = 1.f + min(dot(up, way), 0.f);
    const float share = lerp(0.4f, 1.f, slant * slant);
    return color * lerp(1.f, left, share) + air * share;
}

// ---- In the water

// Which part of the picture is under water while the eye goes through the surface: above 0 it is not. In metres,
// at a glass a metre in front of the eye.
float AtGlass(float3 way)
{
    float height = altitude;
    [branch] if (abs(altitude) < 2.5f)
    {
        const float3 at = waveEye + way;
        const float wave = 0.8f * (Hills(at / 4.f + float3(0.f, 0.25f, 0.15f) * seconds).w - 0.5f) + 0.25f * (Hills(at - float3(0.7f, 0.f, 0.5f) * seconds).w - 0.5f);
        height += dot(way, above) - wave;
    }
    return height;
}

// The edge of the water on the glass: it bends the light, so there is a dark line with a bright one below.
float3 EdgeAtGlass(float3 color, float height)
{
    const float width = max(fwidth(height), 1e-5f) * 3.f + 0.012f;
    const float dark = 1.f - smoothstep(0.f, width, abs(height)), bright = 1.f - smoothstep(0.f, width, abs(height + 1.6f * width));
    return color * (1.f - 0.65f * dark) + 0.5f * bright * color + 0.03f * bright;
}

float3 DayUnderSea(Day day, float depth)
{
    // Eyes get used to the dark, a part of the way.
    const float used = exp(min(0.013f * depth, 2.5f));
    const float3 light = (day.beam * saturate(day.height * 1.2f) * 0.95f + day.sky + 0.4f * day.night) * exp(-kDayLoss * depth) * used;
    // And they do not see colors well in it.
    return lerp(light, dot(light, float3(0.25f, 0.55f, 0.35f)) * float3(0.45f, 1.05f, 1.35f), 0.75f * smoothstep(15.f, 120.f, depth));
}

// The light the waves gather into moving lines.
float Gathered(float3 at)
{
    const float3 on = at - sun * (dot(at, above) / max(dot(sun, above), 0.3f));   // the place on the surface it came through
    // Between moving points: where the two nearest are as near as each other.
    // Sizes here are powers of 2, so that they fit where the places in the waves start again.
    const float3 place = on + 0.6f * (Hills(on / 2.f + 0.12f * seconds).xyz);
    const int3 first = int3(floor(place - 0.5f));
    float nearest = 9.f, second = 9.f;
    [unroll] for (int i = 0; i < 8; ++i)
    {
        const int3 cell = first + int3(i & 1, (i >> 1) & 1, i >> 2);
        const float3 turn = 6.283f * float3(Random(cell), Random(cell + 17), Random(cell + 39)) + float3(0.9f, 0.7f, 1.1f) * seconds;
        const float3 off = cell + 0.5f + 0.32f * sin(turn) - place;
        const float far = dot(off, off);
        second = min(second, max(nearest, far));
        nearest = min(nearest, far);
    }
    const float lit = saturate(1.f - 1.7f * (sqrt(second) - sqrt(nearest)));
    return 0.75f + 1.3f * lit * lit * lit;
}

// The sky through the surface, from below. Only straight above: further out the surface is a mirror.
float3 SurfaceFromBelow(float3 way, float distance, Day day)
{
    float flattened;
    const float3 slant = WaveSlant(waveEye + way * distance, distance * 0.0008f / max(dot(way, above), 0.05f), flattened);
    const float3 down = -normalize(above - 1.8f * (slant - above * dot(slant, above)));
    const float3 beyond = refract(way, down, 1.33f);
    const float3 deep = DayUnderSea(day, 0.f) * kDeepSea * 1.6f;
    if (dot(beyond, beyond) < 0.5f)
        return deep;
    const float rise = saturate(dot(beyond, above));
    const float through = smoothstep(0.f, 0.75f, rise);
    const float near = saturate(dot(beyond, sun)), rough = 0.004f + flattened;
    // Waves that lean to the sun let more of its light in.
    const float lean = saturate(0.5f - 1.6f * dot(slant, sun - above * dot(sun, above)));
    const float3 sky = (day.sky * 2.6f + 0.05f * day.beam) * (0.35f + 1.3f * lean);
    return lerp(deep, sky + day.beam * (0.22f * pow(near, 6.f) * (0.3f + 1.4f * lean) + min(exp((near - 1.f) / rough) * 0.12f / rough, 14.f)), through);
}

// Small things that float in the water, and bubbles just after the eye went under.
float3 Floating(float3 way, float farthest, float3 light, float lamp)
{
    float3 sum = 0.f;
    const float bubbles = altitude < 0.f ? exp(-1.3f * sinceUnder) : 0.f;
    float d = 0.5f;
    [loop] for (int i = 0; i < 9; ++i, d *= 1.4f)
    {
        const float size = 0.45f * d;
        const float3 drift = above * seconds * 0.02f + float3(0.02f, 0.f, 0.03f) * seconds;
        const float3 at = (waveEye + way * d + drift) / size;
        const int3 cell = int3(floor(at)) + i * 7;
        const float3 middle = (floor(at) + 0.5f + 0.5f * (float3(Random(cell), Random(cell + 17), Random(cell + 39)) - 0.5f)) * size - waveEye - drift;
        const float along = dot(middle, way), off = length(middle - way * along) / max(along, 0.1f);
        if (along > 0.2f && along < farthest)
            sum += (light * 0.9f + lamp * 0.5f / (0.5f + along * along)) * (1.f - smoothstep(0.f, 0.0011f + 0.0016f * Random(cell + 5), off)) * exp(-along * 0.12f);

        [branch] if (bubbles > 0.02f)
        {
            const float3 rise = -above * (sinceUnder * (0.7f + 0.1f * i));
            const float3 b = (waveEye + way * d + rise) / size;
            const int3 other = int3(floor(b)) + i * 11 + 3;
            const float3 ball = (floor(b) + 0.5f + 0.2f * (float3(Random(other), Random(other + 23), Random(other + 31)) - 0.5f)) * size - waveEye - rise;
            const float far = dot(ball, way), aside = length(ball - way * far) / max(far, 0.1f);
            const float wide = min(0.002f + 0.010f * pow(Random(other + 9), 4.f), 0.06f * size) / max(far, 0.4f);
            if (far > 0.4f && far < farthest && Random(other + 13) < bubbles)
                sum += light * (1.f - smoothstep(0.2f, 0.33f, abs(far - d) / size)) * (0.7f * smoothstep(0.6f * wide, wide, aside) * (1.f - smoothstep(wide, 1.15f * wide, aside)) + 0.15f * (1.f - smoothstep(0.9f * wide, wide, aside)));
        }
    }
    return sum;
}

// A lamp at the eye, for where the day does not get to.
float LampAt(Day day)
{
    return 1.f - smoothstep(0.01f, 0.25f, dot(DayUnderSea(day, max(-altitude, 0.f)), float3(0.2f, 0.5f, 0.3f)));
}

// What is seen in the water that way: `behind` it, `distance` metres away, with the light of the water before it.
float3 ThroughSea(float3 behind, float3 way, float distance, Day day)
{
    const float depth = max(-altitude, 0.05f), rise = dot(way, above);
    // The light grows on the way up and fades on the way down: in both cases an exponential of the distance.
    const float3 loss = kBeamLoss - kDayLoss * rise;
    float3 water = kDeepSea * 1.6f * (kBeamLoss + kDayLoss) * DayUnderSea(day, depth) * (1.f - exp(-loss * distance)) / loss;

    // Beams of the sun between the waves.
    [branch] if (depth < 60.f && day.height > 0.05f)
    {
        float beams = 0.f;
        [unroll] for (int i = 0; i < 8; ++i)
        {
            const float3 at = way * min(distance, 24.f) * (i + 0.5f) / 8.f;
            const float3 on = waveEye + at - sun * ((dot(at, above) - depth) / max(dot(sun, above), 0.3f));
            beams += Hills(on / 1.f + float3(0.05f, 0.f, 0.08f) * seconds).w;
        }
        const float toSun = 0.35f + 0.65f * saturate(dot(way, sun));
        water *= 1.f + 1.6f * toSun * exp(-depth / 25.f) * (smoothstep(0.35f, 0.75f, beams / 8.f) - 0.4f);
    }
    const float lamp = LampAt(day);
    water += lamp * float3(0.004f, 0.010f, 0.012f) * (1.f - exp(-distance * 0.2f));
    return behind * exp(-kBeamLoss * distance) + water + Floating(way, distance, DayUnderSea(day, depth) * 0.35f, lamp);
}

// The bottom of the sea. The pictures only know it where it is shallow, and the heights are far apart: the
// rest is sand and mud with small hills.
float3 Bottom(float3 photo, float3 normal, float3 wave, float3 way, float distance, float depth, Day day)
{
    const float4 large = Hills(wave / 8.f), middle = Hills(wave / 2.f), small = Hills(wave / 0.5f), finest = Hills(wave / 0.125f);
    const float detail = saturate(1.5f - distance / 40.f);
    const float3 bumps = 0.30f * large.xyz + 0.28f * middle.xyz + (0.24f * small.xyz + 0.20f * finest.xyz * detail) * detail;
    const float3 slanted = normalize(normal - (bumps - normal * dot(bumps, normal)));
    float3 color = lerp(float3(0.72f, 0.62f, 0.45f), float3(0.34f, 0.31f, 0.27f), smoothstep(10.f, 300.f, depth));
    color = lerp(color, saturate(photo * 2.f), 0.6f * (1.f - smoothstep(4.f, 20.f, depth)));
    color *= 0.6f + 0.5f * large.w + 0.35f * middle.w * (0.6f + 0.8f * small.w * detail);

    const float facing = 0.35f + 0.65f * saturate(dot(slanted, normalize(sun + above)));
    float3 light = DayUnderSea(day, depth) * facing;
    const float net = saturate(day.height * 4.f) * exp(-depth / 12.f) * saturate(1.6f - distance / 40.f);
    [branch] if (net > 0.01f)
        light *= lerp(1.f, Gathered(wave), net);
    // The lamp: what it lights is lost in the water twice, on the way there and back (the second time in ThroughSea).
    light += LampAt(day) * 45.f * saturate(dot(slanted, -way)) / (12.f + distance * distance) * exp(-kBeamLoss * distance * 0.3f);
    return color * light;
}
