// A thin layer of snow on everything it reaches from above, also on what is too narrow for the map: only its color
// and how rough it is.
#include "fullscreen.hlsli"
#include "noise.hlsli"
#include "snow_map.hlsli"

SNOW_MAP
    row_major float4x4 fall;
    float3 eye;
    float unused;
};
Texture2D worldPosTexture : register(t0);
Texture2D normalTexture   : register(t1);
Texture2D cover           : register(t2);

// How much of the snow gets to this place of the cover, without steps from one of its texels to the next.
float Arrives(float3 at)
{
    const float3 way = mul(float4(at, 1.f), fall).xyz;
    float2 size;
    cover.GetDimensions(size.x, size.y);
    const float2 texel = (way.xy * float2(0.5f, -0.5f) + 0.5f) * size - 0.5f;
    const int2   first = int2(floor(texel));
    const float2 t = texel - first;
    float4 open;
    [unroll] for (int i = 0; i < 4; ++i)
        open[i] = cover.Load(int3(clamp(first + int2(i % 2, i / 2), 0, int2(size) - 1), 0)).r > way.z - 0.001f ? 1.f : 0.f;
    return lerp(lerp(open.x, open.y, t.x), lerp(open.z, open.w, t.x), t.y);
}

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
    // Flakes lie in small heaps: the first ones here and there, then more, until nothing is seen between them.
    const float2 on = at.xz + 0.4f * at.y;
    const float  apart = clamp(length(at.xyz - eye) * 0.0008f, 0.0005f, 0.1f);   // m, about a pixel
    const float  grain = 1.3f * Fbm(on * 34.f, apart * 34.f) + 0.5f * Fbm(on * 7.f, apart * 7.f);
    const float  soft = 0.10f + saturate(apart / 0.01f) * 0.3f;
    float amount = smoothstep(0.35f, 0.75f, normal.y + 0.4f * grain) * smoothstep(-soft, soft, 1.3f * saturate(pile / 0.02f) - 0.42f + grain) * saturate(pile / 0.001f);
    [branch] if (amount > 0.f)
    {
        float arrives = 0.f;
        [unroll] for (int i = 0; i < 4; ++i)
        {
            const float3 from = at.xyz + float3((i % 2) * 0.05f - 0.025f, 0.045f, (i / 2) * 0.05f - 0.025f);
            arrives += 0.25f * Arrives(from);
        }
        amount *= arrives;
    }
    output.baseColor.a = output.arm.a = amount;
    return output;
}
