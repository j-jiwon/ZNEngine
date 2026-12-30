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
    const float3 from = CloudBefore(drop.age), keeps = white ? 0.80f : 0.72f;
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
    const float much = (white ? snow : rain) * cloudThere;
    if ((white ? number - RAIN + 0.5f : number + 0.5f) / (white ? SNOW : RAIN) > much)
        return output;

    // Where it is decides how it is drawn, and that when it moves.
    Drop drop = DropAt(number, white, seconds, REAL);
    const int style = StyleAt(drop.at);
    if (style != REAL)
        drop = DropAt(number, white, TimeOf(style), style);

    const float3 way = drop.at - cameraPosition;
    const float  distance = length(way), pixel = 2.f * halfView.y / size.y * distance;
    float shown = saturate((distance - 0.25f) / 0.4f) * saturate(drop.age * (white ? 5.f : 30.f));
    float3 aside = cameraRight, along = cameraUp;
    float2 half_;
    float  kind = white ? 2.f : 0.f;
    if (white)
    {
        const float radius = 0.0055f + 0.0065f * drop.own.w;
        half_ = max(radius, 0.8f * pixel);
        shown *= radius / half_.x * saturate(1.f - drop.landed / 0.35f);
    }
    else if (drop.landed < 0.f)
    {
        // As long as its way in a 45th of a second, as a camera would see it.
        along = normalize(drop.way);
        aside = normalize(cross(along, way));
        const float wide = 0.0028f;
        half_ = float2(max(wide, 0.6f * pixel), 0.011f * length(drop.way));
        shown *= pow(wide / half_.x, 0.6f);
        drop.at -= along * half_.y;
    }
    else
    {
        // Bursts: a few small drops that jump up.
        const float part = drop.landed / 0.13f;
        kind = 1.f;
        half_ = float2(0.028f, 0.022f) * (0.45f + 0.75f * part) * (0.7f + 0.6f * drop.own.w);
        shown *= saturate(1.f - part);
        drop.at.y += half_.y;
    }
    if (shown <= 0.01f)
        return output;

    output.world = drop.at + aside * output.at.x * half_.x + along * output.at.y * half_.y;
    output.pos = OnScreen(output.world);
    output.look = float4(kind, style, shown, drop.own.z);
    return output;
}

float4 PS_Main(VS_OUT input) : SV_Target
{
    const Seen seen = Look(input.pos.xy);
    if (length(input.world - cameraPosition) - 0.02f > seen.distance)
        discard;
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
