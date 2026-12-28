// Shared by everything that is drawn by hand: drawing.hlsli over the whole picture, drawing_echo.hlsli and
// drawing_words.hlsli on top of it.
#include "noise.hlsli"

static const int REAL = 0, COMIC = 1, SKETCH = 2;   // DrawingStyle

cbuffer cbDrawing : register(b0)
{
    float3 cameraPosition; float cameraStyle;
    float3 cameraRight;    float doorCount;
    float3 cameraUp;       float time;
    float3 cameraForward;  float padding;
    float2 halfView;       float2 size;         // tangent of half the view, sideways and up; pixels
    float3 feet;           float rush;          // of the person who moves; how many speed lines
    float3 going;          float padding2;      // which way, of length 1
};

struct Door
{
    float4 middle;   // of the opening; w: half its width
    float4 across;   // along its width; w: half its height
    float4 styles;   // before and beyond it
};

Texture2D pictureTexture   : register(t0);
Texture2D baseColorTexture : register(t1);
Texture2D normalTexture    : register(t2);
Texture2D worldPosTexture  : register(t3);
StructuredBuffer<Door> doors : register(t4);   // the nearest first

static const float3 INK = float3(0.045f, 0.015f, 0.10f);

struct Seen
{
    float3 at;       // in the world, very far where there is nothing
    float3 normal;   // 0 where there is nothing
    float3 way;      // from the camera
    float  distance;
    int3   pixel;
    float3 color;    // its own, without light
};

Seen Look(float2 where)
{
    Seen seen;
    seen.pixel = int3(clamp(where, float2(0.f, 0.f), size - 1.f), 0);
    const float2 side = ((seen.pixel.xy + 0.5f) / size * 2.f - 1.f) * float2(1.f, -1.f) * halfView;
    seen.way = normalize(cameraForward + side.x * cameraRight + side.y * cameraUp);
    const float4 at = worldPosTexture.Load(seen.pixel);
    const bool   something = at.w > 0.5f;
    seen.at = something ? at.xyz : cameraPosition + 1000.f * seen.way;
    seen.normal = something ? normalize(normalTexture.Load(seen.pixel).xyz * 2.f - 1.f) : float3(0.f, 0.f, 0.f);
    seen.distance = length(seen.at - cameraPosition);
    seen.color = something ? pow(saturate(baseColorTexture.Load(seen.pixel).rgb), 1.f / 2.2f) : float3(0.f, 0.f, 0.f);
    return seen;
}

// Where a place in the world is in the picture. Nothing is compared with this depth, it only cuts off what is
// behind the camera.
float4 OnScreen(float3 at)
{
    const float3 to = at - cameraPosition;
    const float  ahead = dot(to, cameraForward);
    return float4(dot(to, cameraRight) / halfView.x, dot(to, cameraUp) / halfView.y, ahead - 0.1f, ahead);
}

bool IsEmpty(Seen seen) { return dot(seen.normal, seen.normal) < 0.5f; }

// The same as StyleDoors::After.
int StyleAt(float3 at)
{
    int style = (int)cameraStyle;
    const float3 way = at - cameraPosition;
    [loop] for (int i = 0; i < (int)doorCount; ++i)
    {
        const Door   door = doors[i];
        const float3 ahead = float3(-door.across.z, 0.f, door.across.x);
        const float  from = dot(cameraPosition - door.middle.xyz, ahead), to = dot(at - door.middle.xyz, ahead);
        if ((from < 0.f) == (to < 0.f))
            continue;
        const float3 through = cameraPosition + way * (from / (from - to)) - door.middle.xyz;
        if (abs(dot(through, door.across.xyz)) >= door.middle.w || abs(through.y) >= door.across.w)
            continue;
        const int there = (int)(to >= 0.f ? door.styles.y : door.styles.x), here = (int)(to >= 0.f ? door.styles.x : door.styles.y);
        style = there != style ? there : here;
    }
    return style;
}

// Whether this belongs to the person: what is added to the picture for them stays behind them.
bool IsPerson(Seen seen)
{
    const float3 from = seen.at - feet;
    return !IsEmpty(seen) && dot(from.xz, from.xz) < 1.1f && from.y > 0.03f && from.y < 2.3f;
}

