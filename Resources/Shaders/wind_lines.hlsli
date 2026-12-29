// Lines that go with the wind (Globe/WindLines), as thin ribbons a few kilometres above the ground.
cbuffer cbLines : register(b0)
{
    float3 right;   float halfWidth;     // tangents of half the view
    float3 up;      float halfHeight;
    float3 forward; float pixel;         // tangent of one
    float3 eye;     float perLine;       // from the middle of the Earth, in its radii; points of a line
};

struct Point { float4 at, up; };         // from the eye, how much it is shown; from the middle of the Earth, metres a second
StructuredBuffer<Point> points : register(t5);

struct VS_OUT
{
    float4 pos   : SV_Position;
    float4 color : COLOR;
    float  side  : TEXCOORD;
};

float3 InView(float3 at) { return float3(dot(at, right), dot(at, up), dot(at, forward)); }

VS_OUT VS_Main(uint id : SV_VertexID)
{
    const uint corner = id % 6, piece = id / 6, pieces = uint(perLine) - 1;
    const uint first = piece / pieces * uint(perLine) + piece % pieces;
    const bool atEnd = corner == 1 || corner == 2 || corner == 4;
    const float side = corner == 2 || corner == 4 || corner == 5 ? 1.9f : -1.9f;
    const Point a = points[first], b = points[first + 1];
    const float3 start = InView(a.at.xyz), end = InView(b.at.xyz);
    VS_OUT output;
    output.pos = float4(0.f, 0.f, 0.f, 1.f);
    output.color = 0.f;
    output.side = side;
    const float4 at = atEnd ? b.at : a.at;
    // Not behind the eye, and not on the other side of the Earth.
    if (start.z > 0.f && end.z > 0.f && dot(a.up.xyz, eye) > 1.f)
    {
        const float2 onStart = start.xy / start.z, onEnd = end.xy / end.z, along = onEnd - onStart;
        const float2 across = float2(-along.y, along.x) / max(length(along), 1e-9f);
        const float2 on = (atEnd ? onEnd : onStart) + across * side * pixel;
        output.pos = float4(on.x / halfWidth, on.y / halfHeight, 0.5f, 1.f);
        const float fast = saturate(a.up.w / 22.f);
        const float3 color = lerp(lerp(float3(0.35f, 0.65f, 1.0f), float3(0.75f, 1.0f, 0.85f), saturate(2.f * fast)), float3(1.f, 0.75f, 0.35f), saturate(2.f * fast - 1.f));
        output.color = float4(1.3f * color, at.w * (0.35f + 0.65f * saturate(a.up.w / 8.f)) * saturate(6.f * (dot(a.up.xyz, eye) - 1.f) / length(eye)));
    }
    return output;
}

float4 PS_Main(VS_OUT input) : SV_Target
{
    return float4(input.color.rgb, input.color.a * saturate(1.9f - abs(input.side)));
}
