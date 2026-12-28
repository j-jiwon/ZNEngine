// Sounds as words that pop up where they are made (DrawingMarks::Word): in English and in color where the world is
// a comic, in Korean and with a brush where it is a sketch. The letters are in Textures/sound_words.png, which
// holds how far each place is from their edge (Tools/make_sound_words.py).
#include "drawing_common.hlsli"

struct Word
{
    float4 place;   // xyz, height of a letter
    float4 look;    // sound, tilt, age and how long it lasts, s
};
StructuredBuffer<Word> words : register(t5);
Texture2D<float4> letters : register(t6);
SamplerState clamped : register(s2);

struct VS_OUT
{
    float4 pos   : SV_Position;
    float2 at    : TEXCOORD0;   // in letters, from the middle of the word
    float3 world : TEXCOORD1;
    nointerpolation float4 look : TEXCOORD2;
};

static const float  LETTER = 168.f;                            // pixels of the picture, as in make_sound_words.py
static const float2 PART = 0.5f * float2(512.f, 256.f) / LETTER;   // half of what one word has of it, in letters

VS_OUT VS_Main(uint id : SV_VertexID)
{
    static const float2 CORNERS[6] = { float2(-1, -1), float2(1, -1), float2(1, 1), float2(-1, -1), float2(1, 1), float2(-1, 1) };
    const Word  word = words[id / 6];
    const float shown = floor(word.look.z * 12.f) / 12.f;   // on twos, like everything here
    const float big = word.place.w * (shown < 0.05f ? 0.6f : shown < 0.13f ? 1.30f : 1.f);
    VS_OUT output;
    output.at = CORNERS[id % 6] * float2(2.45f, 1.55f);
    const float2 turned = Turned(output.at, word.look.y) * big;
    output.world = word.place.xyz + cameraRight * turned.x + cameraUp * turned.y;
    output.pos = OnScreen(output.world);
    output.look = float4(word.look.x, word.look.y, shown, word.look.w);
    return output;
}

// How far inside the letters, in pixels of the picture. Below 0 outside.
float Inside(float2 at, float sound, float row)
{
    if (abs(at.x) > PART.x * 0.995f || abs(at.y) > PART.y * 0.99f)
        return -28.f;
    const float2 uv = float2((sound + 0.5f + 0.5f * at.x / PART.x) / 4.f, (row + 0.5f - 0.5f * at.y / PART.y) / 2.f);
    return (letters.SampleLevel(clamped, uv, 0.f).r - 0.5f) * 56.f;
}

// A star around the middle: above 0 inside. `spikes` of them, each of its own length.
float Star(float2 p, float spikes, float inner, float outer, float seed)
{
    const float around = (atan2(p.y, p.x) / 6.2831853f + 0.5f) * spikes, spike = abs(frac(around) - 0.5f) * 2.f;
    const float own = Hash(float2(fmod(floor(around + 0.5f), spikes), seed));
    return inner + (outer - inner) * (0.45f + 0.55f * own) * spike * spike - length(p);
}

float Cloud(float2 p)
{
    return 0.84f + 0.13f * abs(sin(4.5f * atan2(p.y, p.x) + 0.6f)) - length(p);
}

