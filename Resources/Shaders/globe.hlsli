// The ground of the Earth, one patch at a time (Graphics/Effects/ZNGlobe). Places are relative to the eye:
// on the scale of the Earth floats are too coarse for anything else.
#include "atmosphere.hlsli"

cbuffer cbGlobe : register(b0)
{
    row_major float4x4 viewProjection;   // of an eye at (0, 0, 0)
    float3 eye;    float nightLights;    // in radii of the Earth
    float3 sun;    float showPatches;
    float closeness;                     // 1 near the ground
    float seconds, cloudiness, padding;
};

cbuffer cbPatch : register(b1)
{
    float3 offset; float mix;            // from the eye to the middle of the patch, metres
    float4 part, coarsePart;             // of the pictures: corner and size
    float3 waveMiddle; float padding2;   // the middle of the patch, for the waves
};

Texture2D   picture : register(t0);
TextureCube night   : register(t1);
Texture2D   coarse  : register(t2);      // shown until the picture has faded in
TextureCube clouds  : register(t3);
SamplerState sampler0 : register(s0);
SamplerState clamped  : register(s2);

struct VS_IN
{
    float3 pos    : POSITION;
    float4 color  : COLOR;       // x: height of the ground, also below the sea
    float2 uv     : TEXCOORD;
    float3 normal : NORMAL;
};

struct VS_OUT
{
    float4 pos    : SV_Position;
    float3 away   : POSITION;    // from the eye, metres
    float2 uv     : TEXCOORD;
    float3 normal : NORMAL;
    float3 wave   : COLOR0;
    float  height : COLOR1;
};

VS_OUT VS_Main(VS_IN input)
{
    VS_OUT output;
    output.away = offset + input.pos;
    output.pos = mul(float4(output.away, 1.f), viewProjection);
    output.uv = input.uv;
    output.normal = input.normal;
    output.wave = waveMiddle + input.pos;
    output.height = input.color.x;
    return output;
}

float Random(int3 cell)
{
    const uint3 c = uint3(cell & 63);
    uint h = c.x * 73856093u ^ c.y * 19349663u ^ c.z * 83492791u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return float((h ^ (h >> 16)) & 0xffffu) / 65535.f;
}

// How steep random hills are there, the same again after 64 cells in every direction.
float3 HillSlant(float3 at)
{
    const float3 cell = floor(at), f = at - cell;
    const float3 u = f * f * f * (f * (f * 6.f - 15.f) + 10.f), du = 30.f * f * f * (f * (f - 2.f) + 1.f);
    const int3 c = int3(cell);
    const float a = Random(c), b = Random(c + int3(1, 0, 0)), d = Random(c + int3(0, 1, 0)), e = Random(c + int3(1, 1, 0));
    const float g = Random(c + int3(0, 0, 1)), h = Random(c + int3(1, 0, 1)), k = Random(c + int3(0, 1, 1)), l = Random(c + int3(1, 1, 1));
    const float4 x = lerp(float4(a, d, g, k), float4(b, e, h, l), u.x);   // along x, at each corner of y and z
    const float4 dx = float4(b, e, h, l) - float4(a, d, g, k);
    return du * float3(lerp(lerp(dx.x, dx.y, u.y), lerp(dx.z, dx.w, u.y), u.z),
                       lerp(x.y - x.x, x.w - x.z, u.z),
                       lerp(x.z, x.w, u.y) - lerp(x.x, x.y, u.y));
}

// Waves of the sea: how it slants there. All of them are the same again after 4096 m in every direction and
// 600 s, so that there is no seam. `flattened`: the slant (squared) of those smaller than a pixel.
float3 WaveSlant(float3 at, float pixel, out float flattened)
{
    static const float3 kWays[6] = { float3(1, 0, 1), float3(-1, 1, 0), float3(0, -1, 1), float3(1, 1, -1), float3(-1, 0, 1), float3(1, -1, 0) };
    float3 slant = 0.f;
    flattened = 0.f;
    float size = 64.f, steep = 0.03f;   // of the largest waves; the smaller ones are steeper
    [unroll] for (int i = 0; i < 6; ++i)
    {
        const float seen = saturate(1.5f - 3.f * pixel / size);
        [branch] if (seen > 0.f)
        {
            // Large waves run faster, as on deep water.
            const float around = 64.f * size, speed = max(round(1.2f * sqrt(size) * 600.f / around), 1.f) * around / 600.f;
            slant += steep * seen * HillSlant((at + kWays[i] * speed * seconds) / size + 0.37f * i);
        }
        flattened += 0.3f * steep * steep * (1.f - seen * seen);
        size *= 0.5f;
        steep *= 1.25f;
    }
    return slant;
}

// Where this line from the eye meets a ball a little larger than the Earth. Negative: it does not.
float DistanceToBall(float3 from, float3 way, float above)
{
    const float along = dot(from, way);
    const float3 aside = from - way * along;
    const float inside = (1.f + above) * (1.f + above) - dot(aside, aside);
    return inside < 0.f ? -1.f : -along - sqrt(inside);
}

float Cloud(float3 at)
{
    // The picture is of no use at the poles.
    return smoothstep(0.05f, 0.75f, clouds.Sample(sampler0, at).r) * (1.f - smoothstep(0.93f, 0.98f, abs(normalize(at).y))) * cloudiness;
}

// Seen from the side a pixel covers a long strip of the ground: the mean of a few places in it.
float3 Ground(Texture2D from, float4 at, float2 uv, float2 strip)
{
    float3 sum = 0.f;
    [unroll] for (int i = 0; i < 4; ++i)
        sum += from.Sample(clamped, at.xy + (uv + strip * ((i + 0.5f) / 4.f - 0.5f)) * at.zw).rgb;
    return sum / 4.f;
}

