// Snowflakes: squares that face the eye, without a mesh. Where one is follows from its number and how far the snow
// has come; there is always the same number of them in the box.
#include "snow.hlsli"
Texture2D cover : register(t7);          // depth of what they land on, along the way they fall
TextureCube irradianceCube : register(t8);
SamplerState clamped : register(s2);

struct VS_OUT
{
    float4 pos   : SV_Position;
    float4 color : COLOR;
    float2 on    : TEXCOORD0;            // the flake, -1..1
    float  shape : TEXCOORD1;
};

// Four random numbers for each flake, 0..1.
float4 Random(uint n)
{
    uint4 v = n * uint4(1664525u, 22695477u, 134775813u, 214013u) + uint4(1013904223u, 1u, 2531011u, 12345u);
    v ^= v >> 16;
    v *= uint4(0x7feb352du, 0x45d9f3bu, 0x2545f491u, 0x85ebca6bu);
    v ^= v >> 15;
    v *= uint4(0x846ca68bu, 0x45d9f3bu, 0x9e3779b1u, 0xc2b2ae35u);
    v ^= v >> 16;
    return float4(v >> 8) / 16777216.f;
}

VS_OUT VS_Main(uint id : SV_VertexID)
{
    static const float2 kCorners[6] = { float2(-1, -1), float2(-1, 1), float2(1, 1), float2(-1, -1), float2(1, 1), float2(1, -1) };
    const float4 a = Random(id / 6), b = Random(id / 6 + 7919u * 7919u);

    VS_OUT output;
    output.pos = float4(0.f, 0.f, 2.f, 1.f);   // not seen
    output.color = 0.f;
    output.on = kCorners[id % 6];
    output.shape = 6.2831853f * b.z;

    // Large flakes are not faster, only different. Each goes through the box again and again.
    const float  speed = (12.f + floor(9.f * a.w)) / 16.f;
    const float3 along = frac(a.xyz + drift * float3(1.f, speed, 1.f) / size);
    const float2 swing = 6.2831853f * (time * floor(14.f + 20.f * b.xy) / 64.f + b.zw);
    const float3 at = middle + (along - 0.5f) * size + (0.03f + 0.07f * b.w) * float3(sin(swing.x), 0.f, cos(swing.y));

    const float3 way = at - eye;
    const float  distance = length(way);
    float shown = InBox(at) * saturate((distance - 0.35f) / 0.5f);
    // Something above has caught it already.
    const float3 falling = mul(float4(at, 1.f), fall).xyz;
    shown *= cover.SampleLevel(clamped, falling.xy * float2(0.5f, -0.5f) + 0.5f, 0).r > falling.z - 0.001f ? 1.f : 0.f;
    [branch] if (shown <= 0.f)
        return output;

    // One that is smaller than a pixel is drawn as large as one, and fainter, but less so than it should be:
    // from far away the snow would be lost.
    const float radius = 0.005f + 0.010f * a.w * a.w;
    const float smallest = 0.75f * pixel * distance;
    const float drawn = max(radius, smallest);
    shown *= pow(radius / drawn, 1.3f);

    const float4 seen = mul(float4(at, 1.f), viewProjection);
    if (any(abs(seen.xy) > seen.w + 0.2f))   // beside the picture or behind the eye, all of it
        return output;

    const float3 toEye = -way / distance;
    float3 light = irradianceCube.SampleLevel(clamped, toEye, 0).rgb * ambient + sunColor * sunIntensity * 0.25f * Scatter(dot(sunDirection, toEye));
    [loop] for (int i = 0; i < spots; ++i)
        light += 0.25f * SpotLightAt(ReadSpotLight(spotLights[i]), at, toEye);

    output.pos = mul(float4(at + drawn * (output.on.x * right + output.on.y * up), 1.f), viewProjection);
    output.color = float4(0.95f * light, shown);
    return output;
}

float4 PS_Main(VS_OUT input) : SV_Target
{
    // A clump, not a ball.
    const float angle = atan2(input.on.y, input.on.x + 1e-5f) + input.shape;
    const float edge = 0.86f + 0.09f * sin(3.f * angle) + 0.05f * sin(5.f * angle + input.shape);
    return float4(input.color.rgb, input.color.a * smoothstep(edge, 0.35f * edge, length(input.on)));
}
