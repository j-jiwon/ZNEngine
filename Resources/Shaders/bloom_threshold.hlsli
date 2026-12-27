// Bright-pass extraction: keeps only the portion of SceneColor above `threshold`,
// scaled down smoothly near the cutoff so there's no hard edge. First stage of the
// bloom mip chain (ZNBloom); output feeds the downsample chain.

#include "fullscreen.hlsli"

cbuffer cbBloomThreshold : register(b0)
{
    float threshold;
    float3 _pad;
};

Texture2D sceneColorTexture : register(t0);
SamplerState sampler0 : register(s0);

float4 PS_Main(VS_OUT input) : SV_Target
{
    float3 color = sceneColorTexture.Sample(sampler0, input.uv).rgb;
    float brightness = max(color.r, max(color.g, color.b));
    float contribution = max(brightness - threshold, 0.0f) / max(brightness, 0.0001f);
    return float4(color * contribution, 1.0f);
}
