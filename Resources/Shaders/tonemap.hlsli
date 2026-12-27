// Final pass of the HDR pipeline: the water around the camera when it is under water, bloom, ACES filmic
// tone mapping, and gamma for an LDR target.
#include "fullscreen.hlsli"
#include "water_common.hlsli"

cbuffer cbToneMapping : register(b0)
{
    float  bloomIntensity;
    float  time;
    float2 halfView;                              // tangent of half the view, sideways and up
    float3 waterColor;      float waterDensity;   // 0: not under water
    float3 cameraPosition;  float waterSurface;   // height
    float3 cameraRight;     float waterLight;
    float3 cameraUp;        float padding0;
    float3 cameraForward;   float padding1;
};

Texture2D sceneColorTexture : register(t0);
Texture2D bloomTexture : register(t1);
Texture2D worldPosTexture : register(t2);
SamplerState clamped : register(s2);

// Narkowicz 2015 ACES filmic fit
float3 ACESFilm(float3 x)
{
    float a = 2.51;
    float b = 0.03;
    float c = 2.43;
    float d = 0.59;
    float e = 0.14;

    return saturate(
        (x*(a*x+b))
        /
        (x*(c*x+d)+e)
    );
}

float3 UnderWater(float3 color, float2 uv)
{
    const float2 side = (uv * 2.f - 1.f) * float2(1.f, -1.f) * halfView;
    const float3 way = normalize(cameraForward + side.x * cameraRight + side.y * cameraUp);
    const float4 at = worldPosTexture.SampleLevel(clamped, uv, 0);

    float distance = at.w > 0.99f ? length(at.xyz - cameraPosition) : 60.f;
    const float up = waterSurface - cameraPosition.y;
    const bool  leaves = way.y > 0.f && up / max(way.y, 1e-4f) < distance;
    if (leaves)
        distance = up / way.y;
    else if (at.w > 0.99f)
        color *= lerp(1.f, Caustics(at.xz + 0.3f * (waterSurface - at.y), time), 0.7f);

    const float3 around = waterColor * waterLight * (1.f + 0.6f * way.y);
    return color * exp(-WaterLoss(waterColor, waterDensity) * distance)
         + around * (1.f - exp(-0.55f * waterDensity * distance));
}

float4 PS_Main(VS_OUT input) : SV_Target
{
    float3 hdr = sceneColorTexture.Sample(clamped, input.uv).rgb;
    if (waterDensity > 0.f)
    {
        const float2 sway = 0.0022f * float2(sin(input.uv.y * 19.f + time * 1.7f), sin(input.uv.x * 23.f + time * 1.3f));
        const float2 uv = clamp(input.uv + sway, 0.001f, 0.999f);
        hdr = UnderWater(sceneColorTexture.Sample(clamped, uv).rgb, uv);
    }
    hdr += bloomTexture.Sample(clamped, input.uv).rgb * bloomIntensity;

    // A little darker towards the corners.
    const float2 off = input.uv - 0.5f;
    hdr *= 1.f - 0.45f * dot(off, off);

    const float3 color = pow(ACESFilm(hdr), 1.0 / 2.2);
    // Less than one step of the display, so that slow changes have no visible bands.
    return float4(color + (PixelNoise(input.pos.xy) - 0.5f) / 255.f, 1.0f);
}
