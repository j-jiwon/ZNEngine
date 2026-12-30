// The top of the snow that lies: a square for every four by four places of the map, as high as the snow there, and one for
// every place near the eye. Squares do not hang together where the ground has a step, like at the edge of a roof.
#include "noise.hlsli"
#include "snow_map.hlsli"

SNOW_MAP
    int traces;       // are there footprints?
    int  fine;        // does this draw the finer squares?
    int2 fineFirst;   // where they start, and they go on for kFineSize places
};
PLACE_IN_MAP
cbuffer cbSnowView : register(b1)
{
    row_major float4x4 view;
    row_major float4x4 projection;
};
Texture2D deepTexture   : register(t0);
Texture2D groundTexture : register(t1);
Texture2D pressedTexture : register(t2);

struct VS_OUT
{
    float4 pos      : SV_Position;
    float3 worldPos : POSITION;
    float3 normal   : NORMAL;
    float2 deep     : TEXCOORD;   // how deep and how high, before shoes pressed it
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

// How far down the snow is that was pressed so far.
float Dent(float pressed, float deep)
{
    return clamp(pressed, -0.3f * deep, 0.85f * deep);
}

float2 InPressed(float2 place)
{
    return float2(place.x - mapLow.x, mapSize.z - (place.y - mapLow.z)) / mapSize.xz * kPressedSize - 0.5f;
}

// How far it was pressed and how steep that is, evened out over 4x4 places so that none of them shows.
float3 PressedAt(float2 place)
{
    const float2 at = InPressed(place);
    const float2 t = frac(at), s = 1.f - t;
    const float4 x = float4(s.x * s.x * s.x, 4.f - 6.f * t.x * t.x + 3.f * t.x * t.x * t.x, 4.f - 6.f * s.x * s.x + 3.f * s.x * s.x * s.x, t.x * t.x * t.x) / 6.f;
    const float4 y = float4(s.y * s.y * s.y, 4.f - 6.f * t.y * t.y + 3.f * t.y * t.y * t.y, 4.f - 6.f * s.y * s.y + 3.f * s.y * s.y * s.y, t.y * t.y * t.y) / 6.f;
    const float4 dx = float4(-s.x * s.x, 3.f * t.x * t.x - 4.f * t.x, 4.f * s.x - 3.f * s.x * s.x, t.x * t.x) * 0.5f;
    const float4 dy = float4(-s.y * s.y, 3.f * t.y * t.y - 4.f * t.y, 4.f * s.y - 3.f * s.y * s.y, t.y * t.y) * 0.5f;
    const int2 first = int2(floor(at)) - 1;
    float3 sum = 0.f;
    [unroll] for (int j = 0; j < 4; ++j)
        [unroll] for (int i = 0; i < 4; ++i)
        {
            const float value = pressedTexture.Load(int3(clamp(first + int2(i, j), 0, kPressedSize - 1), 0)).r;
            sum += value * float3(x[i] * y[j], dx[i] * y[j], -x[i] * dy[j]);   // down in the map is -z
        }
    sum.yz *= kPressedSize / mapSize.xz;
    return sum;
}

static const int kFineSize = 384;   // ZNSnowGround::kFineSize

// Between the places of the map. What does not hang together with `own` counts as that.
float2 Between(float2 at, float2 own)
{
    const int2 first = int2(floor(at));
    const float2 t = at - first;
    float2 around[4];
    [unroll] for (int i = 0; i < 4; ++i)
    {
        around[i] = At(first + int2(i % 2, i / 2));
        if (!HangsTogether(around[i], own))
            around[i] = own;
    }
    return lerp(lerp(around[0], around[1], t.x), lerp(around[2], around[3], t.x), t.y);
}

float2 Corner(float2 at, float2 own)
{
    [branch] if (fine != 0)
        return Between(at, own);
    const float2 here = At(int2(at));
    return HangsTogether(here, own) ? here : own;
}

VS_OUT VS_Main(uint id : SV_VertexID)
{
    static const int2 kCorners[6] = { int2(0, 0), int2(0, 1), int2(1, 1), int2(0, 0), int2(1, 1), int2(1, 0) };
    VS_OUT output;
    output.pos = float4(0.f, 0.f, 2.f, 1.f);
    output.worldPos = 0.f;
    output.normal = float3(0.f, 1.f, 0.f);
    output.deep = 0.f;

    const int    each = fine != 0 ? kFineSize : kMapSize / 4, square = int(id / 6);
    const float  wide = fine != 0 ? 1.f : 4.f;   // places
    const float2 first = int2(square % each, square / each) * wide + (fine != 0 ? fineFirst : 0);
    if (fine == 0 && all(first >= fineFirst) && all(first < fineFirst + kFineSize))
        return output;
    const float2 own = At(int2(first + 0.5f * wide + (fine != 0 ? 0.5f : 0.f)));
    if (own.x < 0.001f)
        return output;
    // Beside the picture or behind the eye. The margin is more than a square.
    const float2 middle = PlaceOf(int2(first));
    const float4 seen = mul(mul(float4(middle.x, own.y, middle.y, 1.f), view), projection);
    if (any(abs(seen.xy) > seen.w + 0.4f))
        return output;

    const float2 at = first + kCorners[id % 6] * wide;
    const float2 here = Corner(at, own);
    // Slope: only to neighbours on the same ground.
    static const int2 kNext[4] = { int2(4, 0), int2(-4, 0), int2(0, -4), int2(0, 4) };
    float4 around;
    [unroll] for (int i = 0; i < 4; ++i)
    {
        around[i] = Corner(at + kNext[i], here).y;
    }
    const float apart = 8.f * mapSize.x / kMapSize;
    output.normal = normalize(float3(around.y - around.x, apart, around.w - around.z));

    const float2 place = mapLow.xz + float2(at.x + 0.5f, kMapSize - at.y - 0.5f) / kMapSize * mapSize.xz;
    output.worldPos = float3(place.x, here.y, place.y);
    output.deep = here;
    [branch] if (traces != 0)
    {
        // Large squares take what is around them too, or the edge of a print would be a saw.
        const int2 on = int2(InPressed(place) + 0.5f);
        float pressed = 0.f;
        [unroll] for (int k = 0; k < 4; ++k)
            pressed += 0.25f * pressedTexture.Load(int3(clamp(on + (fine != 0 ? 0 : int2(k % 2 * 3 - 1, k / 2 * 3 - 1)), 0, kPressedSize - 1), 0)).r;
        output.worldPos.y -= Dent(pressed, here.x);
    }
    output.pos = mul(mul(float4(output.worldPos, 1.f), view), projection);
    return output;
}

PS_OUT PS_Main(VS_OUT input)
{
    const float2 at = input.worldPos.xz;
    // The squares are coarse, the map knows better where a step is.
    const float2 on = float2((at.x - mapLow.x) / mapSize.x, 1.f - (at.y - mapLow.z) / mapSize.z) * kMapSize - 0.5f;
    const int2   first = int2(floor(on));
    const float2 t = on - first;
    float4 hangs, depths;
    [unroll] for (int k = 0; k < 4; ++k)
    {
        const float2 other = At(first + int2(k % 2, k / 2));
        hangs[k] = HangsTogether(other, input.deep) ? 1.f : 0.f;
        depths[k] = hangs[k] > 0.f ? other.x : input.deep.x;
    }
    clip(lerp(lerp(hangs.x, hangs.y, t.x), lerp(hangs.z, hangs.w, t.x), t.y) - 0.5f);
    const float deep = lerp(lerp(depths.x, depths.y, t.x), lerp(depths.z, depths.w, t.x), t.y);
    // The first snow lies in patches.
    float3 pressed = 0.f;
    [branch] if (traces != 0)
    {
        // Snow breaks and crumbles under a shoe: ragged edges, and lumps in the print.
        pressed = PressedAt(at + 0.012f * (float2(Noise(at * 55.f), Noise(at * 55.f + 31.7f)) - 0.5f) + 0.006f * (float2(Noise(at * 140.f), Noise(at * 140.f + 57.1f)) - 0.5f));
    }
    const float dent = Dent(pressed.x, deep);
    pressed.yz = dent == pressed.x ? pressed.yz : 0.f;
    clip(deep - max(dent, 0.f) - 0.002f - 0.006f * Noise(at * 9.f) - 0.006f * (Fbm(at * 34.f, length(ddx(at)) * 34.f) + 0.4f));

    const float pixel = max(length(ddx(at)), length(ddy(at)));
    const float d = max(0.004f, pixel);
    const float bumps = 0.020f, grains = 0.0035f + 0.006f * saturate(dent / 0.01f);
    float3 height = bumps * float3(Fbm(at * 5.f, pixel * 5.f), Fbm((at + float2(d, 0.f)) * 5.f, pixel * 5.f), Fbm((at + float2(0.f, d)) * 5.f, pixel * 5.f));
    [branch] if (pixel < 0.012f)   // farther away the grains are smaller than a pixel
        height += grains * saturate(2.f - pixel / 0.006f) *
            float3(Fbm(at * 70.f, pixel * 70.f), Fbm((at + float2(d, 0.f)) * 70.f, pixel * 70.f), Fbm((at + float2(0.f, d)) * 70.f, pixel * 70.f));
    const float2 slope = (height.yz - height.x) / d * saturate(deep / 0.02f) - pressed.yz;
    const float3 normal = normalize(normalize(input.normal) - float3(slope.x, 0.f, slope.y));

    PS_OUT output;
    output.baseColor = float4(0.82f, 0.85f, 0.90f, 1.f);
    output.normal = float4(normal * 0.5f + 0.5f, 1.f);
    output.depth = float4(input.pos.z, 0.f, 0.f, 1.f);
    output.worldPos = float4(input.worldPos, 1.f);
    output.arm = float4(1.f - 0.45f * saturate(dent / 0.08f), 0.80f, 0.f, 1.f);   // less light gets into prints
    output.emissive = 0.f;
    return output;
}
