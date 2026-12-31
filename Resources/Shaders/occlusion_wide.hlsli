// How much it gets darker towards the corners of rooms and below furniture. Changes slowly from pixel to pixel
// and looks far around, so it is done in a smaller picture: occlusion.hlsli puts it on the large picture.
#include "fullscreen.hlsli"
#include "occlusion_common.hlsli"

Texture2D worldPosTexture : register(t0);   // both from occlusion_small.hlsli
Texture2D normalTexture   : register(t1);

float4 PS_Main(VS_OUT input) : SV_Target
{
    const float4 at = worldPosTexture.Load(int3(input.pos.xy, 0));
    if (at.w < 0.5f)
        return 1.f;
    const float3 normal = normalize(normalTexture.Load(int3(input.pos.xy, 0)).xyz * 2.f - 1.f);
    return Openness(worldPosTexture, worldPosTexture, at.xyz, normal, input.uv, frac(PixelNoise(input.pos.xy) + 0.5f), softCorners, 0.35f, 1.5f, 72);
}
