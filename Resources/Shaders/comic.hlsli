// Draws the finished picture like a printed comic wherever it is seen through a style door: black lines,
// few flat tones with dots in between, and colors that do not quite fit on top of each other.
#include "fullscreen.hlsli"
#include "noise.hlsli"

cbuffer cbComic : register(b0)
{
    float3 cameraPosition; float cameraDrawn;   // 1: the camera itself is on the drawn side
    float3 cameraRight;    float doorCount;
    float3 cameraUp;       float time;
    float3 cameraForward;  float padding;
    float2 halfView;       float2 size;         // tangent of half the view, sideways and up; pixels
};

struct Door
{
    float4 middle;   // of the opening; w: half its width
    float4 across;   // along its width; w: half its height
};

Texture2D pictureTexture   : register(t0);
Texture2D baseColorTexture : register(t1);
Texture2D normalTexture    : register(t2);
Texture2D worldPosTexture  : register(t3);
StructuredBuffer<Door> doors : register(t4);

struct Seen
{
    float3 at;       // in the world, very far where there is nothing
    float3 normal;   // 0 where there is nothing
    float3 way;      // from the camera
    float  distance;
    int3   pixel;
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
    return seen;
}

// Every door on the way from the camera changes sides once more.
bool IsDrawn(float3 at)
{
    bool drawn = cameraDrawn > 0.5f;
    const float3 way = at - cameraPosition;
    [loop] for (int i = 0; i < (int)doorCount; ++i)
    {
        const Door   door = doors[i];
        const float3 out_ = float3(-door.across.z, 0.f, door.across.x);
        const float  from = dot(cameraPosition - door.middle.xyz, out_), to = dot(at - door.middle.xyz, out_);
        if ((from < 0.f) == (to < 0.f))
            continue;
        const float3 through = cameraPosition + way * (from / (from - to)) - door.middle.xyz;
        if (abs(dot(through, door.across.xyz)) < door.middle.w && abs(through.y) < door.across.w)
            drawn = !drawn;
    }
    return drawn;
}

// How much of a dot covers this place, when dots cover `part` of the paper.
float Dots(float2 at, float part, float soft)
{
    const float2 turned = float2(at.x * 0.8776f - at.y * 0.4794f, at.x * 0.4794f + at.y * 0.8776f);
    const float  away = length(frac(turned) - 0.5f);
    const float  radius = 0.7071f * sqrt(saturate(part));
    const float  sharp = smoothstep(radius + soft, radius - soft, away) * step(0.004f, part);
    return lerp(sharp, part, smoothstep(0.35f, 0.8f, soft));   // too small to see: their average
}

float3 Saturate(float3 color, float by)
{
    return max(lerp(dot(color, float3(0.3f, 0.59f, 0.11f)), color, by), 0.f);
}

float Bright(float3 color) { return dot(color, float3(0.299f, 0.587f, 0.114f)); }

