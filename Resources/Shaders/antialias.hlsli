// Smooths edges that look like stairs: finds pixels that differ from their neighbours, follows the edge
// both ways to its ends, and moves the pixel across it by as much as the true line would cover.
#include "fullscreen.hlsli"

Texture2D colorTexture : register(t0);
SamplerState clamped : register(s2);

float Brightness(float2 uv)
{
    return dot(colorTexture.SampleLevel(clamped, uv, 0).rgb, float3(0.299f, 0.587f, 0.114f));
}

float4 PS_Main(VS_OUT input) : SV_Target
{
    float2 size;
    colorTexture.GetDimensions(size.x, size.y);
    const float2 pixel = 1.f / size, uv = input.pos.xy * pixel;

    const float4 color = colorTexture.SampleLevel(clamped, uv, 0);
    const float m = dot(color.rgb, float3(0.299f, 0.587f, 0.114f));
    const float n = Brightness(uv + pixel * float2(0, -1)), s = Brightness(uv + pixel * float2(0, 1));
    const float w = Brightness(uv + pixel * float2(-1, 0)), e = Brightness(uv + pixel * float2(1, 0));
    const float high = max(m, max(max(n, s), max(w, e))), low = min(m, min(min(n, s), min(w, e)));
    if (high - low < max(0.03f, 0.10f * high))
        return color;

    const float nw = Brightness(uv - pixel), se = Brightness(uv + pixel);
    const float ne = Brightness(uv + pixel * float2(1, -1)), sw = Brightness(uv + pixel * float2(-1, 1));
    const float across = abs(nw + ne - 2.f * n) + 2.f * abs(w + e - 2.f * m) + abs(sw + se - 2.f * s);
    const float upright = abs(nw + sw - 2.f * w) + 2.f * abs(n + s - 2.f * m) + abs(ne + se - 2.f * e);
    const bool  level = upright >= across;   // the edge runs from left to right

    const float before = level ? n : w, after = level ? s : e;
    const bool  towardsBefore = abs(before - m) >= abs(after - m);
    const float2 over = (level ? float2(0, pixel.y) : float2(pixel.x, 0)) * (towardsBefore ? -1.f : 1.f);
    const float2 along = level ? float2(pixel.x, 0) : float2(0, pixel.y);
    const float middle = 0.5f * (m + (towardsBefore ? before : after));
    const float enough = 0.25f * max(abs(before - m), abs(after - m));

    const float2 start = uv + 0.5f * over;
    float2 away = 0.f, difference = 0.f;
    bool2  ended = false;
    [loop] for (int i = 0; i < 12 && !all(ended); ++i)
    {
        const float pace = i < 4 ? 1.f : i < 8 ? 2.f : 4.f;
        if (!ended.x)
        {
            away.x += pace;
            difference.x = Brightness(start - along * away.x) - middle;
            ended.x = abs(difference.x) >= enough;
        }
        if (!ended.y)
        {
            away.y += pace;
            difference.y = Brightness(start + along * away.y) - middle;
            ended.y = abs(difference.y) >= enough;
        }
    }
    const bool  nearFirst = away.x < away.y;
    const bool  crosses = ((nearFirst ? difference.x : difference.y) < 0.f) != (m - middle < 0.f);
    const float share = crosses ? 0.5f - min(away.x, away.y) / (away.x + away.y) : 0.f;

    // Single pixels that stick out are no edge to follow.
    const float around = (2.f * (n + s + w + e) + nw + ne + sw + se) / 12.f;
    const float alone = smoothstep(0.f, 1.f, saturate(abs(around - m) / (high - low)));
    return colorTexture.SampleLevel(clamped, uv + over * max(share, 0.6f * alone * alone), 0);
}
