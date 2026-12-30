// A thin layer of snow on everything it reaches from above, also on what is too narrow for the map: only its color
// and how rough it is.
#include "fullscreen.hlsli"
#include "noise.hlsli"
#include "snow_map.hlsli"

SNOW_MAP
    row_major float4x4 fall;
};
Texture2D worldPosTexture : register(t0);
Texture2D normalTexture   : register(t1);
Texture2D cover           : register(t2);
SamplerState clamped : register(s2);

struct PS_OUT { float4 baseColor : SV_Target0; float4 arm : SV_Target1; };

PS_OUT PS_Main(VS_OUT input)
{
    PS_OUT output;
    output.baseColor = float4(0.80f, 0.83f, 0.88f, 0.f);
    output.arm = float4(1.f, 0.85f, 0.f, 0.f);

    const int3 pixel = int3(input.pos.xy, 0);
    const float4 at = worldPosTexture.Load(pixel);
    const float2 off = abs(at.xz - mapLow.xz - 0.5f * mapSize.xz) - 0.5f * mapSize.xz;
    if (at.w < 0.5f || max(off.x, off.y) > 0.36f || at.y > mapTop)
        return output;

    const float3 normal = normalize(normalTexture.Load(pixel).xyz * 2.f - 1.f);
    const float  grain = Noise(at.xz * 23.f + at.y * 11.f) - 0.5f;
    float amount = smoothstep(0.35f, 0.75f, normal.y + 0.3f * grain) * saturate(pile / 0.02f + grain * saturate(pile / 0.005f));
    [branch] if (amount > 0.f)
    {
        float arrives = 0.f;
        [unroll] for (int i = 0; i < 4; ++i)
        {
            const float3 from = at.xyz + float3((i % 2) * 0.05f - 0.025f, 0.045f, (i / 2) * 0.05f - 0.025f);
            const float3 way = mul(float4(from, 1.f), fall).xyz;
            arrives += cover.SampleLevel(clamped, way.xy * float2(0.5f, -0.5f) + 0.5f, 0).r > way.z - 0.001f ? 0.25f : 0.f;
        }
        amount *= arrives;
    }
    output.baseColor.a = output.arm.a = amount;
    return output;
}
