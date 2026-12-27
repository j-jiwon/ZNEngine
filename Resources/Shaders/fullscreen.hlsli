// One triangle over the whole target, without a vertex buffer (see Graphics/Effects).

struct VS_OUT
{
    float4 pos : SV_Position;
    float2 uv  : TEXCOORD;
};

VS_OUT VS_Main(uint id : SV_VertexID)
{
    VS_OUT output;
    output.uv  = float2((id << 1) & 2, id & 2);
    output.pos = float4(output.uv * float2(2.f, -2.f) + float2(-1.f, 1.f), 0.f, 1.f);
    return output;
}
