// What other cameras see (ZNScene::AddOffscreenCamera, AddCubemapCapture): objects that share a mesh and a
// material are drawn with a single call.
//
// The instance buffer sits at t5: the shadow map has t3 here and the light from around t4.
#include "forward_pbr_common.hlsli"
#define INSTANCE_REGISTER t5
#include "instance_world.hlsli"

cbuffer cbViewProj : register(b0)
{
    row_major float4x4 gView;
    row_major float4x4 gProjection;
};

VS_OUT VS_Main(VS_IN input, uint instanceID : SV_InstanceID)
{
    VS_OUT output = (VS_OUT)0;

    float4x4 world     = GetInstanceWorld(instanceID);
    float4 wp          = mul(float4(input.pos, 1.f), world);
    output.pos         = mul(mul(wp, gView), gProjection);
    output.worldPos    = wp.xyz;
    output.worldNormal = mul(float4(input.normal, 0.f), world).xyz;
    output.uv          = input.uv;
    return output;
}
