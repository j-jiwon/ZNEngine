// What falls from a small cloud: rain and snow, squares that face the eye. Where one is follows from its number, the
// time and where the cloud was when it left, so nothing is kept for it. It ends on the person or on the ground.
#include "drawing_weather.hlsli"

StructuredBuffer<float4> trail : register(t5);   // where the cloud was, LittleWeather::kTrailStep apart

static const uint  RAIN = 520, SNOW = 300;       // as in ZNDrawing.cpp
static const float STEP = 0.04f;
static const int   TRAIL = 64;

struct VS_OUT
{
    float4 pos   : SV_Position;
    float2 at    : TEXCOORD0;                    // -1..1
    float3 world : TEXCOORD1;
    nointerpolation float4 look : TEXCOORD2;     // 0 rain, 1 a drop that bursts, 2 snow; style; how much of it; its own number
    nointerpolation float2 pixels : TEXCOORD3;   // half its size, for those by hand
};

// Four random numbers for each drop, 0..1.
float4 Random(uint n)
{
    uint4 v = n * uint4(1664525u, 22695477u, 134775813u, 214013u) + uint4(1013904223u, 1u, 2531011u, 12345u);
    v ^= v >> 16;
    v *= uint4(0x7feb352du, 0x45d9f3bu, 0x2545f491u, 0x85ebca6bu);
    v ^= v >> 15;
    v *= uint4(0x846ca68bu, 0x45d9f3bu, 0x9e3779b1u, 0xc2b2ae35u);
    v ^= v >> 16;
    return float4(v >> 8) / 16777216.f;
}

float3 CloudBefore(float ago)
{
    const float at = clamp(ago / STEP, 0.f, TRAIL - 1.001f);
    return lerp(trail[(int)at].xyz, trail[(int)at + 1].xyz, frac(at));
}

// How high the person is there.
float Top(float2 at)
{
    const float away = length(at - below.xz);
    return below.y + (away < 0.13f ? 1.86f - 3.f * away * away : away < 0.29f ? 1.50f - 1.5f * (away - 0.13f) : 0.f);
}

struct Drop
{
    float3 at;
    float3 way;      // m/s
    float  landed;   // s ago, below 0 still falling
    float  age;
    float4 own;
};

Drop DropAt(uint number, bool white, float now, int style)
{
    const float4 first = Random(number + 1u);
    const float  lasts = white ? 2.45f : 0.62f, turn = now / lasts + first.x;
    const float4 own = Random(number + 1u + 7919u * (uint)(int)(floor(turn) + 1.f));
    Drop drop;
    drop.own = own;
    drop.age = frac(turn) * lasts;

    // From below the cloud. What falls keeps some of the way it had there.
    const float  angle = 6.2831853f * own.x, far = 0.86f * cloudSize * sqrt(own.y);
    const float3 from = CloudBefore(drop.age + seconds - now), keeps = white ? 0.80f : 0.72f;
    const float  heavy = white ? 0.f : 4.9f, fast = white ? 0.88f + 0.25f * own.z : 2.6f + 0.5f * own.z;
    const float3 start = lerp(from, cloud, keeps) + float3(far * cos(angle), -0.26f * cloudSize, far * sin(angle));
    drop.way = float3(cloudWay.x * keeps.x, -fast - 2.f * heavy * drop.age, cloudWay.z * keeps.z);
    drop.at = start - float3(0.f, fast * drop.age + heavy * drop.age * drop.age, 0.f);
    if (white)
    {
        const float2 swing = float2(2.1f, 1.7f) * now + 6.2831853f * own.zw;
        drop.at.xz += saturate(drop.age * 2.f) * 0.045f * float2(sin(swing.x), cos(swing.y));
    }

    const float ground = Top(drop.at.xz), falls = max(start.y - ground, 0.f);
    const float whole = white ? falls / fast : (sqrt(fast * fast + 4.f * heavy * falls) - fast) / (2.f * heavy);
    drop.landed = drop.age - whole;
    if (drop.landed > 0.f)
        drop.at.y = ground + 0.004f;
    return drop;
}

