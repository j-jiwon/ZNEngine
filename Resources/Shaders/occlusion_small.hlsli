// One pixel of every 4x4 of where things are and which way they face, for occlusion_wide.hlsli.
#include "fullscreen.hlsli"

Texture2D worldPosTexture : register(t0);
Texture2D normalTexture   : register(t1);

struct PS_OUT
{
    float4 position : SV_Target0;
    float4 normal   : SV_Target1;
};

PS_OUT PS_Main(VS_OUT input)
{
    PS_OUT output;
    const int3 pixel = int3(int2(input.pos.xy) * 4 + 1, 0);
    output.position = worldPosTexture.Load(pixel);
    output.normal = normalTexture.Load(pixel);
    return output;
}
