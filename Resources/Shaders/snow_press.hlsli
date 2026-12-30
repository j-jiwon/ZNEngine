// Footprints: how far the snow is pressed down, in metres. New snow fills them and evens them out, shoes press
// deeper and push up a little around them (below 0).
#include "fullscreen.hlsli"
#include "snow_map.hlsli"

struct Shoe
{
    float2 place, ahead;   // the middle of the sole, where the toes point
    float  left;           // 1 or -1
    float  depth;          // m
    float2 unused;
};
SNOW_MAP
    float stays;           // of what was there
    float evens;
    int   shoes;
    int   unused;
    Shoe  shoe[8];
};
Texture2D pressedTexture : register(t0);

float Ellipse(float2 at, float2 radius)   // about how far outside
{
    return (length(at / radius) - 1.f) * min(radius.x, radius.y);
}

float Join(float a, float b, float soft)
{
    const float h = saturate(0.5f + 0.5f * (b - a) / soft);
    return lerp(b, a, h) - soft * h * (1.f - h);
}

float4 PS_Main(VS_OUT input) : SV_Target
{
    const int2 texel = int2(input.pos.xy), last = kPressedSize - 1;
    float pressed = pressedTexture.Load(int3(texel, 0)).r;
    [branch] if (stays < 1.f)
    {
        const float around = 0.25f * (pressedTexture.Load(int3(min(texel + int2(1, 0), last), 0)).r + pressedTexture.Load(int3(max(texel - int2(1, 0), 0), 0)).r
                                    + pressedTexture.Load(int3(min(texel + int2(0, 1), last), 0)).r + pressedTexture.Load(int3(max(texel - int2(0, 1), 0), 0)).r);
        pressed = stays * lerp(pressed, around, evens);
    }

    const float2 place = mapLow.xz + float2(input.pos.x, kPressedSize - input.pos.y) / kPressedSize * mapSize.xz;
    [loop] for (int i = 0; i < shoes; ++i)
    {
        const float2 off = place - shoe[i].place;
        [branch] if (dot(off, off) < 0.09f)
        {
            // Along the shoe, and across it towards the outer side of the foot.
            const float  along = dot(off, shoe[i].ahead);
            const float2 at = float2(dot(off, float2(-shoe[i].ahead.y, shoe[i].ahead.x)) * shoe[i].left, along);
            const float ball = Ellipse(at - float2(0.f, 0.062f), float2(0.052f, 0.092f));
            const float heel = Ellipse(at - float2(0.004f, -0.102f), float2(0.038f, 0.048f));
            const float waist = Ellipse(at - float2(0.008f, -0.03f), float2(0.030f, 0.075f));
            const float outside = Join(Join(ball, waist, 0.02f), heel, 0.02f);

            const float tread = 0.0045f * smoothstep(0.2f, 0.7f, cos(along * 285.f)) * smoothstep(-0.004f, -0.012f, outside);
            const float sole = (shoe[i].depth - min(tread, 0.3f * shoe[i].depth)) * smoothstep(0.008f, -0.006f, outside);
            const float rim = -0.14f * shoe[i].depth * exp(-pow((outside - 0.014f) / 0.013f, 2.f));
            if (outside < 0.008f)
                pressed = max(pressed, sole);
            else if (pressed <= 0.f)
                pressed = min(pressed, rim);
        }
    }
    return pressed;
}
