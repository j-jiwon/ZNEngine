// Instanced variant of gbuffer.hlsli: the world matrix comes from a per-instance buffer instead of
// cbTransform, so many objects sharing the same mesh can be drawn with a single call.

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
