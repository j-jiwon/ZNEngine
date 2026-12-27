// Three glowing balls jumping on a floor: something bright to try the effects on (MacTest).
#include "fullscreen.hlsli"

cbuffer cbTestPicture : register(b0)
{
    float aspect;   // width / height
    float time;     // seconds
};

float3 BallPosition(int i)
{
    const float jump = abs(sin(time * (1.5f + 0.2f * i) + 1.3f * i));
    return float3(1.7f * (i - 1), 0.45f + 1.1f * jump, 0.5f * (i - 1));
}

float3 BallColor(int i)
{
    return i == 0 ? float3(6.f, 1.0f, 0.4f) : i == 1 ? float3(4.5f, 3.6f, 1.2f) : float3(0.5f, 1.6f, 6.f);
}

float4 PS_Main(VS_OUT input) : SV_Target
{
    const float3 eye = float3(0.f, 1.5f, -6.f);
    const float2 side = (input.uv * 2.f - 1.f) * float2(aspect, -1.f) * 0.45f;
    const float3 way = normalize(float3(side.x, side.y - 0.12f, 1.f));

    float3 color = lerp(float3(0.02f, 0.025f, 0.04f), float3(0.005f, 0.008f, 0.02f), saturate(way.y * 3.f));
    float  nearest = 1000.f;
    if (way.y < 0.f)
    {
        nearest = -eye.y / way.y;
        const float3 at = eye + way * nearest;
        const float2 tile = floor(at.xz);
        const float  shade = abs(fmod(tile.x + tile.y, 2.f)) < 0.5f ? 0.35f : 0.12f;
        float3 light = 0.03f;
        for (int i = 0; i < 3; ++i)
        {
            const float3 to = BallPosition(i) - at;
            const float  away = dot(to, to);
            light += BallColor(i) * 0.35f * to.y / (away * sqrt(away) + 0.05f);
        }
        color = lerp(color, shade * light, exp(-0.06f * nearest));
    }
    for (int j = 0; j < 3; ++j)
    {
        const float3 to = BallPosition(j) - eye;
        const float  along = dot(to, way);
        const float  inside = 0.45f * 0.45f - dot(to, to) + along * along;
        const float  hit = along - sqrt(max(inside, 0.f));
        if (inside > 0.f && hit < nearest)
        {
            nearest = hit;
            const float3 normal = (eye + way * hit - BallPosition(j)) / 0.45f;
            color = BallColor(j) * (0.25f + 0.75f * saturate(-dot(normal, way)));
        }
    }
    return float4(color, 1.f);
}
