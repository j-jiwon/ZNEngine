// Draws the finished picture by hand, in the style of the last door between the camera and each pixel.
//   comic:  few loud colors that have little to do with the real ones, ink lines of changing width, dots
//           and strokes for the shade, neon edges, and plates that slipped when it was printed
//   sketch: pencil on paper
#include "fullscreen.hlsli"
#include "noise.hlsli"

static const int REAL = 0, COMIC = 1, SKETCH = 2;   // DrawingStyle

cbuffer cbDrawing : register(b0)
{
    float3 cameraPosition; float cameraStyle;
    float3 cameraRight;    float doorCount;
    float3 cameraUp;       float time;
    float3 cameraForward;  float padding;
    float2 halfView;       float2 size;         // tangent of half the view, sideways and up; pixels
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

// ---- Lines ---------------------------------------------------------------------------------------------

// 1 where one thing ends in front of another, turns sharply or gets another color, within `reach` pixels.
float Edge(float2 where, float reach)
{
    const Seen seen = Look(where);
    float found = 0.f;
    [unroll] for (int i = 0; i < 8; ++i)
    {
        const float angle = i * 0.7853982f;
        const Seen  other = Look(where + reach * float2(cos(angle), sin(angle)));
        float differs = IsEmpty(seen) != IsEmpty(other) ? 1.f : 0.f;
        if (!IsEmpty(seen) && !IsEmpty(other))
        {
            // Out of the plane of this place, seen from the nearer of the two.
            const float3 to = other.at - seen.at;
            const float  off = min(abs(dot(to, seen.normal)), abs(dot(to, other.normal)));
            differs = max(smoothstep(0.012f, 0.03f, off / min(seen.distance, other.distance)),
                          smoothstep(0.25f, 0.5f, 1.f - dot(seen.normal, other.normal)));
            differs = max(differs, smoothstep(0.30f, 0.45f, length(seen.color - other.color)));
        }
        found += differs;
    }
    return saturate(found * 0.42f);
}

// Lines by hand are never quite straight, and drawn anew several times a second.
float2 Shaken(float2 pixel, float by, float wide, float again, float seed)
{
    const float2 at = pixel / wide + 13.7f * floor(time * again) + seed;
    return pixel + by * (float2(Noise(at), Noise(at + 31.4f)) - 0.5f) * 2.f;
}

// ---- Comic ---------------------------------------------------------------------------------------------

float3 ComicSky(Seen seen, float scale)
{
    const float  up = saturate(seen.way.y * 1.9f);
    const float2 paper = seen.pixel.xy / scale;
    const float3 yellow = float3(1.00f, 0.86f, 0.10f), pink = float3(1.00f, 0.13f, 0.47f), violet = float3(0.27f, 0.06f, 0.62f);

    // Bands that run into each other in dots.
    float3 color = lerp(yellow, pink, DotsAt(paper / 13.f, smoothstep(0.02f, 0.26f, up), 0.06f));
    color = lerp(color, violet, DotsAt(paper / 17.f + 0.5f, smoothstep(0.30f, 0.85f, up), 0.05f));

    // Slanted streaks of light, like a poster.
    const float2 around = float2(atan2(seen.way.x, seen.way.z), seen.way.y);
    const float  lane = around.x * 5.f + around.y * 6.f, which = Hash(float2(floor(lane), 5.f));
    const float  streak = step(0.62f, which) * step(abs(frac(lane) - 0.5f), 0.08f + 0.35f * Hash(float2(floor(lane), 9.f)));
    return lerp(color, float3(0.05f, 0.90f, 0.98f), streak * DotsAt(paper / 9.f, 0.75f * smoothstep(0.08f, 0.5f, up), 0.08f));
}

float3 PaintComic(Seen seen)
{
    const float scale = size.y / 1080.f;
    if (IsEmpty(seen))
        return ComicSky(seen, scale);

    const Pattern fine = PatternAt(seen, 8.f * scale);
    const float3 own = seen.color;
    const float  light = LightOn(seen, own);
    const float  high = max(own.r, max(own.g, own.b)), low = min(own.r, min(own.g, own.b));
    const float  gray = 1.f - smoothstep(0.12f, 0.35f, (high - low) / max(high, 0.05f));

    // What has a color gets louder. What has none gets one: ground from violet at the feet to pink far
    // away, light things white with blue shade, dark things a deep blue.
    const float3 loud = saturate(Vivid(own, 2.1f) * 1.25f + float3(0.05f, 0.f, 0.03f));
    float3 lit = loud, half_ = saturate(loud * float3(0.86f, 0.30f, 0.62f) + float3(0.10f, 0.f, 0.22f));
    if (gray > 0.5f)
    {
        const bool ground = seen.normal.y > 0.9f && seen.at.y < 0.05f;
        if (ground)
        {
            const float away = DotsAt(seen.pixel.xy / (13.f * scale), smoothstep(5.f, 34.f, seen.distance), 0.06f);   // on the paper: flat dots far away run into streaks
            lit = lerp(float3(0.16f, 0.42f, 0.98f), float3(1.00f, 0.22f, 0.52f), away);
            lit = lerp(lit, float3(0.10f, 0.88f, 0.95f), Dots(fine, 0.42f * smoothstep(9.f, 1.5f, seen.distance)));
            half_ = float3(0.32f, 0.08f, 0.62f);
        }
        else
        {
            lit = lerp(float3(0.13f, 0.12f, 0.48f), float3(1.f, 0.97f, 0.90f), smoothstep(0.25f, 0.55f, high));
            half_ = lerp(float3(0.10f, 0.05f, 0.32f), float3(0.20f, 0.72f, 0.98f), smoothstep(0.25f, 0.55f, high));
        }
    }

    const float shade = smoothstep(0.95f, 0.62f, light), dark = smoothstep(0.66f, 0.36f, light);
    float3 color = lerp(lit, half_, Dots(fine, shade));
    color = lerp(color, INK, Strokes(fine, 0.72f * dark, 0.85f, 14.f));

    // Neon from behind on round things: pink from the left, blue from the right. And one hard highlight.
    const float3 facing = abs(seen.normal);
    if (max(facing.x, max(facing.y, facing.z)) < 0.9995f)
    {
        const float rim = 1.f - abs(dot(seen.normal, seen.way)), side = dot(seen.normal, cameraRight);
        const float strong = smoothstep(0.52f, 0.56f, rim * smoothstep(0.1f, 0.6f, abs(side)) + 0.10f * (Noise(seen.pixel.xy / (9.f * scale)) - 0.5f));
        color = lerp(color, side > 0.f ? float3(0.05f, 0.95f, 1.00f) : float3(1.00f, 0.10f, 0.62f), strong);
        color = lerp(color, float3(1.f, 0.97f, 0.80f), smoothstep(1.13f, 1.17f, light) * (1.f - strong) * 0.85f);
    }
    return color;
}

float3 Comic(Seen seen, float2 pixel)
{
    const float scale = size.y / 1080.f;

    // The red and the blue plate slipped, more so far away.
    const float slip = scale * lerp(2.2f, 6.f, saturate((seen.distance - 5.f) / 25.f));
    const Seen  redSeen = Look(pixel + float2(-slip, 0.3f * slip)), blueSeen = Look(pixel + float2(slip, -0.5f * slip));
    float3 color = PaintComic(seen);
    if (StyleAt(redSeen.at) == COMIC)
        color.r = PaintComic(redSeen).r;
    if (StyleAt(blueSeen.at) == COMIC)
        color.b = PaintComic(blueSeen).b;

    // An outline that was printed beside the thing, in one bright color.
    const float near_ = saturate(1.4f - seen.distance / 14.f);
    if (near_ > 0.f)
    {
        const float2 beside = Shaken(pixel, 2.f * scale, 60.f * scale, 8.f, 5.f) + scale * float2(9.f, -5.f);
        color = lerp(color, float3(0.10f, 1.00f, 0.92f), 0.85f * step(0.5f, Edge(beside, 1.3f * scale)) * near_);
    }

    // Ink: swells and thins along the line, heavier close by and on the side away from the light.
    const float2 where = Shaken(pixel, 2.2f * scale, 55.f * scale, 8.f, 0.f);
    const float  swell = Noise(pixel / (38.f * scale) + 4.1f * floor(time * 8.f));
    const float  below = saturate(0.5f + 0.5f * dot(seen.normal, normalize(cameraRight - cameraUp)));
    const float  wide = scale * lerp(1.4f, 4.6f, saturate(0.65f * swell + 0.5f * below)) * lerp(1.15f, 0.28f, saturate((seen.distance - 3.f) / 22.f));
    color = lerp(color, INK, smoothstep(0.35f, 0.6f, Edge(where, max(wide, 0.8f))));
    return color * (1.f - 0.05f * Noise(pixel * 0.7f));   // paper
}

// ---- Sketch --------------------------------------------------------------------------------------------

float3 Sketch(Seen seen, float2 pixel)
{
    const float  scale = size.y / 1080.f;
    const float2 paperAt = pixel / scale;
    const float  grain = 0.6f * Noise(paperAt * 0.85f) + 0.4f * Noise(paperAt * 0.37f + 9.f);   // pencil only reaches the high spots
    const float3 paper = float3(0.965f, 0.945f, 0.895f) * (0.965f + 0.05f * grain);
    const float3 lead = float3(0.17f, 0.17f, 0.20f);

    float  tone = 0.f;
    float3 tint = lead;
    if (IsEmpty(seen))
        tone = 0.35f * StrokesAt(paperAt / 15.f, 0.30f * smoothstep(0.12f, 0.6f, seen.way.y), 0.05f, -0.42f, 30.f);
    else
    {
        // Darker things get more strokes, and so does shade: one way first, then across.
        const float3 own = seen.color;
        const float  darkness = saturate(1.12f - LightOn(seen, own) * lerp(0.28f, 1.15f, Bright(own)) - (seen.normal.y > 0.9f && seen.at.y < 0.05f ? 0.14f : 0.f));
        const Pattern pattern = PatternAt(seen, 7.f * scale);
        tone = 0.62f * Strokes(pattern, 0.62f * smoothstep(0.12f, 0.55f, darkness), 0.80f, 11.f);
        tone = max(tone, 0.72f * Strokes(pattern, 0.60f * smoothstep(0.42f, 0.80f, darkness), -0.62f, 10.f));
        tone = max(tone, 0.85f * Strokes(pattern, 0.62f * smoothstep(0.66f, 0.95f, darkness), 1.52f, 9.f));
        tone = max(tone, 0.16f * smoothstep(0.35f, 0.9f, darkness));   // smudged with a finger
        tint = lerp(lead, Vivid(own, 1.6f) * 0.75f, 0.45f);
    }

    // The outline is searched for: two or three light lines that do not quite meet.
    const float thin = scale * lerp(1.15f, 0.55f, saturate(seen.distance / 25.f));
    const float loose = scale * lerp(3.4f, 0.8f, saturate(seen.distance / 18.f));
    float line_ = 0.f;
    [unroll] for (int i = 0; i < 3; ++i)
    {
        const float  press = 0.45f + 0.75f * Noise(paperAt / 70.f + 23.f * i);
        const float2 where = Shaken(pixel, loose * (0.5f + 0.5f * i), 90.f * scale, 5.f, 17.f * i);
        line_ = max(line_, press * (1.f - 0.22f * i) * Edge(where, thin));
    }
    tone *= 0.55f + 0.75f * grain;
    line_ *= 0.70f + 0.45f * grain;
    return lerp(lerp(paper, tint, saturate(tone)), lead * 0.75f, saturate(line_));
}

float4 PS_Main(VS_OUT input) : SV_Target
{
    const float2 pixel = input.pos.xy;
    const Seen   seen = Look(pixel);
    const int    style = StyleAt(seen.at);
    float3 color = pictureTexture.Load(int3(pixel, 0)).rgb;
    [branch] if (style == COMIC)
        color = Comic(seen, pixel);
    else if (style == SKETCH)
        color = Sketch(seen, pixel);
    return float4(color, 1.f);
}
