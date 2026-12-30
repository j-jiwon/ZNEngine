// The glass of a mirror. The picture in it was drawn for the same pixels: see Graphics/Effects/ZNMirror.

cbuffer cbMirror : register(b0)
{
    row_major float4x4 viewProjection;
    float3 middle; float padding;
    float3 across; float padding2;   // half of it
    float3 up;     float padding3;
};
Texture2D picture : register(t0);

struct VS_OUT
{
    float4 pos : SV_Position;
    float2 on  : TEXCOORD;   // -1..1
};

VS_OUT VS_Main(uint id : SV_VertexID)
{
    static const float2 kCorners[6] = { float2(-1, -1), float2(-1, 1), float2(1, 1), float2(-1, -1), float2(1, 1), float2(1, -1) };
    VS_OUT output;
    output.on = kCorners[id % 6];
    output.pos = mul(float4(middle + output.on.x * across + output.on.y * up, 1.f), viewProjection);
    return output;
}

float4 PS_Main(VS_OUT input) : SV_Target
{
    // Glass over silver takes a little of the light, least of the green. The ground edge is brighter.
    const float2 left = (1.f - abs(input.on)) * float2(length(across), length(up));
    const float  edge = saturate(1.f - min(left.x, left.y) / 0.012f);
    const float3 seen = picture.Load(int3(input.pos.xy, 0)).rgb;
    return float4(seen * lerp(float3(0.90f, 0.93f, 0.91f), 1.25f, edge), 1.f);
}