float4 PS_Main(VS_OUT input) : SV_Target
{
    const float3 normal = normalize(input.normal);
    const float3 up = normalize(eye + input.away / (kEarth * 1000.f));
    const float distance = length(input.away);
    const float3 way = input.away / distance;
    const float height = dot(up, sun);
    const float2 acrossPixel = ddx(input.uv), downPixel = ddy(input.uv);
    const float2 strip = dot(acrossPixel, acrossPixel) > dot(downPixel, downPixel) ? acrossPixel : downPixel;
    float3 color = Ground(picture, part, input.uv, strip);
    if (mix < 1.f)
        color = lerp(Ground(coarse, coarsePart, input.uv, strip), color, mix);

    // The sea: below 0 and blue, or deep. There is land below 0 too.
    const float blue = saturate(4.f * (max(color.b, 0.9f * color.g) - 1.2f * color.r) / max(color.r + color.g + color.b, 0.01f));
    const float deep = smoothstep(-8.f, -25.f, input.height) * step(color.r, 1.4f * color.b);
    const float sea = (1.f - smoothstep(-1.f, 1.5f, input.height)) * max(blue, deep);

    const float bright = saturate(4.f * dot(color, float3(0.3f, 0.6f, 0.1f)));

    // The sun, and the sky, which still shines a little after sunset.
    const float3 beam = 3.0f * SunlightAt(up * 1.00002f, sun);
    // The picture has shadows of its own: only a part of what the slopes would do.
    const float slope = lerp(height, dot(normal, sun), 0.75f * (1.f - sea));
    const float cloudShadow = 1.f - 0.6f * Cloud(up + sun * 0.004f);
    const float3 sunlight = beam * saturate(slope) * cloudShadow;
    const float3 skylight = 0.12f * smoothstep(-0.12f, 0.25f, height) * float3(0.7f, 0.85f, 1.1f);
    const float3 nightlight = float3(0.010f, 0.015f, 0.024f) * (1.f + 9.f * closeness);   // so that the ground is not lost entirely
    // The deep sea has no color of its own to show, only the seams between pictures of different days.
    color = lerp(color, float3(0.010f, 0.032f, 0.060f), 0.85f * closeness * sea * smoothstep(-15.f, -60.f, input.height));

    // Snow and clouds in the picture would only be white.
    const float brightness = dot(color, float3(0.3f, 0.6f, 0.1f));
    color *= 1.f / (1.f + 1.2f * max(brightness - 0.15f, 0.f));
    color *= sunlight + skylight + nightlight;

    [branch] if (sea > 0.f)
    {
        const float pixel = max(length(ddx(input.away)), length(ddy(input.away)));
        float flattened;
        const float3 slant = WaveSlant(input.wave, pixel, flattened);
        const float3 water = normalize(up - (slant - up * dot(slant, up)));
        const float facing = saturate(-dot(water, way));
        // From the side the waves hide the flattest places, so it is never a full mirror.
        const float mirror = 0.02f + 0.6f * pow(1.f - facing, 5.f);
        color += sea * mirror * (skylight * 2.f - color * 0.5f);

        const float3 middle = normalize(sun - way);
        const float straight = saturate(dot(water, middle));
        const float rough = 0.02f + flattened;
        const float spread = exp((1.f - 1.f / max(straight * straight, 1e-4f)) / rough) / (3.1416f * rough * pow(max(straight, 0.05f), 4.f));
        color += sea * beam * 3.1416f * cloudShadow * 0.022f * min(spread, 40.f) / (4.f * max(facing, 0.15f)) * saturate(height * 8.f);
    }

    // The picture of the night is dark blue where there are no lights.
    const float3 lights = max(night.Sample(sampler0, up).rgb - float3(0.012f, 0.012f, 0.026f), 0.f);
    // Near the ground one pixel of that picture is a whole town: let the bright parts of it shine.
    color += lights * nightLights * lerp(1.f, 0.35f * bright * bright * bright, closeness) * (1.f - smoothstep(-0.12f, 0.03f, height));

    if (showPatches > 0.f)
    {
        const float2 edge = min(input.uv, 1.f - input.uv) / max(fwidth(input.uv), 1e-6f);
        color = lerp(float3(1.f, 0.25f, 0.05f), color, saturate(min(edge.x, edge.y) - 0.5f));
    }

    [branch] if (cloudiness > 0.f)
    {
        const float there = DistanceToBall(eye, way, 7.f / kEarth);
        if (there > 0.f)
        {
            const float3 at = eye + way * there;
            const float cover = 0.92f * Cloud(at);
            const float sunHeight = dot(normalize(at), sun);
            const float3 lit = 0.75f * (3.0f * saturate(sunHeight * 1.1f + 0.05f) * SunlightAt(at, sun) + skylight) + 0.3f * nightlight;
            color = lerp(color, lit, cover);
        }
    }

    float3 left;
    float through = distance / (kEarth * 1000.f);
    // From far away the pieces are large, and their flat triangles kilometres below the round ground.
    const float along = dot(eye, way);
    const float3 aside = eye - way * along;
    if (dot(eye, eye) > 1.01f)
        through = min(through, -along - sqrt(max(1.f - dot(aside, aside), 0.f)));
    float3 air = AirLight(eye, way, through, sun, left);
    // Straight down less than there would be: eyes get used to it, and forests stay green.
    const float slant = 1.f + min(dot(up, way), 0.f);
    const float share = lerp(0.4f, 1.f, slant * slant);
    left = lerp(1.f, left, share);
    air *= share;
    return float4(color * left + air, 1.f);
}
