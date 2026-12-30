// What occlusion.hlsli and occlusion_wide.hlsli share.
#include "noise.hlsli"

cbuffer cbOcclusion : register(b0)
{
    row_major float4x4 view;
    row_major float4x4 projection;
    row_major float4x4 lightViewProj;
    float3 cameraPosition; float shadowMapSize;   // 0: no shadow map
    float3 toLight;        float softCorners;     // m, how far from corners of rooms it still gets darker. 0: not at all
};

SamplerState clamped : register(s2);

static const int SMALLER = 4;   // ZNOcclusion.cpp has it too
static const float GOLDEN = 2.39996323f;

// `further`: the same picture as `positions` or a smaller one, for all but the closest: faster to read.
// Looks `reach` metres around, but at most `most` of the picture.
float Openness(Texture2D positions, Texture2D further, float3 at, float3 normal, float2 uv, float noise, float reach, float most, float strength, int samples)
{
    const float distance = length(at - cameraPosition);
    const float3 inView = mul(float4(at, 1.f), view).xyz;
    const bool  flat = projection._44 > 0.5f;   // orthographic
    const float2 spread = min(0.5f * reach * float2(projection._11, projection._22) / (flat ? 1.f : max(inView.z, 0.05f)), most);

    float hidden = 0.f;
    [loop] for (int i = 0; i < samples; ++i)
    {
        const float part = (i + noise) / samples, angle = i * GOLDEN + noise * 6.2831853f;
        const float2 where = uv + spread * part * float2(cos(angle), sin(angle));
        float4 other;
        [branch] if (i < 5)
            other = positions.SampleLevel(clamped, where, 0);
        else
            other = further.SampleLevel(clamped, where, 0);
        if (other.w < 0.99f)
            continue;
        const float3 to = other.xyz - at;
        const float  square = dot(to, to);
        const float  above = dot(to, normal) - (0.004f + 0.003f * distance);
        hidden += max(above, 0.f) / sqrt(square + 1e-5f) * saturate(1.f - square / (reach * reach));
    }
    return pow(saturate(1.f - strength * hidden / samples), 1.4f);
}
