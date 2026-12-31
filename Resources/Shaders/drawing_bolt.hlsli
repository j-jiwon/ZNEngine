// Lightning from the small cloud, for a moment (LittleWeather::strike): it stays above the head. A square that holds it
// and turns to the eye. Its way follows from the number of the strike.
#include "drawing_weather.hlsli"

struct VS_OUT
{
    float4 pos   : SV_Position;
    float2 at    : TEXCOORD0;    // m, from its foot
    float3 world : TEXCOORD1;
};

static const float WIDE = 0.24f;

// Where it leaves the cloud, on the side of the eye.
float3 Top()
{
    const float3 to = cameraPosition - cloud;
    return float3(lerp(cloud.xz, strike.xz, 0.6f), cloud.y + 0.04f * cloudSize).xzy + 0.10f * cloudSize * normalize(float3(to.x, 0.f, to.z));
}
float Long() { return length(Top() - strike); }

VS_OUT VS_Main(uint id : SV_VertexID)
{
    static const float2 CORNERS[6] = { float2(-1, 0), float2(1, 0), float2(1, 1), float2(-1, 0), float2(1, 1), float2(-1, 1) };
    const float2 corner = CORNERS[id];
    const float3 up = normalize(Top() - strike), aside = normalize(cross(up, strike - cameraPosition));
    VS_OUT output;
    output.at = float2(WIDE * corner.x, (Long() + 0.10f) * corner.y - 0.05f);
    output.world = strike + aside * output.at.x + up * output.at.y;
    output.pos = OnScreen(output.world);
    return output;
}

// The places it goes through, from the foot (0) to the cloud (1).
float2 Knee(int i, int count, float seed)
{
    const float up = (i + (i > 0 && i < count ? 0.55f * (Hash(float2(i + 3.f, seed)) - 0.5f) : 0.f)) / count;
    const float side = (i & 1) == 0 ? 1.f : -1.f;
    return float2(side * (count > 4 ? 0.018f : 0.034f) * (1.f + 1.1f * Hash(float2(i, seed + 40.f))) * (i == 0 || i == count ? 0.f : 1.f), up * Long());
}

// x: how far from it, y: how high the nearest place is, 0..1.
float2 FromBolt(float2 at, int count, float seed)
{
    float2 nearest = float2(10.f, 0.f);
    [unroll] for (int i = 0; i < 6; ++i)
    {
        if (i >= count)
            break;
        const float2 from = Knee(i, count, seed), way = Knee(i + 1, count, seed) - from;
        const float  part = saturate(dot(at - from, way) / dot(way, way)), away = length(at - from - way * part);
        if (away < nearest.x)
            nearest = float2(away, (i + part) / count);
    }
    return nearest;
}

float4 PS_Main(VS_OUT input) : SV_Target
{
    const Seen  seen = Look(input.pos.xy);
    const int   style = StyleAt(input.world);
    const float distance = length(input.world - cameraPosition), pixel = 2.f * halfView.y / size.y * distance, scale = size.y / 1080.f;
    if (distance - 0.05f > seen.distance)
        discard;
    if (style == COMIC)
    {
        // A thick yellow zigzag that ends in a point, with a white one in it.
        const float2 near_ = FromBolt(input.at, 3, strikeNumber);
        const float  wide = lerp(0.008f, 0.050f, near_.y), ink = max(0.012f, 1.6f * scale * pixel);
        const float3 fill = lerp(float3(1.f, 0.86f, 0.05f), 1.f, smoothstep(0.5f * pixel, -0.5f * pixel, near_.x - 0.35f * wide));
        return float4(lerp(fill, INK, saturate((near_.x - wide) / pixel + 0.5f)), saturate((wide + ink - near_.x) / pixel + 0.5f));
    }
    if (style == SKETCH)
    {
        // Two quick lines, and strokes between them.
        const float2 near_ = FromBolt(input.at, 3, strikeNumber);
        const float2 paper = input.pos.xy / scale;
        const float  wide = lerp(0.007f, 0.044f, near_.y) + 0.004f * (Noise(paper / 25.f) - 0.5f);
        const float  line_ = saturate(1.6f * scale - abs(near_.x - wide) / pixel + 0.3f) * (0.7f + 0.45f * Noise(paper * 0.85f));
        const float  inside = saturate((wide - near_.x) / pixel + 0.5f);
        return float4(lerp(float3(0.99f, 0.98f, 0.95f), float3(0.13f, 0.13f, 0.155f), saturate(line_)), max(inside, saturate(line_)));
    }
    // Thin and too bright to look at, with a branch and a glow around both.
    const float  main_ = FromBolt(input.at, 6, strikeNumber).x;
    const float2 fork = Knee(3, 6, strikeNumber);
    const float2 to = input.at - fork, turned = float2(to.x * 0.85f + to.y * 0.52f, to.y * 0.85f - to.x * 0.52f) * (Hash(float2(strikeNumber, 8.f)) < 0.5f ? float2(-1.f, 1.f) : 1.f);
    const float  branch = turned.y < 0.f && turned.y > -0.13f ? abs(turned.x - 0.012f * (abs(frac(turned.y * 16.f) - 0.5f) * 4.f - 1.f)) + 0.025f * -turned.y : 10.f;
    const float  near_ = min(main_, branch + 0.002f);
    const float  core = saturate((0.0042f - near_) / pixel + 0.5f), glow = 0.65f * exp(-near_ / 0.014f) + 0.20f * exp(-near_ / 0.05f);
    const float  ends = saturate((WIDE - abs(input.at.x)) / 0.10f);
    return float4(lerp(float3(0.66f, 0.72f, 1.f), 1.f, core), saturate(max(core, glow * ends)) * saturate(1.4f * flash));
}