float3 Paint(Seen seen)
{
    const float scale = size.y / 1080.f;
    const float cell = 7.f * scale;   // pixels
    if (dot(seen.normal, seen.normal) < 0.5f)
    {
        const float up = saturate(seen.way.y * 1.6f + 0.02f);
        return lerp(float3(1.00f, 0.93f, 0.74f), float3(0.35f, 0.76f, 0.93f), Dots(seen.pixel.xy / (1.6f * cell), up, 0.09f));
    }

    // The color as such, and how much light it gets.
    const float3 own = pow(saturate(baseColorTexture.Load(seen.pixel).rgb), 1.f / 2.2f);
    const float  light = Bright(pictureTexture.Load(seen.pixel).rgb) / max(Bright(own), 0.12f);
    const float  high = max(own.r, max(own.g, own.b)), gray = 1.f - saturate(2.5f * (high - min(own.r, min(own.g, own.b))) / max(high, 0.05f));

    const float3 vivid = saturate(Saturate(own, 1.55f) * 1.12f);
    const float3 bright = lerp(vivid, float3(1.02f, 0.95f, 0.80f) * min(1.f, 0.25f + own.g), gray);
    const float3 middle = lerp(vivid * float3(0.80f, 0.62f, 0.80f), float3(0.36f, 0.66f, 0.88f) * (0.35f + 0.65f * own.g), gray);
    const float3 dark = lerp(vivid * 0.32f, float3(0.f, 0.f, 0.f), 0.2f) + float3(0.10f, 0.03f, 0.24f);

    // On flat ground and walls the dots stay where they are when the camera moves. Twice the size at twice
    // the distance, with a change that is spread out.
    const float3 facing = abs(seen.normal);
    float shade = 0.f, core = 0.f;
    const float lessLight = smoothstep(0.90f, 0.62f, light), noLight = smoothstep(0.58f, 0.34f, light);
    if (max(facing.x, max(facing.y, facing.z)) > 0.985f)
    {
        const float2 place = facing.y > 0.9f ? seen.at.xz : facing.x > 0.9f ? seen.at.zy : seen.at.xy;
        const float  pixel = 2.f * halfView.y / size.y * seen.distance;   // m
        const float  slant = max(abs(dot(seen.normal, seen.way)), 0.02f);
        const float  octave = log2(cell * pixel / sqrt(slant)), low = floor(octave);
        const float  change = smoothstep(0.35f, 0.65f, octave - low);
        const float  a = exp2(low), b = 2.f * a;
        shade = lerp(Dots(place / a, lessLight, 0.7f * pixel / slant / a), Dots(place / b, lessLight, 0.7f * pixel / slant / b), change);
        core  = lerp(Dots(place / a + 0.5f, noLight, 0.7f * pixel / slant / a), Dots(place / b + 0.5f, noLight, 0.7f * pixel / slant / b), change);
    }
    else
    {
        shade = Dots(seen.pixel.xy / cell, lessLight, 0.10f);
        core = Dots(seen.pixel.xy / cell + 0.5f, noLight, 0.10f);
    }
    return lerp(lerp(bright, middle, shade), dark, core);
}

// Black where one thing ends in front of another, or turns sharply.
float Line(Seen seen, float2 where)
{
    const float reach = 1.6f * size.y / 1080.f * lerp(1.25f, 0.6f, saturate(seen.distance / 30.f));
    float line_ = 0.f;
    [unroll] for (int i = 0; i < 8; ++i)
    {
        const float angle = i * 0.7853982f;
        const Seen  other = Look(where + reach * float2(cos(angle), sin(angle)));
        const bool  empty = dot(seen.normal, seen.normal) < 0.5f, otherEmpty = dot(other.normal, other.normal) < 0.5f;
        float differs = empty != otherEmpty ? 1.f : 0.f;
        if (!empty && !otherEmpty)
        {
            // Out of the plane of this place, seen from the nearer of the two.
            const float3 to = other.at - seen.at;
            const float  off = min(abs(dot(to, seen.normal)), abs(dot(to, other.normal)));
            differs = max(smoothstep(0.012f, 0.03f, off / min(seen.distance, other.distance)),
                          smoothstep(0.25f, 0.5f, 1.f - dot(seen.normal, other.normal)));
        }
        line_ += differs;
    }
    return saturate(line_ * 0.42f);
}

float4 PS_Main(VS_OUT input) : SV_Target
{
    const float3 picture = pictureTexture.Load(int3(input.pos.xy, 0)).rgb;
    const Seen   seen = Look(input.pos.xy);
    if (!IsDrawn(seen.at))
        return float4(picture, 1.f);

    // The red and the blue plate slipped a little, more so far away.
    const float slip = size.y / 1080.f * lerp(1.2f, 3.6f, saturate((seen.distance - 5.f) / 25.f));
    const Seen  redSeen = Look(input.pos.xy + float2(-slip, 0.f)), blueSeen = Look(input.pos.xy + float2(slip, 0.4f * slip));
    float3 color = Paint(seen);
    if (IsDrawn(redSeen.at))
        color.r = Paint(redSeen).r;
    if (IsDrawn(blueSeen.at))
        color.b = Paint(blueSeen).b;

    // Lines by hand are never quite straight, and drawn anew several times a second.
    const float2 uneven = input.pos.xy / (46.f * size.y / 1080.f) + 13.7f * floor(time * 6.f);
    const float2 where = input.pos.xy + 1.3f * size.y / 1080.f * (float2(Noise(uneven), Noise(uneven + 31.4f)) - 0.5f) * 2.f;
    color = lerp(color, float3(0.055f, 0.03f, 0.09f), Line(Look(where), where));

    color *= 1.f - 0.05f * Noise(input.pos.xy * 0.7f);   // paper
    return float4(color, 1.f);
}
