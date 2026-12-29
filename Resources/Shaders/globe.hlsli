// The ground of the Earth, one patch at a time (Graphics/Effects/ZNGlobe). Places are relative to the eye:
// on the scale of the Earth floats are too coarse for anything else.
#include "sea.hlsli"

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
    float3 normal = normalize(input.normal);
    float3 away = input.away, wave = input.wave;
    const float toGround = length(away);
    const float3 way = away / toGround;
    float pixel = max(length(ddx(away)), length(ddy(away)));

    // Close to the sea this is its bottom. Seen from the air, the surface above it is drawn in its place.
    const float glass = diving > 0.f ? AtGlass(way) : 1.f;
    const bool isUnder = glass < 0.f, isBottom = diving > 0.f && input.height < 0.f;
    if (isUnder && !isBottom)
        discard;   // land, behind the surface
    [branch] if (isBottom && !isUnder)
    {
        const float there = DistanceToSea(way, max(altitude, 0.3f));
        if (there > 0.f && there < toGround)
        {
            away = way * there;
            wave = waveEye + away;
            normal = above;
            pixel = there * 0.0008f / max(-dot(way, above), 0.02f);
        }
    }
    const float distance = length(away);
    const float3 up = normalize(eye + away / (kEarth * 1000.f));
    const Day day = DayAt(up);
    const float height = day.height;
    const float2 acrossPixel = ddx(input.uv), downPixel = ddy(input.uv);
    const float2 strip = dot(acrossPixel, acrossPixel) > dot(downPixel, downPixel) ? acrossPixel : downPixel;
    float3 color = Ground(picture, part, input.uv, strip);
    if (mix < 1.f)
        color = lerp(Ground(coarse, coarsePart, input.uv, strip), color, mix);

    [branch] if (isUnder)
        return float4(EdgeAtGlass(ThroughSea(Bottom(color, normal, wave, way, distance, -input.height, day), way, distance, day), glass), 1.f);

    // The sea: below 0 and blue, or deep. There is land below 0 too.
    const float blue = saturate(4.f * (max(color.b, 0.9f * color.g) - 1.2f * color.r) / max(color.r + color.g + color.b, 0.01f));
    const float deep = smoothstep(-8.f, -25.f, input.height) * step(color.r, 1.4f * color.b);
    const float sea = isBottom ? smoothstep(0.f, -0.5f, input.height) : (1.f - smoothstep(-1.f, 1.5f, input.height)) * max(blue, deep);

    const float bright = saturate(4.f * dot(color, float3(0.3f, 0.6f, 0.1f)));

    // The sun, and the sky, which still shines a little after sunset.
    // The picture has shadows of its own: only a part of what the slopes would do.
    const float slope = lerp(height, dot(normal, sun), 0.75f * (1.f - sea));
    const float cloudShadow = 1.f - 0.6f * Cloud(up + sun * 0.004f);
    const float3 sunlight = day.beam * saturate(slope) * cloudShadow;
    // The deep sea has no color of its own to show, only the seams between pictures of different days.
    color = lerp(color, kDeepSea, max(0.85f * closeness, saturate((300.f - altitude) / 150.f) * diving) * sea * smoothstep(-15.f, -60.f, input.height));

    // Snow and clouds in the picture would only be white.
    const float brightness = dot(color, float3(0.3f, 0.6f, 0.1f));
    color *= 1.f / (1.f + 1.2f * max(brightness - 0.15f, 0.f));
    color *= sunlight + day.sky + day.night;

    // From just above, the bottom can be seen through it.
    [branch] if (isBottom && altitude < 80.f && input.height > -60.f)
    {
        const float depth = -input.height, path = max(toGround - distance, 0.f) * 0.8f;
        const float3 bottom = Bottom(color, normalize(input.normal), input.wave, way, toGround, depth, day);
        const float3 clear = bottom * exp(-kBeamLoss * path) + kDeepSea * DayUnderSea(day, 0.f) * (1.f - exp(-(kBeamLoss + kDayLoss) * path));
        color = lerp(color, clear, sea * saturate((80.f - altitude) / 50.f));
    }

    [branch] if (sea > 0.f)
        color = SeaFromAbove(color, up, way, wave, pixel, day, cloudShadow, sea);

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
            const float3 lit = 0.75f * (3.0f * saturate(sunHeight * 1.1f + 0.05f) * SunlightAt(at, sun) + day.sky) + 0.3f * day.night;
            color = lerp(color, lit, cover);
        }
    }

    float through = distance / (kEarth * 1000.f);
    // From far away the pieces are large, and their flat triangles kilometres below the round ground.
    const float along = dot(eye, way);
    const float3 aside = eye - way * along;
    if (dot(eye, eye) > 1.01f)
        through = min(through, -along - sqrt(max(1.f - dot(aside, aside), 0.f)));
    color = ThroughAir(color, up, way, through);
    return float4(diving > 0.f ? EdgeAtGlass(color, glass) : color, 1.f);
}
