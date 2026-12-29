// Behind the Earth: the stars, the sun and the air around it. The ground is drawn over it.
#include "atmosphere.hlsli"
#include "fullscreen.hlsli"

cbuffer cbGlobeSky : register(b0)
{
    float3 forward; float halfWidth;    // tangents of half the view
    float3 right;   float halfHeight;
    float3 up;      float starlight;
    float3 eye;     float padding0;     // in radii of the Earth
    float3 sun;     float padding1;
    float4 toStars[3];                  // rows: from here to the picture of the stars
};

TextureCube  stars    : register(t0);
SamplerState sampler0 : register(s0);

float4 PS_Main(VS_OUT input) : SV_Target
{
    const float2 at = float2(input.uv.x * 2.f - 1.f, 1.f - input.uv.y * 2.f);
    const float3 way = normalize(forward + at.x * halfWidth * right + at.y * halfHeight * up);

    // Well inside the Earth the ground covers it anyway.
    const float along = dot(eye, way);
    const float3 aside = eye - way * along;
    const float nearest = dot(aside, aside);
    if (along < 0.f && nearest < 0.99f)
        return float4(0.f, 0.f, 0.f, 1.f);

    float3 color = 0.f;
    float distance = 1e6f;
    if (along < 0.f && nearest < 1.f)
        distance = -along - sqrt(1.f - nearest);
    else
    {
        const float3 star = float3(dot(toStars[0].xyz, way), dot(toStars[1].xyz, way), dot(toStars[2].xyz, way));
        color = stars.Sample(sampler0, star).rgb * starlight;
        // As large as it looks, a quarter of a degree from the middle to the edge.
        const float off = length(cross(way, sun));
        if (dot(way, sun) > 0.f)
            color += 60.f * (1.f - smoothstep(0.0044f, 0.0050f, off)) * float3(1.f, 0.95f, 0.88f);
    }

    float3 left;
    const float3 air = AirLight(eye, way, distance, sun, left);
    return float4(color * left + air, 1.f);
}