VS_OUT VS_Main(uint id : SV_VertexID)
{
    static const float2 CORNERS[6] = { float2(-1, -1), float2(1, -1), float2(1, 1), float2(-1, -1), float2(1, 1), float2(-1, 1) };
    const uint number = id / 6;
    const bool white = number >= RAIN;
    VS_OUT output;
    output.pos = float4(0.f, 0.f, -1.f, 1.f);   // not seen
    output.at = CORNERS[id % 6];
    output.world = 0.f;
    output.look = 0.f;
    output.pixels = 1.f;
    const float much = (white ? snow : rain) * cloudThere;
    if ((white ? number - RAIN + 0.5f : number + 0.5f) / (white ? SNOW : RAIN) > much)
        return output;

    // Where it is decides how it is drawn, and that when it moves.
    Drop drop = DropAt(number, white, seconds, REAL);
    const int style = StyleAt(drop.at);
    if (style != REAL)
    {
        // Fewer and larger ones.
        if (number % (white ? (style == COMIC ? 2u : 3u) : 4u) != 0u)
            return output;
        drop = DropAt(number, white, TimeOf(style), style);
    }

    const float3 way = drop.at - cameraPosition;
    const float  distance = length(way), pixel = 2.f * halfView.y / size.y * distance;
    float shown = saturate((distance - 0.25f) / 0.4f) * saturate(drop.age * (white ? 5.f : 30.f));
    float3 aside = cameraRight, along = cameraUp;
    float2 half_;
    float  kind = white ? 2.f : 0.f;
    if (white)
    {
        float radius = 0.0055f + 0.0065f * drop.own.w;
        if (style != REAL)
        {
            radius = style == COMIC ? 0.017f + 0.017f * drop.own.w * drop.own.w : 0.024f + 0.012f * drop.own.w;
            const float turn = style == SKETCH ? 0.35f * (Hash(float2(number, floor(seconds * 8.f))) - 0.5f) + 3.f * drop.own.z : 0.f;
            aside = cameraRight * cos(turn) + cameraUp * sin(turn);
            along = cameraUp * cos(turn) - cameraRight * sin(turn);
        }
        half_ = max(radius, 0.8f * pixel);
        shown *= radius / half_.x * saturate(1.f - drop.landed / 0.35f);
    }
    else if (drop.landed < 0.f)
    {
        // As long as its way in a 45th of a second, as a camera would see it.
        along = normalize(drop.way);
        aside = normalize(cross(along, way));
        const float wide = style == COMIC ? 0.0115f : style == SKETCH ? 0.0050f : 0.0028f;
        half_ = float2(max(wide, 0.6f * pixel), (style == COMIC ? 0.017f : 0.011f) * length(drop.way) * (style == REAL ? 1.f : 0.7f + 0.6f * drop.own.w));
        shown *= pow(wide / half_.x, 0.6f);
        drop.at -= along * half_.y;
    }
    else
    {
        // Bursts: a few small drops that jump up.
        const float part = drop.landed / 0.13f;
        kind = 1.f;
        half_ = float2(0.028f, 0.022f) * (0.45f + 0.75f * part) * (0.7f + 0.6f * drop.own.w) * (style == REAL ? 1.f : 1.9f);
        shown *= saturate(1.f - part);
        drop.at.y += half_.y;
    }
    if (shown <= 0.01f)
        return output;

    output.world = drop.at + aside * output.at.x * half_.x + along * output.at.y * half_.y;
    output.pos = OnScreen(output.world);
    output.look = float4(kind, style, shown, drop.own.z);
    output.pixels = half_ / pixel;
    return output;
}

// How much of a pixel is inside, from how many pixels it is from the edge.
float Covered(float inside) { return saturate(inside + 0.5f); }

// How far from a line between two places.
float FromLine(float2 at, float2 from, float2 to)
{
    const float2 way = to - from;
    return length(at - from - way * saturate(dot(at - from, way) / dot(way, way)));
}

