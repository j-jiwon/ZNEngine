// What surfaces are made of: bricks, planks, tiles... computed from the place on the object, in metres,
// so no textures and no texture coordinates are needed. The numbers are SurfacePattern (ZNMaterialParams.h).
#include "noise.hlsli"

#define SURFACE_PLASTER  1
#define SURFACE_WOOD     2
#define SURFACE_PLANKS   3
#define SURFACE_TILES    4
#define SURFACE_BRICKS   5
#define SURFACE_CONCRETE 6
#define SURFACE_PAVING   7
#define SURFACE_FABRIC   8
#define SURFACE_BRUSHED  9
#define SURFACE_SHINGLES 10
#define SURFACE_CEILING_TILES 11
#define SURFACE_CARPET   12
#define SURFACE_LAMINATE 13
#define SURFACE_ASPHALT  14

struct Pattern
{
    float  height;      // metres
    float3 tint;        // times the color of the material
    float  roughness;   // added
    float3 joint;       // color between bricks or tiles...
    float  jointPart;   // ...and how much of it is here
};

// How much of a pixel a line of this half width covers, when its middle is `away` from the pixel.
float LinePart(float away, float width, float pixel)
{
    const float soft = max(pixel, 0.0008f);
    return smoothstep(width + soft, max(width - soft, 0.f), away) * saturate(2.f * width / soft);
}

Pattern Plain()
{
    Pattern p;
    p.height = 0.f; p.tint = 1.f; p.roughness = 0.f; p.joint = 0.f; p.jointPart = 0.f;
    return p;
}

// Grain along x.
Pattern Wood(float2 at, float pixel)
{
    Pattern p = Plain();
    const float bend  = Fbm(at * float2(0.9f, 2.5f), pixel * 2.5f);
    const float grain = Fbm(float2(at.x * 2.5f, at.y * 55.f + bend * 9.f), pixel * 55.f);
    const float rings = sin((at.y * 28.f + bend * 16.f)) * saturate(1.f - pixel * 14.f);
    p.tint = 1.f + 0.55f * grain + 0.10f * rings + 0.25f * bend;
    p.tint *= lerp(float3(1.04f, 1.f, 0.94f), float3(0.94f, 0.98f, 1.f), saturate(0.5f + rings * 0.5f));
    p.height = 0.0006f * grain;
    p.roughness = 0.12f * grain;
    return p;
}

// Rows of pieces next to each other, every second one moved by `shift` of a piece.
Pattern Pieces(float2 at, float2 size, float shift, float gap, float pixel, out float2 id, out float2 inside)
{
    Pattern p = Plain();
    const float row = floor(at.y / size.y);
    at.x += frac(row * shift) * size.x;
    id = float2(floor(at.x / size.x), row);
    inside = at - (id + 0.5f) * size;
    const float2 edge = 0.5f * size - abs(inside);
    p.jointPart = max(LinePart(edge.x, gap, pixel), LinePart(edge.y, gap, pixel));
    // Rounded towards the gap.
    const float2 slope = saturate(edge / (gap * 3.f));
    p.height = 0.7f * gap * min(slope.x, slope.y);
    return p;
}

