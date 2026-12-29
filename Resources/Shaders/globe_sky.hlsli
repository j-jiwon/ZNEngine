// Behind the Earth: the stars, the sun and the air around it. The ground is drawn over it.
#include "atmosphere.hlsli"
#include "fullscreen.hlsli"
#include "space.hlsli"

float4 PS_Main(VS_OUT input) : SV_Target
{
    return float4(Sky(WayOf(input.uv), skyEye, skySun), 1.f);
}
