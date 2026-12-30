// The top of the snow that lies: a square for every second place of the map, as high as the snow there. Squares do not
// hang together where the ground has a step, like at the edge of a roof.
#include "noise.hlsli"
#include "snow_map.hlsli"

SNOW_MAP
};
PLACE_IN_MAP
cbuffer cbSnowView : register(b1)
{
    row_major float4x4 view;
    row_major float4x4 projection;
};
Texture2D deepTexture   : register(t0);
Texture2D groundTexture : register(t1);

struct VS_OUT
{
    float4 pos      : SV_Position;
    float3 worldPos : POSITION;
    float3 normal   : NORMAL;
    float  deep     : TEXCOORD;
};

struct PS_OUT   // as in gbuffer_common.hlsli
{
    float4 baseColor : SV_Target0;
    float4 normal    : SV_Target1;
    float4 depth     : SV_Target2;
    float4 worldPos  : SV_Target3;
    float4 arm       : SV_Target4;
    float4 emissive  : SV_Target5;
};

float2 At(int2 texel)
{
    texel = clamp(texel, 0, kMapSize - 1);
    const float deep = deepTexture.Load(int3(texel, 0)).r;
    return float2(deep, deep + groundTexture.Load(int3(texel, 0)).r);
}

VS_OUT VS_Main(uint id : SV_VertexID)
{
    static const int2 kCorners[6] = { int2(0, 0), int2(0, 2), int2(2, 2), int2(0, 0), int2(2, 2), int2(2, 0) };
    VS_OUT output;
    output.pos = float4(0.f, 0.f, 2.f, 1.f);
    output.worldPos = 0.f;
    output.normal = float3(0.f, 1.f, 0.f);
    output.deep = 0.f;

    const int    each = kMapSize / 2, square = int(id / 6);
    const int2   first = int2(square % each, square / each) * 2;
    const float2 own = At(first + 1);
    if (own.x < 0.001f)
        return output;
    // Beside the picture or behind the eye. The margin is more than a square.
    const float2 middle = PlaceOf(first + 1);
    const float4 seen = mul(mul(float4(middle.x, own.y, middle.y, 1.f), view), projection);
    if (any(abs(seen.xy) > seen.w + 0.4f))
        return output;

    const int2 texel = first + kCorners[id % 6];
    float2 here = At(texel);
    if (!HangsTogether(here, own))
        here = own;
    // Slope: only to neighbours on the same ground.
    static const int2 kNext[4] = { int2(2, 0), int2(-2, 0), int2(0, -2), int2(0, 2) };
    float4 around;
    [unroll] for (int i = 0; i < 4; ++i)
    {
        const float2 other = At(texel + kNext[i]);
        around[i] = HangsTogether(other, here) ? other.y : here.y;
    }
    const float apart = 4.f * mapSize.x / kMapSize;
    output.normal = normalize(float3(around.y - around.x, apart, around.w - around.z));

    const float2 place = PlaceOf(texel);
    output.worldPos = float3(place.x, here.y, place.y);
    output.deep = here.x;
    output.pos = mul(mul(float4(output.worldPos, 1.f), view), projection);
    return output;
}

PS_OUT PS_Main(VS_OUT input)
{
    const float2 at = input.worldPos.xz;
    // The squares are coarse, the map knows better where a step is.
    const int2 texel = int2((at.x - mapLow.x) / mapSize.x * kMapSize, kMapSize - (at.y - mapLow.z) / mapSize.z * kMapSize);
    clip(HangsTogether(At(texel), float2(input.deep, input.worldPos.y)) ? 1.f : -1.f);
    // The first snow lies in patches.
    clip(input.deep - 0.002f - 0.008f * Noise(at * 9.f) - 0.004f * Noise(at * 41.f));

    const float pixel = max(length(ddx(at)), length(ddy(at)));
    const float d = max(0.004f, pixel);
    const float bumps = 0.020f, grains = 0.0035f;
    float3 height = bumps * float3(Fbm(at * 5.f, pixel * 5.f), Fbm((at + float2(d, 0.f)) * 5.f, pixel * 5.f), Fbm((at + float2(0.f, d)) * 5.f, pixel * 5.f));
    [branch] if (pixel < 0.012f)   // farther away the grains are smaller than a pixel
        height += grains * saturate(2.f - pixel / 0.006f) *
            float3(Fbm(at * 70.f, pixel * 70.f), Fbm((at + float2(d, 0.f)) * 70.f, pixel * 70.f), Fbm((at + float2(0.f, d)) * 70.f, pixel * 70.f));
    const float2 slope = (height.yz - height.x) / d * saturate(input.deep / 0.02f);
    const float3 normal = normalize(normalize(input.normal) - float3(slope.x, 0.f, slope.y));

    PS_OUT output;
    output.baseColor = float4(0.82f, 0.85f, 0.90f, 1.f);
    output.normal = float4(normal * 0.5f + 0.5f, 1.f);
    output.depth = float4(input.pos.z, 0.f, 0.f, 1.f);
    output.worldPos = float4(input.worldPos, 1.f);
    output.arm = float4(1.f, 0.80f, 0.f, 1.f);
    output.emissive = 0.f;
    return output;
}
