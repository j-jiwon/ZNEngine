// Instanced variant of gbuffer.hlsli: the world matrix comes from a per-instance StructuredBuffer
// (indexed by SV_InstanceID) instead of cbTransform, so many objects sharing the same Mesh can be
// drawn with a single DrawIndexedInstanced call.
//
// FXC always reads StructuredBuffer<float4x4> elements as column-major, whatever pack_matrix says, and
// `StructuredBuffer<row_major float4x4>` is a syntax error. The CPU side (ZNMatrix4) writes row-major
// bytes, so what arrives here is the transpose; VS_Main turns it back.

cbuffer cbViewProj : register(b0)
{
    row_major float4x4 gView;
    row_major float4x4 gProjection;
};

StructuredBuffer<float4x4> gInstanceWorlds : register(t3);

#include "gbuffer_common.hlsli"

VS_OUT VS_Main(VS_IN input, uint instanceID : SV_InstanceID)
{
    return Place(input, transpose(gInstanceWorlds[instanceID]));
}
