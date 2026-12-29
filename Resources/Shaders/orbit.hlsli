// The way of a planet or the Moon around, as a thin ribbon. Hidden behind the balls.
cbuffer cbOrbit : register(b0)
{
    float3 right;   float halfWidth;     // tangents of half the view
    float3 up;      float halfHeight;
    float3 forward; float pixel;         // tangent of one
    float4 color;
    float4 balls[11];                    // middle from the eye, radius
};

StructuredBuffer<float4> points : register(t5);   // from the eye

struct VS_OUT
{
    float4 pos  : SV_Position;
    float3 at   : POSITION;
    float  side : TEXCOORD;
};

float3 InView(float3 at) { return float3(dot(at, right), dot(at, up), dot(at, forward)); }

VS_OUT VS_Main(uint id : SV_VertexID)
{
    const uint corner = id % 6, first = id / 6;
    const bool atEnd = corner == 1 || corner == 2 || corner == 4;
    const float side = corner == 2 || corner == 4 || corner == 5 ? 1.f : -1.f;
    float3 a = points[first].xyz, b = points[first + 1].xyz;
    float3 viewA = InView(a), viewB = InView(b);
    VS_OUT output;
    output.pos = float4(0.f, 0.f, 0.f, 1.f);
    output.at = 0.f;
    output.side = 0.f;
    if (viewA.z > 0.f || viewB.z > 0.f)
    {
        // Cut off what is behind the eye.
        const float nearest = 1e-3f * max(viewA.z, viewB.z);
        const float cutA = viewA.z < nearest ? (nearest - viewA.z) / (viewB.z - viewA.z) : 0.f;
        const float cutB = viewB.z < nearest ? (nearest - viewB.z) / (viewA.z - viewB.z) : 0.f;
        const float3 startAt = lerp(a, b, cutA), endAt = lerp(b, a, cutB);
        const float3 start = InView(startAt), end = InView(endAt);
        const float2 onStart = start.xy / start.z, onEnd = end.xy / end.z;
        const float2 along = onEnd - onStart, across = float2(-along.y, along.x) / max(length(along), 1e-9f);
        const float3 here = atEnd ? end : start;
        const float2 on = (atEnd ? onEnd : onStart) + across * side * 1.5f * pixel;
        output.pos = float4(on.x / halfWidth, on.y / halfHeight, 0.5f, 1.f) * here.z;
        output.at = atEnd ? endAt : startAt;
        output.side = side * 1.5f;
    }
    return output;
}

float4 PS_Main(VS_OUT input) : SV_Target
{
    const float far = length(input.at);
    const float3 way = input.at / far;
    float shown = saturate(1.4f - abs(input.side));
    [loop] for (int i = 0; i < 11; ++i)
    {
        const float along = dot(balls[i].xyz, way);
        const float3 aside = balls[i].xyz - way * along;
        const float inside = balls[i].w * balls[i].w - dot(aside, aside);
        if (along > 0.f && inside > 0.f && far > along - sqrt(inside))
            shown = 0.f;
    }
    return float4(color.rgb, color.a * shown);
}
