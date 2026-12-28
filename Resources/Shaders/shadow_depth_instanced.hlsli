// Instanced variant of shadow_depth.hlsli: every object sharing a mesh casts its shadow in a single
// call (see ZNScene::RenderShadow). No pixel shader: depth is written by the rasterizer.

cbuffer cbShadowViewProj : register(b0)
{
    row_major float4x4 gLightViewProj;
};

#include "instance_world.hlsli"

struct VS_IN
{
    float3 pos : POSITION;
    float4 color : COLOR;
    float2 uv : TEXCOORD;
    float3 normal : NORMAL;
};

struct VS_OUT
{
    float4 pos : SV_Position;
};

VS_OUT VS_Main(VS_IN input, uint instanceID : SV_InstanceID)
{
    VS_OUT output;
    output.pos = mul(mul(float4(input.pos, 1.0f), GetInstanceWorld(instanceID)), gLightViewProj);
    return output;
}

void PS_Main(VS_OUT input)
{
}
