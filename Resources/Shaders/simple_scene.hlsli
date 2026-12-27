// Meshes with the sun, some light from all around and lamps, in one go. No shadows, no reflections.
// Written for ZNSceneDrawer, whose structs these are. Runs on D3D12 and Metal.
#include "pbr.hlsli"

cbuffer cbView : register(b0)
{
    float4 viewProjection[4];   // rows, for row vectors
    float4 eye;                 // w: 1 to write positions in place of light
    float4 sunDirection;        // w: light from everywhere
    float4 sunColor;            // w: how many lamps
};

cbuffer cbMaterial : register(b1)
{
    float4 albedo;
    float4 emissive;
    float  roughness;
    float  metallic;
    float2 padding;
};

struct Instance
{
    float4 row0;   // its world matrix, for row vectors
    float4 row1;
    float4 row2;
    float4 row3;
};

struct Lamp
{
    float4 position;   // w: nothing arrives beyond this
    float4 color;
    float4 fading;     // constant, linear, quadratic
};

Texture2D albedoMap   : register(t0);
Texture2D emissiveMap : register(t1);
StructuredBuffer<Instance> instances : register(t3);
StructuredBuffer<Lamp>     lamps     : register(t4);
SamplerState repeating : register(s0);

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
    float3 at     : POSITION;
    float2 uv     : TEXCOORD;
    float3 normal : NORMAL;
};

VS_OUT VS_Main(VS_IN input, uint id : SV_InstanceID)
{
    const Instance own = instances[id];
    const float3 at = input.pos.x * own.row0.xyz + input.pos.y * own.row1.xyz + input.pos.z * own.row2.xyz + own.row3.xyz;

    VS_OUT output;
    output.pos = at.x * viewProjection[0] + at.y * viewProjection[1] + at.z * viewProjection[2] + viewProjection[3];
    output.at = at;
    output.uv = input.uv;
    // Divided by the squared scale of each axis, so that it stays upright on stretched things.
    output.normal = input.normal.x * own.row0.xyz / max(dot(own.row0.xyz, own.row0.xyz), 1e-12f)
                  + input.normal.y * own.row1.xyz / max(dot(own.row1.xyz, own.row1.xyz), 1e-12f)
                  + input.normal.z * own.row2.xyz / max(dot(own.row2.xyz, own.row2.xyz), 1e-12f);
    return output;
}

float4 PS_Main(VS_OUT input) : SV_Target
{
    if (eye.w > 0.5f)
        return float4(input.at, 1.f);

    const float3 N = normalize(input.normal);
    const float3 V = normalize(eye.xyz - input.at);
    const float3 color = albedo.rgb * albedoMap.Sample(repeating, input.uv).rgb;
    const float  rough = max(roughness, MIN_ROUGHNESS);

    float3 light = CalculatePBR(N, V, -normalize(sunDirection.xyz), sunColor.rgb, color, metallic, rough);

    const int count = (int)sunColor.w;
    for (int i = 0; i < count; ++i)
    {
        const Lamp   lamp = lamps[i];
        const float3 to = lamp.position.xyz - input.at;
        const float  distance = max(length(to), 1e-4f);
        const float  left = saturate(1.f - distance / max(lamp.position.w, 0.001f));
        const float  arrives = left * left / (lamp.fading.x + lamp.fading.y * distance + lamp.fading.z * distance * distance);
        light += CalculatePBR(N, V, to / distance, lamp.color.rgb * arrives, color, metallic, rough);
    }

    // In place of the surroundings: brighter from above.
    light += color * sunDirection.w * (0.65f + 0.35f * N.y);

    light += emissive.rgb * emissiveMap.Sample(repeating, input.uv).rgb;
    return float4(light, albedo.a);
}