Pattern PatternAt(int kind, float2 at, float pixel)
{
    Pattern p = Plain();
    float2 id, inside;

    if (kind == SURFACE_PLASTER)
    {
        p.tint = 1.f + 0.10f * Fbm(at * 1.3f, pixel * 1.3f);
        p.height = 0.0012f * Fbm(at * 45.f, pixel * 45.f);
    }
    else if (kind == SURFACE_WOOD)
        p = Wood(at, pixel);
    else if (kind == SURFACE_PLANKS)
    {
        p = Pieces(at, float2(1.7f, 0.14f), 0.37f, 0.0015f, pixel, id, inside);
        const float own = Hash(id);
        const Pattern wood = Wood(at + float2(own * 31.f, own * 17.f), pixel);
        p.height += wood.height;
        p.tint = wood.tint * lerp(0.74f, 1.16f, own);
        p.roughness = wood.roughness;
        p.joint = float3(0.03f, 0.02f, 0.015f);
    }
    else if (kind == SURFACE_TILES)
    {
        p = Pieces(at, float2(0.25f, 0.25f), 0.f, 0.004f, pixel, id, inside);
        p.tint = lerp(0.86f, 1.10f, Hash(id));
        p.joint = float3(0.42f, 0.47f, 0.48f);
        p.roughness = -0.28f + 0.75f * p.jointPart;
    }
    else if (kind == SURFACE_BRICKS)
    {
        p = Pieces(at, float2(0.225f, 0.075f), 0.5f, 0.005f, pixel, id, inside);
        const float grain = Fbm(at * 60.f, pixel * 60.f);
        const float own = Hash(id);
        p.tint = lerp(float3(0.62f, 0.60f, 0.62f), float3(1.22f, 1.12f, 1.02f), own) * (1.f + 0.45f * grain);
        p.height += 0.0022f * grain;
        p.joint = float3(0.46f, 0.43f, 0.39f) * (1.f + 0.4f * grain);
    }
    else if (kind == SURFACE_CONCRETE)
    {
        const float stains = Fbm(at * 1.1f, pixel * 1.1f), grain = Fbm(at * 70.f, pixel * 70.f);
        p.tint = 1.f + 0.38f * stains + 0.22f * grain;
        p.height = 0.0014f * grain;
        p.roughness = -0.15f * stains;
    }
    else if (kind == SURFACE_PAVING)
    {
        p = Pieces(at, float2(0.8f, 0.8f), 0.5f, 0.004f, pixel, id, inside);
        const float grain = Fbm(at * 55.f, pixel * 55.f), stains = Fbm(at * 1.7f + Hash(id) * 40.f, pixel * 1.7f);
        p.tint = lerp(0.86f, 1.08f, Hash(id)) * (1.f + 0.30f * grain + 0.24f * stains);
        p.height += 0.0014f * grain;
        p.joint = float3(0.16f, 0.15f, 0.13f);
        p.roughness = -0.2f * stains;
    }
    else if (kind == SURFACE_FABRIC)
    {
        const float weave = sin(at.x * 900.f) * sin(at.y * 900.f) * saturate(1.f - pixel * 400.f);
        const float folds = Fbm(at * 5.f, pixel * 5.f), threads = Fbm(at * 160.f, pixel * 160.f);
        p.tint = 1.f + 0.22f * weave + 0.22f * folds + 0.45f * threads;
        p.height = 0.0006f * weave + 0.004f * folds;
    }
    else if (kind == SURFACE_BRUSHED)
    {
        const float lines = Fbm(float2(at.x * 4.f, at.y * 500.f), pixel * 250.f);
        p.tint = 1.f + 0.10f * lines;
        p.roughness = 0.25f * lines + 0.10f * Fbm(at * 6.f, pixel * 6.f);
    }
    else if (kind == SURFACE_SHINGLES)
    {
        p = Pieces(at, float2(0.30f, 0.18f), 0.5f, 0.003f, pixel, id, inside);
        p.tint = lerp(0.70f, 1.25f, Hash(id)) * (1.f + 0.5f * Fbm(at * 80.f, pixel * 80.f));
        p.height += 0.010f * (0.5f - inside.y / 0.18f);
        p.joint = float3(0.02f, 0.02f, 0.02f);
    }
    else if (kind == SURFACE_CEILING_TILES)
    {
        // Two feet wide, in a grid of white metal, with small holes.
        p = Pieces(at, float2(0.61f, 0.61f), 0.f, 0.011f, pixel, id, inside);
        const float holes = Fbm(at * 90.f, pixel * 90.f), stains = Fbm(at * 1.5f, pixel * 1.5f);
        p.tint = lerp(0.96f, 1.02f, Hash(id)) * (1.f - 0.5f * saturate(holes - 0.1f) + 0.04f * stains);
        p.height = -p.height;   // the grid hangs a little lower
        p.joint = 0.80f;
    }
    else if (kind == SURFACE_CARPET)
    {
        // Short loops in two colors.
        const float loops = Fbm(at * 170.f, pixel * 170.f), specks = Fbm(at * 45.f + 7.f, pixel * 45.f), worn = Fbm(at * 0.9f, pixel * 0.9f);
        p.tint = 1.f + 0.9f * loops + 0.5f * specks + 0.10f * worn;
        p.height = 0.0010f * loops;
    }
    else if (kind == SURFACE_LAMINATE)
    {
        // Printed wood: fine straight grain, smooth.
        const float grain = Fbm(float2(at.x * 1.6f, at.y * 70.f), pixel * 70.f), wide = Fbm(float2(at.x * 0.7f, at.y * 11.f), pixel * 11.f);
        p.tint = 1.f + 0.16f * grain + 0.12f * wide;
    }
    else if (kind == SURFACE_ASPHALT)
    {
        // Small stones, worn patches, and cracks where two soft noises are equal.
        const float stones = Fbm(at * 85.f, pixel * 85.f), worn = Fbm(at * 0.6f + 3.f, pixel * 0.6f);
        const float2 bent = at + 0.10f * float2(Noise(at * 7.f), Noise(at * 7.f + 31.f));
        const float off = abs(Noise(bent * 0.85f + 11.f) - Noise(bent * 0.85f + 57.f)) / 0.85f;
        const float some = smoothstep(0.52f, 0.70f, Noise(at * 0.55f + 71.f));
        const float width = 0.012f * some;
        p.tint = 1.f + 0.75f * stones + 0.5f * worn;
        p.joint = 0.012f;
        p.jointPart = width > 0.f ? saturate((width - off) / max(0.006f, pixel) + 0.5f) * some : 0.f;
        p.height = 0.0022f * stones - 0.004f * p.jointPart;
        p.roughness = -0.22f * worn;
    }
    return p;
}

