// Two things that darken a point, each 1 where nothing does:
//   r: how much of its surroundings is hidden by what is close to it (corners, below furniture)
//   g: how much of the sun reaches it, sharp close to what casts the shadow and softer further away
// Both with few samples that differ per pixel; occlusion_blur.hlsli evens them out.
#include "fullscreen.hlsli"
#include "occlusion_common.hlsli"

Texture2D worldPosTexture : register(t0);
Texture2D normalTexture   : register(t1);
Texture2D shadowDepth     : register(t2);   // both are the shadow map: Metal tells reading and
Texture2D shadowMap       : register(t3);   // comparing apart
SamplerComparisonState shadowSampler : register(s1);
// For wide corners, a quarter as wide and high: see occlusion_wide.hlsli.
Texture2D wideTexture   : register(t4);
Texture2D smallPosition : register(t5);
Texture2D smallNormal   : register(t6);

float Sunlight(float3 at, float3 normal, float noise)
{
    if (shadowMapSize < 1.f)
        return 1.f;
    // Lengths of a metre in the map: the light has no perspective.
    const float3 x = float3(lightViewProj._11, lightViewProj._21, lightViewProj._31);
    const float3 y = float3(lightViewProj._12, lightViewProj._22, lightViewProj._32);
    const float3 z = float3(lightViewProj._13, lightViewProj._23, lightViewProj._33);
    const float3 scale = float3(length(x), length(y), length(z));
    if (min(scale.x, min(scale.y, scale.z)) < 1e-6f)
        return 1.f;
    const float texel = 2.f / (scale.x * shadowMapSize);

    const float3 clip = mul(float4(at + normal * texel * 1.2f, 1.f), lightViewProj).xyz;
    if (any(abs(clip.xy) > 0.995f) || clip.z < 0.f || clip.z > 1.f)
        return 1.f;
    const float2 uv = clip.xy * float2(0.5f, -0.5f) + 0.5f;
    const float2 metre = 0.5f * scale.xy;

    // The surface itself rises or falls next to the point: follow it, or it would shade itself.
    const float3 lit = float3(dot(normal, x) / scale.x, dot(normal, y) / scale.y, dot(normal, z) / scale.z);
    const float2 rise = clamp(-lit.xy / (abs(lit.z) < 0.15f ? (lit.z < 0.f ? -0.15f : 0.15f) : lit.z), -4.f, 4.f);
    const float  bias = 0.6f * texel;

    // How far away is what is in the way?
    static const int kSearch = 10;
    static const float kWidest = 0.22f;
    float found = 0.f, total = 0.f;
    [loop] for (int i = 0; i < kSearch; ++i)
    {
        const float angle = i * GOLDEN + noise * 6.2831853f;
        const float2 off = kWidest * sqrt((i + 0.5f) / kSearch) * float2(cos(angle), sin(angle));
        const float  mine = clip.z + (dot(off, rise) - bias) * scale.z;
        const float  there = shadowDepth.SampleLevel(clamped, uv + off * metre * float2(1.f, -1.f), 0).r;
        if (there < mine)
        {
            total += (mine - there) / scale.z;
            found += 1.f;
        }
    }
    if (found < 0.5f)
        return 1.f;
    // Fades out where the map ends.
    const float inside = saturate(20.f * (1.f - max(abs(clip.x), abs(clip.y))));
    if (found > kSearch - 0.5f)
        return 1.f - inside;
    const float radius = clamp(0.013f * total / found, 1.3f * texel, kWidest);

    static const int kSamples = 20;
    float sun = 0.f;
    [loop] for (int j = 0; j < kSamples; ++j)
    {
        const float angle = j * GOLDEN + noise * 6.2831853f;
        const float2 off = radius * sqrt((j + 0.5f) / kSamples) * float2(cos(angle), sin(angle));
        const float  mine = clip.z + (dot(off, rise) - bias) * scale.z;
        sun += shadowMap.SampleCmpLevelZero(shadowSampler, uv + off * metre * float2(1.f, -1.f), mine);
    }
    return lerp(1.f, sun / kSamples, inside);
}

// From the four closest of the small picture that show the same surface.
float Wide(int2 pixel, float3 at, float3 normal)
{
    int2 size;
    wideTexture.GetDimensions(size.x, size.y);
    const float2 where = (float2(pixel) + 0.5f) / SMALLER - 0.5f;
    const int2 first = int2(floor(where));
    const float2 part = where - float2(first);
    const float same = 0.02f + 0.01f * length(at - cameraPosition);
    float sum = 0.f, weights = 0.f;
    [unroll] for (int i = 0; i < 4; ++i)
    {
        const int2 off = int2(i & 1, i >> 1);
        const int3 there = int3(clamp(first + off, 0, size - 1), 0);
        const float2 near = lerp(1.f - part, part, float2(off));
        const float4 other = smallPosition.Load(there);
        const float3 facing = smallNormal.Load(there).xyz * 2.f - 1.f;
        const float  weight = (near.x * near.y + 0.01f) * (other.w > 0.5f ? 1.f : 0.f)
                            * (saturate(1.f - abs(dot(other.xyz - at, normal)) / same) * saturate(4.f * dot(facing, normal) - 3.f) + 0.001f);
        sum += weight * wideTexture.Load(there).r;
        weights += weight;
    }
    return weights > 0.f ? sum / weights : 1.f;
}

float4 PS_Main(VS_OUT input) : SV_Target
{
    const float4 at = worldPosTexture.Load(int3(input.pos.xy, 0));
    if (at.w < 0.5f)
        return 1.f;
    const float3 normal = normalize(normalTexture.Load(int3(input.pos.xy, 0)).xyz * 2.f - 1.f);
    const float  noise = PixelNoise(input.pos.xy);
    const float  sun = dot(normal, toLight) > 0.f ? Sunlight(at.xyz, normal, noise) : 0.f;
    float open = Openness(worldPosTexture, smallPosition, at.xyz, normal, input.uv, noise, clamp(0.14f * length(at.xyz - cameraPosition), 0.12f, 0.9f), 0.2f, 2.1f, 18);
    [branch] if (softCorners > 0.f)
        open *= Wide(int2(input.pos.xy), at.xyz, normal);
    return float4(open, sun, 0.f, 1.f);
}
