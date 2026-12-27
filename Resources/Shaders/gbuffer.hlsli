// Opaque objects, one at a time: color, normal, position and material into the G-buffer.

cbuffer cbTransform : register(b0)
{
    row_major float4x4 gWorld;
    row_major float4x4 gView;
    row_major float4x4 gProjection;
};

#include "gbuffer_common.hlsli"

VS_OUT VS_Main(VS_IN input)
{
    return Place(input, gWorld);
}
