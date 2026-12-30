// A small cloud or a small sun, its shade, a rainbow, and what came down from it on the ground (LittleWeather). Where the style is another one
// the cloud is not drawn here: drawing_cloud_solid.hlsli.
#include "fullscreen.hlsli"
#include "drawing_cloud_volume.hlsli"

struct Spot { float4 at; float4 look; };   // look: wet, white
StructuredBuffer<Spot> spots : register(t5);

float4 CloudAt(Seen seen, float2 pixel)
{
    if (cloudThere <= 0.01f || StyleOfCloud(seen.way) != REAL)   // else it is in the picture already
        return 0.f;
    return LookThrough(seen.way, seen.distance, seconds, 30.f, PixelNoise(pixel), false).color;
}

// How wet and how white it is.
float2 OnGround(float2 at)
{
    float2 most = 0.f;
    [loop] for (int i = 0; i < (int)spotCount; ++i)
    {
        const float away = length(at - spots[i].at.xz) / (1.15f * cloudSize);
        most = max(most, spots[i].look.xy * saturate(1.45f - away * away * 1.25f));
    }
    return most;
}

// The same with an edge at 0, in large soft bumps instead of grains.
float2 WithEdge(float2 at) { return OnGround(at) + 0.22f * (Noise(at * 7.f) - 0.5f) - float2(0.38f, 0.40f); }

// What is on the ground, by hand: flat with an outline.
float4 DrawnGround(Seen seen, float2 pixel, int style, float shade)
{
    const float scale = size.y / 1080.f, one = 2.f * halfView.y / size.y * seen.distance;
    const float2 here = WithEdge(seen.at.xz), aside = WithEdge(seen.at.xz + float2(0.01f, 0.f)) - here, ahead = WithEdge(seen.at.xz + float2(0.f, 0.01f)) - here;
    const float  wet = here.x, white = here.y;   // above 0 inside
    const float2 sharp = max(100.f * sqrt(aside * aside + ahead * ahead), 0.2f) * one / max(sqrt(-seen.way.y), 0.4f);   // how much they change from pixel to pixel
    const float wide = scale * lerp(2.6f, 1.f, saturate(seen.distance / 14.f));
    const float isWet = saturate(0.5f + wet / sharp.x), isWhite = saturate(0.5f + white / sharp.y);
    const float wetLine = saturate(wide + 0.5f - abs(wet) / sharp.x) * (1.f - isWhite), whiteLine = saturate(wide + 0.5f - abs(white) / sharp.y);
    if (style == COMIC)
    {
        const Pattern fine = PatternAt(seen, 8.f * scale);
        const float shine = step(0.60f, Noise(float2(seen.at.x * 1.6f, seen.at.z * 9.f))) * step(0.12f, wet);
        float4 color = float4(float3(0.10f, 0.04f, 0.42f), 0.75f * Dots(fine, 0.55f * shade));
        color = lerp(color, float4(lerp(float3(0.16f, 0.16f, 0.80f), float3(0.55f, 0.96f, 1.f), shine), 1.f), isWet);
        color = lerp(color, float4(lerp(float3(1.f, 1.f, 0.98f), float3(0.45f, 0.85f, 1.f), Dots(fine, 0.40f * smoothstep(0.45f, 0.f, white))), 1.f), isWhite);
        return lerp(color, float4(INK, 1.f), max(wetLine, whiteLine));
    }
    const float2 paper = pixel / scale;
    const float  grain = 0.6f * Noise(paper * 0.85f) + 0.4f * Noise(paper * 0.37f + 9.f);
    const float3 lead = float3(0.17f, 0.17f, 0.20f);
    const Pattern pattern = PatternAt(seen, 7.f * scale);
    float4 color = float4(lead, 0.55f * Strokes(pattern, 0.40f * shade, 0.80f, 11.f));
    color = lerp(color, float4(lead, (0.55f + 0.6f * grain) * 0.80f * Strokes(pattern, 0.62f, 0.f, 13.f)), isWet);
    color = lerp(color, float4(float3(0.985f, 0.975f, 0.945f), 1.f), isWhite);
    const float drawn = max(wetLine, whiteLine) * (0.35f + 0.65f * Noise(paper / 30.f)) * (0.7f + 0.45f * grain);
    return lerp(color, float4(lead, 1.f), saturate(drawn));
}

// Snow that stays on the head and the shoulders, where they are flat enough.
float4 OnBody(Seen seen, float2 pixel, int style)
{
    const float rough = Noise((seen.at.xz - below.xz) * 34.f) + 0.5f * Noise((seen.at.xz - below.xz) * 80.f + 7.f) - 0.75f;
    const float over = seen.normal.y + 0.16f * rough - lerp(1.05f, 0.50f, onBody), light = saturate(0.5f + 0.5f * dot(seen.normal, toSun));
    if (style == REAL)
        return float4(float3(0.95f, 0.965f, 1.f) * lerp(0.72f, 1.f, light), 0.96f * smoothstep(0.f, 0.10f, over));
    const float inside = smoothstep(0.02f, 0.05f, over), edge = inside * smoothstep(0.13f, 0.08f, over);
    if (style == COMIC)
        return float4(lerp(lerp(1.f, float3(0.45f, 0.85f, 1.f), DotsAt(pixel / (8.f * size.y / 1080.f), 0.9f * (1.f - light), 0.07f)), INK, edge), inside);
    return float4(lerp(float3(0.985f, 0.975f, 0.945f), float3(0.17f, 0.17f, 0.20f), 0.7f * edge), inside);
}