float Bright(float3 color) { return dot(color, float3(0.299f, 0.587f, 0.114f)); }
float3 Vivid(float3 color, float by) { return saturate(lerp(Bright(color).xxx, color, by)); }

// ---- Patterns -------------------------------------------------------------------------------------------

// Where on a pattern a pixel is. On flat ground and walls it stays where it is when the camera moves:
// twice the size at twice the distance, with a change that is spread out. On round things it is flat.
struct Pattern
{
    float2 near_, far_;       // cells are 1 wide
    float  softNear, softFar; // size of a pixel
    float  change;            // from the one to the other
};

Pattern PatternAt(Seen seen, float cell)
{
    Pattern pattern;
    const float3 facing = abs(seen.normal);
    if (IsEmpty(seen) || max(facing.x, max(facing.y, facing.z)) < 0.985f)
    {
        pattern.near_ = pattern.far_ = seen.pixel.xy / cell;
        pattern.softNear = pattern.softFar = 0.7f / cell;
        pattern.change = 0.f;
        return pattern;
    }
    const float2 place = facing.y > 0.9f ? seen.at.xz : facing.x > 0.9f ? seen.at.zy : seen.at.xy;
    const float  pixel = 2.f * halfView.y / size.y * seen.distance;   // m
    const float  slant = max(abs(dot(seen.normal, seen.way)), 0.02f);
    const float  octave = log2(cell * pixel / sqrt(slant)), low = floor(octave), width = exp2(low);
    pattern.near_ = place / width;
    pattern.far_ = 0.5f * place / width;
    pattern.softNear = 0.7f * pixel / slant / width;
    pattern.softFar = 0.5f * pattern.softNear;
    pattern.change = smoothstep(0.35f, 0.65f, octave - low);
    return pattern;
}

float2 Turned(float2 at, float angle) { return float2(at.x * cos(angle) - at.y * sin(angle), at.x * sin(angle) + at.y * cos(angle)); }

// How much of a dot covers this place, when dots cover `part` of the paper.
float DotsAt(float2 at, float part, float soft)
{
    const float away = length(frac(Turned(at, 0.5f)) - 0.5f);
    const float radius = 0.7071f * sqrt(saturate(part));
    const float sharp = smoothstep(radius + soft, radius - soft, away) * step(0.004f, part);
    return lerp(sharp, part, smoothstep(0.35f, 0.8f, soft));   // too small to see: their average
}

float Dots(Pattern pattern, float part)
{
    return lerp(DotsAt(pattern.near_, part, pattern.softNear), DotsAt(pattern.far_, part, pattern.softFar), pattern.change);
}

// Strokes next to each other, each a little different, thin at the ends.
float StrokesAt(float2 at, float part, float soft, float angle, float lengthOf)
{
    float2 along = Turned(at, angle);
    along.y += 0.5f * (Noise(float2(along.x * 0.11f, along.y * 0.23f)) - 0.5f);
    const float row = floor(along.y), step_ = along.x / lengthOf + 7.3f * Hash(float2(row, 3.f));
    const float own = Hash(float2(row, floor(step_)));
    const float ends = saturate(4.f * (0.5f - abs(frac(step_) - 0.5f)) + 0.15f);
    const float wide = 0.5f * saturate(part * (0.65f + 0.7f * own)) * lerp(ends, 1.f, saturate(part * 1.4f - 0.6f));
    const float sharp = smoothstep(wide + soft, wide - soft, abs(frac(along.y) - 0.5f)) * step(0.01f, part);
    return lerp(sharp, part * 0.8f, smoothstep(0.35f, 0.8f, soft));
}

float Strokes(Pattern pattern, float part, float angle, float lengthOf)
{
    return lerp(StrokesAt(pattern.near_, part, pattern.softNear, angle, lengthOf),
                StrokesAt(pattern.far_, part, pattern.softFar, angle, lengthOf), pattern.change);
}

// How much light it gets.
float LightOn(Seen seen, float3 own) { return Bright(pictureTexture.Load(seen.pixel).rgb) / max(Bright(own), 0.12f); }