// Changes what the material says into what it is at this place.
//   at, facing   place in metres and normal, both in the object's own axes
//   size         its scale, which for a box is how long it is
//   axes         its own x, y and z, in the world
void ApplyPattern(int kind, float3 at, float3 facing, float3 size, float3x3 axes,
                  inout float3 color, inout float roughness, inout float3 normal)
{
    // Must be outside of any branch.
    const float3 change = max(abs(ddx(at)), abs(ddy(at)));
    if (kind <= 0)
        return;

    // Seen from the side it faces most. Along the longer side of a box; otherwise wood stands upright.
    const float3 a = abs(facing);
    int u, v;
    if (a.y >= a.x && a.y >= a.z) { u = 0; v = 2; }
    else if (a.x >= a.z)          { u = 2; v = 1; }
    else                          { u = 0; v = 1; }
    const bool grained = kind == SURFACE_WOOD || kind == SURFACE_PLANKS || kind == SURFACE_BRUSHED || kind == SURFACE_LAMINATE;
    const bool upright = (kind == SURFACE_WOOD || kind == SURFACE_LAMINATE) && v == 1 && size[u] < 1.3f * size[v];
    if (grained && (upright || size[v] > 1.3f * size[u]))
    {
        const int other = u;
        u = v;
        v = other;
    }

    const float2 place = float2(at[u], at[v]);
    const float  pixel = max(max(change[u], change[v]), 1e-5f);
    const Pattern here = PatternAt(kind, place, pixel);

    const float  away = max(0.0007f, pixel);
    const float2 slope = float2(PatternAt(kind, place + float2(away, 0.f), pixel).height,
                                PatternAt(kind, place + float2(0.f, away), pixel).height) - here.height;
    const float2 tilt = clamp(slope / away, -0.8f, 0.8f);
    const float3 lean = tilt.x * float3(u == 0, u == 1, u == 2) + tilt.y * float3(v == 0, v == 1, v == 2);
    normal = normalize(normal - mul(lean, axes));

    color = lerp(color * max(here.tint, 0.f), here.joint, here.jointPart);
    roughness = saturate(roughness + here.roughness);
}
