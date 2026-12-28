// Water of a volume whose surface moves (ZNSim::WaveRule), and in basins. The mesh follows the waves; this
// adds small ripples, bends what is seen through it, takes away light with depth, and reflects the sky and
// what is around. It reads the picture so far (ZNShader::ReadScene), so nothing is blended.
#include "water_common.hlsli"

cbuffer cbTransform : register(b0)
{
    row_major float4x4 gWorld;
    row_major float4x4 gView;
    row_major float4x4 gProjection;
};

cbuffer cbMaterial : register(b1)
{
    float4 albedoColor;   // a: how much one metre of it hides
    float  metallic;
    float  ripples;       // in place of roughness: 0 is as smooth as slime
    float  ao;
    float  padding;
};

// See cbForwardLight in forward_pbr_common.hlsli.
cbuffer cbForwardLight : register(b2)
{
    float3 lightDirection; float lightIntensity;
    float3 lightColor;     float ambientIntensity;
    float3 viewPosition;   int   spotCount;
    float4 spots[8];
    row_major float4x4 lightViewProj;
    float3 shadow;         float time;
};

Texture2D    sceneColor    : register(t0);
Texture2D    sceneWorldPos : register(t1);
TextureCube  sky           : register(t2);
TextureCube  irradiance    : register(t4);
SamplerState sampler0 : register(s0);
SamplerState clamped  : register(s2);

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

// How steep small ripples are here. Those smaller than a pixel are left out.
float2 RippleSlope(float2 at, float pixel)
{
    float2 slope = 0.f;
    float  size = 1.1f, strength = 0.030f, angle = 0.4f;
    [unroll] for (int i = 0; i < 7; ++i)
    {
        const float2 way = float2(cos(angle), sin(angle));
        const float  k = 6.2831853f / size;
        const float  bend = 1.7f * Noise(at * 0.8f / size + i * 5.3f + 0.15f * time);
        slope += way * strength * cos(dot(at, way) * k + time * sqrt(9.81f * k) * 0.55f + bend * 3.f) * saturate(1.5f - 4.f * pixel / size);
        size *= 0.62f;
        strength *= 0.90f;
        angle += 2.1f;
    }
    return slope;
}

float2 ToScreen(float3 at)
{
    const float4 clip = mul(mul(float4(at, 1.f), gView), gProjection);
    return clip.w > 1e-3f ? clip.xy / clip.w * float2(0.5f, -0.5f) + 0.5f : -1.f;
}

// The sky, or what stands in front of it and is on the screen.
float3 Reflection(float3 at, float3 way, float noise)
{
    float3 color = sky.SampleLevel(sampler0, way, 0).rgb;
    float  gone = 0.f, pace = 0.06f;
    [loop] for (int i = 0; i < 26; ++i)
    {
        gone += pace * (i == 0 ? 0.4f + noise : 1.f);
        const float3 here = at + way * gone;
        const float2 uv = ToScreen(here);
        if (any(uv < 0.f) || any(uv > 1.f))
            break;
        const float4 there = sceneWorldPos.SampleLevel(clamped, uv, 0);
        const float  behind = length(here - viewPosition) - length(there.xyz - viewPosition);
        if (there.w > 0.99f && behind > 0.f && behind < 1.5f * pace + 0.05f && there.y > at.y - 0.02f)
        {
            const float2 side = saturate(min(uv, 1.f - uv) * 12.f);
            return lerp(color, sceneColor.SampleLevel(clamped, uv, 0).rgb, side.x * side.y);
        }
        pace *= 1.17f;
    }
    return color;
}

float4 PS_Main(VS_OUT input) : SV_Target
{
    const float3 toEye = viewPosition - input.worldPos;
    const float  distance = length(toEye);
    const float3 V = toEye / distance;
    const float3 smooth = normalize(input.worldNml);
    const float  pixel = max(length(ddx(input.worldPos)), length(ddy(input.worldPos)));
    const bool   surface = smooth.y > 0.5f, below = dot(smooth, V) < 0.f;
    if (!surface && below)
        discard;   // the far wall of a tank

    float3 N = smooth;
    if (surface && ripples > 0.f)
    {
        const float2 slope = RippleSlope(input.worldPos.xz, pixel) * ripples;
        N = normalize(N - float3(slope.x, 0.f, slope.y));
    }
    const float3 bent = N - float3(0.f, surface ? 1.f : 0.f, 0.f) - (surface ? 0.f : smooth);

    // What is seen through it, moved by the slope: the deeper, the more.
    uint width, height;
    sceneColor.GetDimensions(width, height);
    const float2 uv = input.pos.xy / float2(width, height);
    const float4 straight = sceneWorldPos.SampleLevel(clamped, uv, 0);
    const float  shift = straight.w > 0.f ? min(0.30f, 0.35f * max(length(straight.xyz - viewPosition) - distance, 0.f)) : 0.30f;
    const float2 move = mul(float4(bent, 0.f), gView).xy * float2(1.f, -1.f) * shift / max(distance, 1.2f);
    float2 through = clamp(uv + move, 0.001f, 0.999f);
    float4 behind = sceneWorldPos.SampleLevel(clamped, through, 0);
    if (behind.w > 0.f && length(behind.xyz - viewPosition) < distance)   // stands in front of the water
    {
        through = uv;
        behind = sceneWorldPos.SampleLevel(clamped, through, 0);
    }
    float3 color = sceneColor.SampleLevel(clamped, through, 0).rgb;

    const float3 L = normalize(-lightDirection);
    const float3 light = irradiance.SampleLevel(sampler0, float3(0.f, 1.f, 0.f), 0).rgb * ambientIntensity
                       + lightColor * lightIntensity * saturate(L.y) * 0.3183f;
    const float  density = -log(1.f - min(albedoColor.a, 0.9999f));

    if (below)
    {
        // From under water the world above is only seen through a round window; beside it, the water itself.
        const float window = smoothstep(0.58f, 0.74f, abs(dot(N, V)));
        return float4(lerp(albedoColor.rgb * light * 1.3f, color, window), 1.f);
    }

    const float kDeepest = 2.5f;   // a tank that stands free has nothing behind it
    const float deep = behind.w > 0.f ? clamp(length(behind.xyz - viewPosition) - distance, 0.f, kDeepest) : kDeepest;
    if (behind.w > 0.99f && ripples > 0.f)
        color *= lerp(1.f, Caustics(behind.xz + L.xz / max(L.y, 0.2f) * max(input.worldPos.y - behind.y, 0.f), time), 0.75f * saturate(deep * 2.5f) * saturate(lightIntensity));
    color = color * exp(-WaterLoss(albedoColor.rgb, density) * deep)
          + albedoColor.rgb * light * (1.f - exp(-0.55f * density * deep));

    float3 R = reflect(-V, N);
    if (surface)
        R.y = max(R.y, 0.01f);
    const float facing = saturate(dot(N, V));
    const float fresnel = 0.02f + 0.98f * pow(1.f - facing, 5.f);
    color = lerp(color, Reflection(input.worldPos, normalize(R), PixelNoise(input.pos.xy)), surface ? fresnel : 0.6f * fresnel);

    const float shine = saturate(dot(N, normalize(V + L)));
    color += lightColor * lightIntensity * (pow(shine, 1400.f) * 7.f + pow(shine, 250.f) * 0.06f) * saturate(4.f * L.y) * (surface ? 1.f : 0.3f);
    color = lerp(color, light * 0.8f, 0.55f * saturate(input.crest) * saturate(smooth.y));
    return float4(color, 1.f);
}
