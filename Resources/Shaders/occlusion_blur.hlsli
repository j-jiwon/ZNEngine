// Averages occlusion.hlsli over the pixels around that show the same surface.
#include "fullscreen.hlsli"

cbuffer cbBlur : register(b0)
{
    float3 cameraPosition; float padding;
};

Texture2D occlusionTexture : register(t0);
Texture2D worldPosTexture  : register(t1);
Texture2D normalTexture    : register(t2);

float4 PS_Main(VS_OUT input) : SV_Target
{
    const int2 pixel = int2(input.pos.xy);
    const float4 at = worldPosTexture.Load(int3(pixel, 0));
    if (at.w < 0.5f)
        return 1.f;
    const float3 normal = normalize(normalTexture.Load(int3(pixel, 0)).xyz * 2.f - 1.f);
    const float  same = 0.01f + 0.004f * length(at.xyz - cameraPosition);

    float2 sum = 0.f;
    float  weights = 0.f;
    [loop] for (int y = -2; y <= 2; ++y)
    [loop] for (int x = -2; x <= 2; ++x)
    {
        const int3 there = int3(pixel + int2(x, y), 0);
        const float4 other = worldPosTexture.Load(there);
        const float3 facing = normalTexture.Load(there).xyz * 2.f - 1.f;
        const float  weight = other.w > 0.5f ? saturate(1.f - abs(dot(other.xyz - at.xyz, normal)) / same) * saturate(4.f * dot(facing, normal) - 3.f) : 0.f;
        sum += weight * occlusionTexture.Load(there).rg;
        weights += weight;
    }
    return float4(weights > 1e-3f ? sum / weights : occlusionTexture.Load(int3(pixel, 0)).rg, 0.f, 1.f);
}
