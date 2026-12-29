// The ground of the Earth, one patch at a time (Graphics/Effects/ZNGlobe). Places are relative to the eye:
// on the scale of the Earth floats are too coarse for anything else.
#include "atmosphere.hlsli"

cbuffer cbGlobe : register(b0)
{
    row_major float4x4 viewProjection;   // of an eye at (0, 0, 0)
    float3 eye;    float nightLights;    // in radii of the Earth
    float3 sun;    float showPatches;
};

cbuffer cbPatch : register(b1)
{
    float3 offset; float padding;        // from the eye to the middle of the patch, metres
    float4 part;                         // of the picture: corner and size
};

Texture2D   picture : register(t0);
TextureCube night   : register(t1);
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

float4 PS_Main(VS_OUT input) : SV_Target
{
    const float3 up = normalize(input.normal);
    const float height = dot(up, sun);
    float3 color = picture.Sample(clamped, part.xy + input.uv * part.zw).rgb;

    // The sun, and the sky, which still shines a little after sunset.
    const float3 sunlight = 3.4f * saturate(height) * SunlightAt(up * 1.00002f, sun);
    const float3 skylight = 0.12f * smoothstep(-0.12f, 0.25f, height) * float3(0.55f, 0.8f, 1.25f);
    const float3 nightlight = float3(0.010f, 0.015f, 0.024f);   // so that the ground is not lost entirely
    color *= sunlight + skylight + nightlight;

    // The picture of the night is dark blue where there are no lights.
    const float3 lights = max(night.Sample(sampler0, up).rgb - float3(0.012f, 0.012f, 0.026f), 0.f);
    color += lights * nightLights * (1.f - smoothstep(-0.12f, 0.03f, height));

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
    const float3 air = AirLight(eye, way, through, sun, left);
    return float4(color * left + air, 1.f);
}
