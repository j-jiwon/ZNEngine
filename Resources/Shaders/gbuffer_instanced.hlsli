// All opaque objects: those that share a mesh and a material are drawn with a single call.

cbuffer cbViewProj : register(b0)
{
    row_major float4x4 gView;
    row_major float4x4 gProjection;
};

#include "instance_world.hlsli"
#include "gbuffer_common.hlsli"

VS_OUT VS_Main(VS_IN input, uint instanceID : SV_InstanceID)
{
    return Place(input, GetInstanceWorld(instanceID));
}
