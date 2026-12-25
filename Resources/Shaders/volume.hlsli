// A see-through region of a simulated world (ZNSim::Volume): its plain color, a little lighter on
// top, so that a water surface shows. Drawn in the forward pass with alpha blending. No light falls on it;
// `ao` makes it darker for a scene at night.

cbuffer cbTransform : register(b0)
{
    row_major float4x4 gWorld;
    row_major float4x4 gView;
    row_major float4x4 gProjection;
};

cbuffer cbMaterial : register(b1)
{
    float4 albedoColor;
    float  metallic;
    float  roughness;
    float  ao;
    float  padding;
};

struct VS_IN
{
    float3 pos    : POSITION;
    float4 color  : COLOR;
    float2 uv     : TEXCOORD;
    float3 normal : NORMAL;
};

struct VS_OUT
{
    float4 pos      : SV_Position;
    float3 worldNml : NORMAL;
};

VS_OUT VS_Main(VS_IN input)
{
    VS_OUT output = (VS_OUT)0;
    float4 wp       = mul(float4(input.pos, 1.f), gWorld);
    output.pos      = mul(mul(wp, gView), gProjection);
    output.worldNml = mul(float4(input.normal, 0.f), gWorld).xyz;
    return output;
}

float4 PS_Main(VS_OUT input) : SV_Target
{
    float up = saturate(normalize(input.worldNml).y);
    return float4(lerp(albedoColor.rgb, float3(1.f, 1.f, 1.f), 0.35f * up) * ao, albedoColor.a);
}
