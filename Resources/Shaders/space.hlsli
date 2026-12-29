// What is behind the Earth: the stars, the sun and the air. For globe_sky.hlsli and globe_sea.hlsli.
cbuffer cbGlobeSky : register(b1)
{
    float3 forward; float halfWidth;    // tangents of half the view
    float3 right;   float halfHeight;
    float3 up;      float starlight;
    float3 skyEye;  float padding0;     // in radii of the Earth
    float3 skySun;  float padding1;
    float4 toStars[3];                  // rows: from here to the picture of the stars
};

TextureCube  stars    : register(t0);
SamplerState sampler0 : register(s0);

float3 WayOf(float2 uv)
{
    const float2 at = float2(uv.x * 2.f - 1.f, 1.f - uv.y * 2.f);
    return normalize(forward + at.x * halfWidth * right + at.y * halfHeight * up);
}

float3 Sky(float3 way, float3 from, float3 light)
{
    // Well inside the Earth the ground covers it anyway.
    const float along = dot(from, way);
    const float3 aside = from - way * along;
    const float nearest = dot(aside, aside);
    if (along < 0.f && nearest < 0.99f)
        return 0.f;

    float3 color = 0.f;
    float distance = 1e6f;
    if (along < 0.f && nearest < 1.f)
        distance = -along - sqrt(1.f - nearest);
    else
    {
        const float3 star = float3(dot(toStars[0].xyz, way), dot(toStars[1].xyz, way), dot(toStars[2].xyz, way));
        color = stars.Sample(sampler0, star).rgb * starlight;
        // As large as it looks, a quarter of a degree from the middle to the edge.
        const float off = length(cross(way, light));
        if (dot(way, light) > 0.f && sunDisc > 0.f)
        {
            color += 60.f * (1.f - smoothstep(0.97f * sunRadius, 1.06f * sunRadius, off)) * float3(1.f, 0.95f, 0.88f);
            // Only to be seen when the Moon is in front.
            color += 0.5f * exp(-(off / sunRadius - 1.f) * 2.2f) * float3(0.9f, 0.95f, 1.f);
        }
    }

    float3 left;
    const float3 air = AirLight(from, way, distance, light, left);
    return color * left + air;
}
