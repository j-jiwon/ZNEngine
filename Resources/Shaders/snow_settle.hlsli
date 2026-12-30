// One step of the snow that lies: some falls, and where it is too steep it slides to the next place. What leaves one
// place arrives at the other. What goes over a step, like the edge of a roof, is lost.
#include "fullscreen.hlsli"
#include "noise.hlsli"
#include "snow_map.hlsli"

SNOW_MAP
    row_major float4x4 fall;
    float falls;           // m, in this step
    float steepest;        // m from one place to the next that still holds
    float creep;           // of the rest that evens out
    float seed;
};
PLACE_IN_MAP
Texture2D deepTexture   : register(t0);
Texture2D groundTexture : register(t1);
Texture2D cover         : register(t2);
Texture2D above         : register(t3);   // depth from straight above
SamplerState clamped : register(s2);

// How deep, and how high its top is.
float2 At(int2 texel)
{
    if (any(texel < 0) || any(texel >= kMapSize))
        return float2(0.f, -1000.f);
    const float deep = deepTexture.Load(int3(texel, 0)).r;
    return float2(deep, deep + groundTexture.Load(int3(texel, 0)).r);
}

float Slides(float2 from, float2 to)
{
    const float drop = from.y - to.y;
    return min(0.25f * from.x, 0.2f * max(drop - steepest, 0.f) + creep * clamp(drop, 0.f, steepest));
}

float4 PS_Main(VS_OUT input) : SV_Target
{
    static const int2 kNext[4] = { int2(1, 0), int2(-1, 0), int2(0, 1), int2(0, -1) };
    const int2   texel = int2(input.pos.xy);
    const float2 here = At(texel);
    float deep = here.x;
    [unroll] for (int i = 0; i < 4; ++i)
    {
        const float2 other = At(texel + kNext[i]);
        const float step = min((other.y - other.x) - (here.y - here.x), other.y - here.y);
        deep += (step < 0.07f ? Slides(other, here) : 0.f) - Slides(here, other);
    }

    [branch] if (falls > 0.f)
    {
        // Flakes do not all come the same way, so the edge of what is sheltered is soft.
        static const int kWays = 4;
        const float2 place = PlaceOf(texel);
        float arrives = 0.f;
        [loop] for (int k = 0; k < kWays; ++k)
        {
            const float2 random = Hash2(input.pos.xy + 37.f * k + 1.7f * seed);
            const float  angle = 6.2831853f * random.x;
            const float3 at = float3(place.x, here.y + 0.03f, place.y) + 0.32f * sqrt(random.y) * float3(cos(angle), 0.f, sin(angle));
            const float3 way = mul(float4(at, 1.f), fall).xyz;
            arrives += cover.SampleLevel(clamped, way.xy * float2(0.5f, -0.5f) + 0.5f, 0).r > way.z - 0.001f ? 1.f : 0.f;
        }
        // Wind carries some behind things too, where the sky is open.
        const bool sky = mapTop - above.Load(int3(texel, 0)).r * mapSize.y < here.y - here.x + 0.05f;
        deep += falls * max(arrives / kWays, sky ? 0.35f : 0.f);
    }
    return max(deep, 0.f);
}
