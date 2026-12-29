// The ground of the Earth, one patch at a time (Graphics/Effects/ZNGlobe). Places are relative to the eye:
// on the scale of the Earth floats are too coarse for anything else.
#include "atmosphere.hlsli"

cbuffer cbGlobe : register(b0)
{
    row_major float4x4 viewProjection;   // of an eye at (0, 0, 0)
    float3 eye;    float nightLights;    // in radii of the Earth
    float3 sun;    float showPatches;
    float closeness; float3 padding;     // 1 near the ground
};

cbuffer cbPatch : register(b1)
{
    float3 offset; float mix;            // from the eye to the middle of the patch, metres
    float4 part, coarsePart;             // of the pictures: corner and size
};

Texture2D   picture : register(t0);
TextureCube night   : register(t1);
Texture2D   coarse  : register(t2);      // shown until the picture has faded in
SamplerState sampler0 : register(s0);
SamplerState clamped  : register(s2);

struct VS_IN
{
    float3 pos    : POSITION;
    float4 color  : COLOR;
    float2 uv     : TEXCOORD;
    float3 normal : NORMAL;
};

struct VS_OUT
{
    float4 pos    : SV_Position;
    float3 away   : POSITION;    // from the eye, metres
    float2 uv     : TEXCOORD;
    float3 normal : NORMAL;
};

VS_OUT VS_Main(VS_IN input)
{
    VS_OUT output;
    output.away = offset + input.pos;
    output.pos = mul(float4(output.away, 1.f), viewProjection);
    output.uv = input.uv;
    output.normal = input.normal;
    return output;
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
    const float3 up = normalize(input.normal);
    const float height = dot(up, sun);
    const float2 acrossPixel = ddx(input.uv), downPixel = ddy(input.uv);
    const float2 strip = dot(acrossPixel, acrossPixel) > dot(downPixel, downPixel) ? acrossPixel : downPixel;
    float3 color = Ground(picture, part, input.uv, strip);
    if (mix < 1.f)
        color = lerp(Ground(coarse, coarsePart, input.uv, strip), color, mix);
    const float bright = saturate(4.f * dot(color, float3(0.3f, 0.6f, 0.1f)));

    // The sun, and the sky, which still shines a little after sunset.
    const float3 sunlight = 3.0f * saturate(height) * SunlightAt(up * 1.00002f, sun);
    const float3 skylight = 0.12f * smoothstep(-0.12f, 0.25f, height) * float3(0.7f, 0.85f, 1.1f);
    const float3 nightlight = float3(0.010f, 0.015f, 0.024f) * (1.f + 9.f * closeness);   // so that the ground is not lost entirely
    color *= sunlight + skylight + nightlight;

    // The picture of the night is dark blue where there are no lights.
    const float3 lights = max(night.Sample(sampler0, up).rgb - float3(0.012f, 0.012f, 0.026f), 0.f);
    // Near the ground one pixel of that picture is a whole town: let the bright parts of it shine.
    color += lights * nightLights * lerp(1.f, 0.35f * bright * bright * bright, closeness) * (1.f - smoothstep(-0.12f, 0.03f, height));

    if (showPatches > 0.f)
    {
        const float2 edge = min(input.uv, 1.f - input.uv) / max(fwidth(input.uv), 1e-6f);
        color = lerp(float3(1.f, 0.25f, 0.05f), color, saturate(min(edge.x, edge.y) - 0.5f));
    }

    float3 left;
    const float distance = length(input.away);
    const float3 way = input.away / distance;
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
