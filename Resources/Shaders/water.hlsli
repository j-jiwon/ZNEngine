// The top and sides of a volume whose surface moves (ZNSim::WaveRule). The mesh itself follows the
// waves; this shades them: sun and sky on the slopes, light crests. Forward pass, alpha blending.

cbuffer cbTransform : register(b0)
{
    row_major float4x4 gWorld;
    row_major float4x4 gView;
    row_major float4x4 gProjection;
};

cbuffer cbMaterial : register(b1)
{
    float4 albedoColor;
};

// The start of cbForwardLight, see forward_pbr_common.hlsli.
cbuffer cbForwardLight : register(b2)
{
    float3 lightDirection; float lightIntensity;
    float3 lightColor;     float ambientIntensity;
    float3 viewPosition;   int   spotCount;
};

TextureCube  irradiance : register(t4);
SamplerState sampler0   : register(s0);

struct VS_IN
{
    float3 pos    : POSITION;
    float4 color  : COLOR;      // r: 1 on calm water, 0 on a crest
    float2 uv     : TEXCOORD;
    float3 normal : NORMAL;
};

struct VS_OUT
{
    float4 pos      : SV_Position;
    float3 worldPos : TEXCOORD0;
    float3 worldNml : TEXCOORD1;
    float  crest    : TEXCOORD2;
};

VS_OUT VS_Main(VS_IN input)
{
    VS_OUT output = (VS_OUT)0;
    float4 wp       = mul(float4(input.pos, 1.f), gWorld);
    output.pos      = mul(mul(wp, gView), gProjection);
    output.worldPos = wp.xyz;
    output.worldNml = mul(float4(input.normal, 0.f), gWorld).xyz;
    output.crest    = 1.f - input.color.r;
    return output;
}

float4 PS_Main(VS_OUT input) : SV_Target
{
    float3 N = normalize(input.worldNml);
    float3 V = normalize(viewPosition - input.worldPos);
    float3 L = normalize(-lightDirection);
    float  up = saturate(N.y);

    // Slopes towards the light are brighter, the others darker: that is what makes waves readable.
    float slope = dot(N, L) - L.y;
    float3 color = albedoColor.rgb * max(0.25f, 1.f + 1.6f * slope * up);

    float  fresnel = 0.02f + 0.98f * pow(1.f - saturate(abs(dot(N, V))), 5.f);
    float3 sky = irradiance.SampleLevel(sampler0, reflect(-V, N), 0).rgb * ambientIntensity;
    color = lerp(color, sky, fresnel);

    float  glint = pow(saturate(dot(N, normalize(V + L))), 180.f) * up;
    float  crest = saturate(input.crest) * up;
    color += lightColor * lightIntensity * glint;
    color  = lerp(color, float3(0.85f, 0.95f, 1.f), 0.7f * crest);

    float alpha = saturate(albedoColor.a + fresnel * 0.5f + glint + 0.5f * crest);
    return float4(color, alpha);
}