float4 Over(float4 front, float4 behind)
{
    const float all = front.a + behind.a * (1.f - front.a);
    return float4((front.rgb * front.a + behind.rgb * behind.a * (1.f - front.a)) / max(all, 1e-3f), all);
}

// The sun with its glow and the rainbow, as they are.
float4 SunAndRainbow(Seen seen)
{
    float4 color = 0.f;
    const float3 onRainbow = OnRainbow(seen.way);
    if (rainbow > 0.f && onRainbow.z < seen.distance && IsOnRainbow(onRainbow) && StyleAt(cameraPosition + seen.way * onRainbow.z) == REAL)
    {
        // Red outside. Fades at both edges and where it still grows.
        const float  t = onRainbow.y;
        const float3 light = saturate(float3(1.6f - abs(t - 0.98f) * 3.2f + 0.55f * smoothstep(0.22f, 0.f, t), 1.45f - abs(t - 0.55f) * 3.6f, 1.5f - abs(t - 0.20f) * 3.6f));
        color = float4(light, 0.62f * smoothstep(0.f, 0.22f, t) * smoothstep(1.f, 0.78f, t) * smoothstep(0.f, 0.12f, rainbow - onRainbow.x) * smoothstep(0.f, 0.10f, onRainbow.x));
    }
    if (sun <= 0.01f || StyleOfCloud(seen.way) != REAL)
        return color;
    const float3 to = cloud - cameraPosition;
    const float  middle = dot(to, seen.way), round_ = SunSize(), beside = sqrt(max(dot(to, to) - middle * middle, 0.f)) / round_;
    if (middle < 0.f || middle > seen.distance + round_)
        return color;
    const float  pixel = 2.f * halfView.y / size.y * middle / round_, up = sqrt(saturate(1.f - beside * beside));
    const float3 on = seen.way * middle - to - seen.way * round_ * up;
    const float  boils = Noise3(on / round_ * 5.f + float3(0.f, 0.35f * seconds, 0.f)) + 0.5f * Noise3(on / round_ * 11.f - float3(0.5f * seconds, 0.f, 0.f)) - 0.75f;
    const float3 ball = lerp(float3(1.f, 0.55f, 0.12f), float3(1.f, 0.95f, 0.70f), saturate(0.15f + 0.95f * up + 0.35f * boils));
    const float  there = saturate((1.f - beside) / pixel + 0.5f);
    const float  glow = sun * (0.60f * exp(-max(beside - 1.f, 0.f) * 2.6f) + 0.16f * exp(-max(beside - 1.f, 0.f) * 0.75f));
    const float4 front = float4(lerp(float3(1.f, 0.84f, 0.50f), ball, there), max(there, glow));
    return Over(front, color);
}

// Wet or white ground, and the shade of the cloud.
float4 Below(Seen seen, float2 pixel_)
{
    if (IsEmpty(seen) || length(seen.at.xz - cloud.xz) > 14.f)
        return 0.f;
    const int style = StyleAt(seen.at);
    if (onBody > 0.f && IsPerson(seen) && seen.at.y > below.y + 1.15f && seen.at.y < below.y + 1.95f)
        return OnBody(seen, pixel_, style);
    const float dark = cloudThere * smoothstep(1.35f, 0.5f, length(seen.at.xz - cloud.xz) / cloudSize) * step(seen.at.y, cloud.y - 0.2f);
    float4 color = 0.f;
    if (seen.normal.y > 0.9f && seen.at.y < below.y + 0.4f)
    {
        [branch] if (style != REAL)
            return DrawnGround(seen, pixel_, style, dark);
        const float2 most = OnGround(seen.at.xz);
        const float pixel = 2.f * halfView.y / size.y * seen.distance;
        const float rough = Fbm(seen.at.xz * 9.f, pixel * 9.f) + 0.4f * Fbm(seen.at.xz * 60.f, pixel * 60.f);
        const float isWet = smoothstep(0.30f, 0.62f, most.x + 0.35f * rough), isWhite = smoothstep(0.36f, 0.60f, most.y + 0.55f * rough);
        // Water shows the bright sky when seen from the side.
        const float slant = pow(1.f - saturate(-seen.way.y), 5.f);
        color = float4(lerp(float3(0.10f, 0.11f, 0.13f), float3(0.72f, 0.75f, 0.80f), 0.55f * slant), 0.50f * isWet);
        const float3 snowColor = float3(0.93f, 0.95f, 0.99f) - 0.10f * saturate(-rough * 2.f);
        color = float4(lerp(color.rgb, snowColor, isWhite), lerp(color.a, 0.95f, isWhite));
    }
    // Less light below it.
    const float shade = style == REAL ? 0.20f * dark : 0.f;
    const float all = color.a + shade * (1.f - color.a);
    return float4(color.rgb * color.a / max(all, 1e-3f), all);
}

float4 PS_Main(VS_OUT input) : SV_Target
{
    const Seen   seen = Look(input.pos.xy);
    const float4 color = Over(CloudAt(seen, input.pos.xy), Over(SunAndRainbow(seen), Below(seen, input.pos.xy)));
    if (color.a < 0.004f)
        discard;
    return color;
}