// Flat and with an outline in the comic, a few pencil strokes in the sketch.
float4 Drawn(VS_OUT input)
{
    const float  kind = input.look.x, own = input.look.w, scale = size.y / 1080.f;
    const bool   comic = input.look.y == COMIC;
    const float2 at = input.at * input.pixels;            // pixels from its middle
    const float  ink = comic ? clamp(0.28f * min(input.pixels.x, input.pixels.y), 0.9f * scale, 3.f * scale) : 0.f;
    if (input.look.z < 0.25f)
        discard;
    const float  grain = 0.62f + 0.5f * Noise(input.pos.xy / scale * 0.85f);
    static const float3 LEAD = float3(0.15f, 0.15f, 0.18f);
    if (kind > 1.5f)
    {
        if (comic)
        {
            const float inside = input.pixels.x - 0.7f - length(at);
            return float4(lerp(INK, 1.f, Covered(inside - ink)), Covered(inside));
        }
        // A star of three strokes.
        float away = 1000.f;
        [unroll] for (int i = 0; i < 3; ++i)
        {
            const float  angle = 1.0472f * i + 0.12f * i * (own - 0.5f), long_ = (0.75f + 0.25f * frac(own * 7.f + 0.37f * i)) * (input.pixels.x - 1.f);
            const float2 arm = long_ * float2(cos(angle), sin(angle));
            away = min(away, FromLine(at, -arm, arm));
        }
        return float4(LEAD, saturate(Covered(0.75f * scale - away) * grain));
    }
    if (kind > 0.5f)
    {
        // Strokes that fly apart from where it fell.
        float away = 1000.f;
        [unroll] for (int i = 0; i < 3; ++i)
        {
            const float2 way = normalize(float2((i - 1.f) * 1.1f + 0.5f * (own - 0.5f), 1.f)), start = float2(0.f, -0.95f * input.pixels.y);
            away = min(away, FromLine(at, start + way * 0.7f * input.pixels.y, start + way * 1.45f * input.pixels.y));
        }
        if (comic)
            return float4(lerp(INK, 1.f, Covered(1.3f * scale - away)), Covered(2.6f * scale - away));
        return float4(LEAD, saturate(Covered(0.7f * scale - away) * grain));
    }
    // A drop as a long wedge, thicker below.
    const float wide = (0.35f + 0.65f * saturate(0.5f - 0.5f * input.at.y)) * input.pixels.x;
    const float inside = min(wide - abs(at.x), input.pixels.y - abs(at.y));
    if (comic)
        return float4(lerp(INK, own < 0.5f ? float3(0.45f, 0.95f, 1.f) : 1.f, Covered(inside - ink)), Covered(inside));
    return float4(LEAD, saturate(Covered(min(inside, 0.8f * scale - abs(at.x + scale * (Noise(at.yy / (9.f * scale) + own * 50.f) - 0.5f)))) * grain));
}

float4 PS_Main(VS_OUT input) : SV_Target
{
    const Seen seen = Look(input.pos.xy);
    if (length(input.world - cameraPosition) - 0.02f > seen.distance)
        discard;
    [branch] if (input.look.y != REAL)
        return Drawn(input);
    const float2 at = input.at;
    if (input.look.x > 1.5f)
        return float4(0.97f, 0.98f, 1.f, input.look.z * smoothstep(1.f, 0.35f, length(at)));
    if (input.look.x > 0.5f)
    {
        // Each on its own low curve away from the middle.
        float there = 0.f;
        [unroll] for (int i = 0; i < 5; ++i)
        {
            const float side = (i - 2.f) * 0.42f + 0.25f * (Hash(float2(i, input.look.w * 91.f)) - 0.5f);
            const float2 drop = float2(side, -0.75f + 1.3f * Hash(float2(i + 7.f, input.look.w * 57.f)) * (1.f - 0.5f * abs(side)));
            there = max(there, smoothstep(0.20f, 0.06f, length(at - drop)));
        }
        return float4(0.90f, 0.94f, 0.98f, 0.75f * input.look.z * there);
    }
    // Glass: bright in the middle and at one side a little darker, thin where it comes from.
    const float edge = saturate(1.f - at.x * at.x), ends = saturate((1.f - abs(at.y)) * 2.5f) * (0.35f + 0.65f * saturate(0.5f + 0.5f * at.y));
    return float4(lerp(float3(0.34f, 0.42f, 0.54f), float3(0.98f, 0.99f, 1.f), smoothstep(0.55f, -0.25f, at.x)), 0.85f * input.look.z * edge * ends);
}
