// Puts the haze over the picture: the mean of those around that looked about as far, so that edges stay sharp.
#include "snow_sight.hlsli"
Texture2D hazeTexture : register(t9);

float4 PS_Main(VS_OUT input) : SV_Target
{
    float from, to;
    Sight(int2(input.pos.xy), from, to);
    if (to <= from)
        return 0.f;

    uint2 most;
    hazeTexture.GetDimensions(most.x, most.y);
    const float2 at = 0.5f * (input.pos.xy - 0.5f);   // the pixel n of the haze looked where 2 n is
    const int2   first = int2(floor(at)) - 2;
    float3 sum = 0.f;
    float  total = 0.f;
    [loop] for (int i = 0; i < 36; ++i)
    {
        const int2   pixelOfHaze = first + int2(i % 6, i / 6);
        const float2 off = 1.f - abs(pixelOfHaze - at) / 3.f;
        const float4 other = hazeTexture.Load(int3(clamp(pixelOfHaze, 0, int2(most) - 1), 0));
        const float  weight = max(off.x, 0.f) * max(off.y, 0.f) * (1e-4f + saturate(1.f - abs(other.a - to) / (0.04f * to + 0.1f)));
        sum += other.rgb * weight;
        total += weight;
    }
    return float4(sum / max(total, 1e-6f), 0.f);
}