float4 InColor(float2 at, float sound, float2 pixel)
{
    static const float3 BROWN = float3(0.13f, 0.05f, 0.03f), YELLOW = float3(1.f, 0.85f, 0.08f);
    float4 color = float4(0.f, 0.f, 0.f, 0.f);
    if (sound > 1.5f)
    {
        // Behind the loud ones: a yellow star, a red one, and a cloud whose outline is thick on one side.
        const float2 p = at / float2(1.72f, 0.98f);
        const float yellow = Star(p, 11.f, 0.80f, 1.42f, 3.f + sound), red = Star(Turned(p, 0.25f), 15.f, 0.80f, 1.16f, 8.f + sound);
        if (yellow > -0.035f)
            color = float4(yellow < 0.f ? BROWN : lerp(YELLOW, float3(1.f, 0.62f, 0.05f), DotsAt(at * 9.f, 0.30f, 0.1f)), 1.f);
        if (red > 0.f)
            color = float4(0.93f, 0.08f, 0.13f, 1.f);
        if (max(Cloud(p) + 0.03f, Cloud(p - float2(-0.035f, -0.055f)) + 0.03f) > 0.f)
            color = float4(BROWN, 1.f);
        if (Cloud(p) > 0.f)
            color = float4(1.f, 1.f, 0.98f, 1.f);
    }

    // Thick letters: their sides show below.
    const float face = Inside(at, sound, 0.f);
    float sides = face;
    [unroll] for (int i = 1; i <= 4; ++i)
        sides = max(sides, Inside(at + float2(-0.006f, 0.017f) * i, sound, 0.f));
    if (sides > -9.f)
        color = float4(BROWN, 1.f);
    if (sides > 0.f)
        color = float4(1.f, 0.74f, 0.02f, 1.f);
    if (face > 0.f)
    {
        // Like polished metal: lighter down to a horizon, then dark again. A thin bright line runs along the edge.
        const float high = at.y - 0.10f * at.x;
        const float3 above = lerp(float3(1.f, 0.72f, 0.10f), float3(1.f, 0.27f, 0.04f), smoothstep(-0.08f, 0.40f, high));
        color = float4(high > -0.10f ? above : lerp(float3(1.f, 0.42f, 0.05f), float3(1.f, 0.22f, 0.03f), smoothstep(-0.12f, -0.30f, high)), 1.f);
        if (face < 3.6f)
            color.rgb = float3(1.f, 0.95f, 0.30f);
    }
    return color;
}

float4 WithBrush(float2 at, float sound, float2 pixel, float scale)
{
    static const float3 BLACK = float3(0.045f, 0.045f, 0.055f), WHITE = float3(0.985f, 0.975f, 0.945f);
    float4 color = float4(0.f, 0.f, 0.f, 0.f);
    if (sound > 1.5f)
    {
        // Thin lines away from the loud ones.
        const float2 p = at / float2(1.75f, 1.05f);
        const float around = (atan2(p.y, p.x) / 6.2831853f + 0.5f) * 46.f, own = Hash(float2(floor(around), 5.f + sound)), far = length(p);
        const float from = 0.86f + 0.22f * own, to = 1.18f + 0.22f * Hash(float2(floor(around), 9.f));
        if (own > 0.30f && far > from && far < to && abs(frac(around) - 0.5f) < 0.20f * (1.f - (far - from) / (to - from)))
            color = float4(BLACK, 1.f);
    }
    const float brush = Inside(at / (sound > 2.5f ? 1.15f : 1.4f), sound, 1.f);   // one syllable can be larger than two
    if (brush > -8.f)
        color = float4(WHITE, 1.f);
    if (brush > 0.f)   // the paper shows through where there was little ink
        color = float4(Noise(pixel / scale * 0.9f) * smoothstep(9.f, 1.f, brush) > 0.80f ? WHITE : BLACK, 1.f);
    return color;
}

float4 PS_Main(VS_OUT input) : SV_Target
{
    const Seen  seen = Look(input.pos.xy);
    const float style = StyleAt(input.world), scale = size.y / 1080.f;
    // A little nearer than it is, or the ground cuts off the lower half.
    if (length(input.world - cameraPosition) - 0.35f > seen.distance || IsPerson(seen) || (style != COMIC && style != SKETCH))
        discard;
    const float left = saturate((input.look.w - input.look.z) / 0.25f);
    if (style == COMIC ? DotsAt(input.pos.xy / (8.f * scale), left * 1.6f, 0.06f) < 0.5f : Noise(input.pos.xy / (5.f * scale)) > left * 1.6f)
        discard;
    const float4 color = style == COMIC ? InColor(input.at, input.look.x, input.pos.xy) : WithBrush(input.at, input.look.x, input.pos.xy, scale);
    if (color.a < 0.5f)
        discard;
    return color;
}
