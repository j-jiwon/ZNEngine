// The Sun, the Moon or a planet: a ball that each pixel meets by itself, with a surface that is calculated.
// Everything is in radii of the ball and on its own axes: y to its north.
#include "atmosphere.hlsli"
#include "space.hlsli"

cbuffer cbPlanet : register(b2)
{
    float4 place;                        // on the screen: left, bottom, right, top
    float3 middle; float kind;           // from the eye; see Body in SolarSystem.h
    float4 toPlanet[3];                  // rows: from the axes of the picture. The y is stretched, so that it is a ball
    float3 light;  float flatness;       // to the Sun; from pole to pole against the width
    float4 shade;                        // the ball that can stand in the light, and its radius. None: 0
    float  pixel;                        // the size of one at the middle
    float  brightness, turned, glow;     // turned: seconds; glow: only the light around the Sun, as far as this
    float  away, truly;                  // in radii of the Earth, as large as it is shown and as it is
    float2 noMore2;
};

struct VS_OUT
{
    float4 pos : SV_Position;
    float2 uv  : TEXCOORD;
};

VS_OUT VS_Main(uint id : SV_VertexID)
{
    const float2 corner = float2(id == 1 || id == 2 || id == 4 ? 1.f : 0.f, id == 2 || id == 4 || id == 5 ? 1.f : 0.f);
    VS_OUT output;
    output.pos = float4(lerp(place.xy, place.zw, corner), 0.f, 1.f);
    output.uv  = output.pos.xy * float2(0.5f, -0.5f) + 0.5f;
    return output;
}

float Random(int3 cell)
{
    uint h = uint(cell.x) * 73856093u ^ uint(cell.y) * 19349663u ^ uint(cell.z) * 83492791u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return float((h ^ (h >> 16)) & 0xffffu) / 65535.f;
}

float Noise(float3 at)
{
    const int3 c = int3(floor(at));
    const float3 f = at - floor(at), u = f * f * (3.f - 2.f * f);
    const float4 low  = float4(Random(c), Random(c + int3(1, 0, 0)), Random(c + int3(0, 1, 0)), Random(c + int3(1, 1, 0)));
    const float4 high = float4(Random(c + int3(0, 0, 1)), Random(c + int3(1, 0, 1)), Random(c + int3(0, 1, 1)), Random(c + int3(1, 1, 1)));
    const float4 x = lerp(low, high, u.z);
    return lerp(lerp(x.x, x.y, u.x), lerp(x.z, x.w, u.x), u.y);
}

// Finer and finer, as far as a pixel can show it.
float Rough(float3 at, float size)
{
    float sum = 0.f, weight = 0.5f;
    [loop] for (int i = 0; i < 6; ++i)
    {
        const float seen = saturate(1.5f - 2.f * size);
        sum += weight * (seen > 0.f ? lerp(0.5f, Noise(at), seen) : 0.5f);
        at = at * 2.03f + 7.7f;
        size *= 2.03f;
        weight *= 0.5f;
    }
    return sum;
}

// Holes of all sizes. x: how bright the ground is for it, y: how much the light falls into it.
float2 Craters(float3 at, float3 toLight, float size)
{
    float2 sum = 0.f;
    float scale = 5.f;
    [loop] for (int i = 0; i < 5; ++i, scale *= 2.1f)
    {
        const float seen = saturate(1.5f - 3.f * size * scale);
        [branch] if (seen <= 0.f)
            break;
        const float3 p = at * scale + 13.7f * i;
        const int3 first = int3(floor(p - 0.5f));
        [loop] for (int k = 0; k < 8; ++k)
        {
            const int3 cell = first + int3(k & 1, (k >> 1) & 1, k >> 2);
            const float3 off = p - (cell + 0.5f + 0.4f * (float3(Random(cell), Random(cell + 31), Random(cell + 57)) - 0.5f));
            const float radius = 0.10f + 0.22f * pow(Random(cell + 91), 2.f);
            const float d = length(off) / radius;
            if (d > 1.6f || Random(cell + 113) > 0.6f)
                continue;
            const float inside = smoothstep(0.55f, 0.95f, d) * (1.f - smoothstep(0.95f, 1.05f, d)), outside = smoothstep(0.95f, 1.05f, d) * (1.f - smoothstep(1.05f, 1.6f, d));
            sum += seen * float2(0.10f * (inside + outside) - 0.06f * (1.f - smoothstep(0.5f, 0.9f, d)),
                                 dot(off / max(length(off), 1e-4f), toLight) * (0.6f * outside - 0.9f * inside));
        }
    }
    return sum;
}

float3 At(float longitude, float latitude)
{
    const float2 a = radians(float2(longitude, latitude));
    return float3(cos(a.y) * cos(a.x), sin(a.y), cos(a.y) * sin(a.x));
}

// 1 in a round place of this many degrees, with a rough edge.
float Spot(float3 at, float longitude, float latitude, float size, float edge)
{
    const float away = degrees(acos(clamp(dot(at, At(longitude, latitude)), -1.f, 1.f)));
    return 1.f - smoothstep(0.70f, 1.20f, away / size + edge);
}

float3 MoonColor(float3 at, float3 toLight, float size, inout float slope)
{
    // The dark seas, where they are on the real one.
    const float edge = 1.5f * (Rough(at * 6.f, size * 6.f) - 0.5f);
    float dark = Spot(at, -16.f, 33.f, 19.f, edge);                 // Imbrium
    dark = max(dark, Spot(at, 17.f, 28.f, 11.5f, edge));            // Serenitatis
    dark = max(dark, Spot(at, 31.f, 8.f, 14.f, edge));              // Tranquillitatis
    dark = max(dark, Spot(at, 59.f, 17.f, 8.5f, edge * 0.4f));      // Crisium
    dark = max(dark, Spot(at, 51.f, -8.f, 12.f, edge));             // Fecunditatis
    dark = max(dark, Spot(at, 35.f, -15.f, 6.f, edge * 0.5f));      // Nectaris
    dark = max(dark, Spot(at, -39.f, -24.f, 8.f, edge * 0.5f));     // Humorum
    dark = max(dark, Spot(at, -17.f, -20.f, 13.f, edge));           // Nubium
    dark = max(dark, Spot(at, -57.f, 18.f, 21.f, edge));            // Procellarum
    dark = max(dark, Spot(at, -42.f, 2.f, 17.f, edge));
    dark = max(dark, 0.7f * Spot(at, 147.f, 27.f, 6.f, edge));      // Moscoviense, on the far side
    const float2 holes = Craters(at, toLight, size);
    slope += holes.y * (1.f - 0.75f * dark);
    float color = lerp(0.44f, 0.20f, dark * (0.65f + 0.5f * Rough(at * 3.f + 9.f, size * 3.f))) * (0.75f + 0.5f * Rough(at * 9.f, size * 9.f)) + holes.x * (1.f - 0.6f * dark);
    // Bright lines around young holes.
    const float3 tycho = At(-11.f, -43.f), copernicus = At(-20.f, 10.f);
    const float3 a = at - tycho * dot(at, tycho), b = at - copernicus * dot(at, copernicus);
    const float farA = length(a), farB = length(b);
    color += 0.14f * smoothstep(0.55f, 0.85f, Noise(normalize(a + 1e-5f) * 17.f)) * smoothstep(0.04f, 0.10f, farA) * exp(-farA * 2.6f) * step(0.f, dot(at, tycho)) + 0.25f * exp(-farA * farA * 900.f);
    color += 0.10f * smoothstep(0.5f, 0.8f, Noise(normalize(b + 1e-5f) * 15.f)) * smoothstep(0.02f, 0.06f, farB) * exp(-farB * 7.f) * step(0.f, dot(at, copernicus)) + 0.18f * exp(-farB * farB * 1400.f);
    return color * float3(1.f, 0.96f, 0.90f);
}

float3 Bands(float latitude, const float4 band[12])
{
    // xyz: color, w: from this latitude on, south to north.
    float3 color = band[0].xyz;
    [unroll] for (int i = 1; i < 12; ++i)
        color = lerp(color, band[i].xyz, smoothstep(band[i].w - 1.6f, band[i].w + 1.6f, latitude));
    return color;
}

float3 JupiterColor(float3 at, float size)
{
    static const float4 kBands[12] = {
        float4(0.40f, 0.36f, 0.33f, -90), float4(0.58f, 0.50f, 0.42f, -52), float4(0.47f, 0.36f, 0.28f, -40), float4(0.72f, 0.64f, 0.53f, -34),
        float4(0.50f, 0.32f, 0.20f, -19), float4(0.80f, 0.74f, 0.64f, -7), float4(0.70f, 0.58f, 0.43f, -1), float4(0.82f, 0.76f, 0.66f, 2),
        float4(0.48f, 0.27f, 0.15f, 8), float4(0.74f, 0.66f, 0.54f, 19), float4(0.52f, 0.42f, 0.33f, 28), float4(0.44f, 0.40f, 0.37f, 48) };
    const float latitude = degrees(asin(clamp(at.y, -1.f, 1.f)));
    // The red spot pushes the bands aside.
    const float3 spot = At(-70.f, -22.f);
    const float3 east = normalize(cross(float3(0.f, 1.f, 0.f), spot)), up = cross(spot, east);
    const float2 off = float2(dot(at, east), dot(at, up)) / float2(0.17f, 0.095f);
    const float near = dot(at, spot) > 0.f ? exp(-dot(off, off) * 0.7f) : 0.f;
    const float3 wide = at * float3(5.f, 22.f, 5.f);
    const float swirl = Rough(wide + 1.5f * Rough(at * float3(9.f, 30.f, 9.f), size * 30.f), size * 22.f) - 0.5f;
    float3 color = Bands(latitude + 11.f * swirl + 6.f * near * sign(off.y), kBands);
    color *= color * 1.35f;
    color *= 0.85f + 0.6f * (Rough(at * float3(12.f, 60.f, 12.f) + 3.f * swirl, size * 60.f));
    const float inside = 1.f - smoothstep(0.75f, 1.05f, length(off) + 0.3f * swirl);
    return lerp(color, float3(0.52f, 0.17f, 0.08f) * (0.8f + 0.5f * Rough(float3(length(off) * 6.f, atan2(off.y, off.x) * 0.6f, 1.f), size * 40.f)), inside * step(0.f, dot(at, spot)));
}

float3 SaturnColor(float3 at, float size)
{
    const float latitude = at.y;
    const float wave = Rough(at * float3(2.f, 18.f, 2.f), size * 18.f) - 0.5f;
    const float lines = 0.5f + 0.5f * sin(latitude * 34.f + 3.f * wave) * exp(-latitude * latitude);
    float3 color = lerp(float3(0.62f, 0.50f, 0.32f), float3(0.80f, 0.69f, 0.48f), lines);
    color = lerp(color, float3(0.48f, 0.47f, 0.40f), smoothstep(0.75f, 0.98f, abs(latitude)));
    return color * color * (1.25f + 0.35f * wave);
}

// How much of the light the rings take, by the distance from the middle.
float RingAt(float far, float size)
{
    if (far < 1.235f || far > 2.27f)
        return 0.f;
    const float soft = max(size, 0.002f);
    float thick = 0.12f * smoothstep(1.235f, 1.30f, far);                                                    // C
    thick = lerp(thick, 0.88f, smoothstep(1.525f - soft, 1.535f + soft, far));                               // B
    thick = lerp(thick, 0.06f, smoothstep(1.950f - soft, 1.955f + soft, far));                               // the gap of Cassini
    thick = lerp(thick, 0.62f, smoothstep(2.025f - soft, 2.030f + soft, far));                               // A
    thick *= 1.f - 0.9f * saturate(0.003f / soft) * smoothstep(2.208f - soft, 2.212f, far) * (1.f - smoothstep(2.217f, 2.221f + soft, far));   // Encke
    thick *= 1.f - smoothstep(2.262f - soft, 2.27f, far);
    const float grain = lerp(Noise(float3(far * 260.f, 1.f, 1.f)), 0.5f, saturate(size * 200.f)) * 0.5f + lerp(Noise(float3(far * 60.f, 5.f, 1.f)), 0.5f, saturate(size * 50.f)) * 0.5f;
    return saturate(thick * (0.62f + 0.75f * grain));
}

float3 Surface(float3 at, float3 toLight, float size, inout float slope)
{
    float3 result;
    [branch] if (kind == 1.f)   // Mercury
    {
        const float2 holes = Craters(at, toLight, size);
        slope += holes.y;
        result = (0.26f * (0.7f + 0.6f * Rough(at * 6.f, size * 6.f)) + holes.x) * float3(1.f, 0.92f, 0.82f);
    }
    else if (kind == 2.f)   // Venus: only clouds
    {
        const float3 drawn = at * float3(1.6f, 4.5f, 1.6f) + float3(0.f, 1.8f * abs(at.y), 0.f);
        const float swirl = Rough(drawn + Rough(drawn * 2.f, size * 9.f), size * 5.f);
        result = lerp(float3(0.62f, 0.48f, 0.28f), float3(0.88f, 0.80f, 0.62f), smoothstep(0.3f, 0.7f, swirl));
    }
    else if (kind == 3.f)   // the Earth, when it is only a dot
        result = lerp(float3(0.10f, 0.22f, 0.45f), 0.8f, smoothstep(0.4f, 0.6f, Rough(at * 3.f, size * 3.f)));
    else if (kind == 4.f)
        result = MoonColor(at, toLight, size, slope);
    else if (kind == 5.f)   // Mars
    {
        const float rough = Rough(at * 3.5f, size * 3.5f), fine = Rough(at * 14.f, size * 14.f), edge = 1.1f * (rough - 0.5f);
        float dark = smoothstep(0.46f, 0.62f, rough + 0.10f * exp(-pow((at.y + 0.42f) / 0.28f, 2.f)) - 0.02f);
        dark = max(dark, Spot(at, 69.f, 9.f, 11.f, edge));                             // Syrtis Major
        dark *= 1.f - 0.8f * Spot(at, -112.f, 5.f, 32.f, edge);                        // the high plain of Tharsis
        float3 color = lerp(float3(0.60f, 0.24f, 0.095f), float3(0.20f, 0.10f, 0.065f), 0.8f * dark) * (0.75f + 0.5f * fine);
        color = lerp(color, float3(0.68f, 0.40f, 0.22f), 0.7f * Spot(at, 70.f, -42.f, 16.f, 0.4f * edge));   // Hellas
        const float2 holes = Craters(at, toLight, size);
        slope += 0.35f * holes.y;
        // Valles Marineris, 4000 km of canyon.
        const float3 a = At(-92.f, -7.f), b = At(-45.f, -13.f), normal = normalize(cross(a, b));
        const float along = saturate(dot(at - a, b - a) / dot(b - a, b - a));
        const float beside = dot(at, normal) + 0.02f * (fine - 0.5f);
        color *= 1.f - 0.6f * exp(-beside * beside * 2500.f) * smoothstep(0.f, 0.1f, along) * (1.f - smoothstep(0.85f, 1.f, along)) * step(0.f, dot(at, a));
        // Ice at the poles.
        const float ice = max(smoothstep(0.978f, 0.990f, at.y + 0.05f * (fine - 0.5f)), smoothstep(0.984f, 0.992f, -at.y + 0.04f * (fine - 0.5f)));
        result = lerp(color, 0.85f, ice);
    }
    else if (kind == 6.f)
        result = JupiterColor(at, size);
    else if (kind == 7.f)
        result = SaturnColor(at, size);
    else if (kind == 8.f)   // Uranus
        result = lerp(float3(0.42f, 0.66f, 0.70f), float3(0.60f, 0.78f, 0.78f), smoothstep(0.3f, 0.95f, at.y));
    else if (kind == 9.f)   // Neptune
    {
        const float wave = Rough(at * float3(2.5f, 14.f, 2.5f), size * 14.f);
        const float streak = smoothstep(0.62f, 0.75f, Rough(at * float3(5.f, 40.f, 5.f) + 4.f, size * 40.f)) * exp(-pow((abs(at.y) - 0.45f) / 0.15f, 2.f));
        result = lerp(float3(0.13f, 0.27f, 0.55f), float3(0.24f, 0.43f, 0.72f), wave) + 0.35f * streak;
    }
    else   // Pluto, with its bright heart
    {
        const float rough = Rough(at * 4.f, size * 4.f), edge = 0.8f * (rough - 0.5f);
        const float2 holes = Craters(at, toLight, size);
        slope += 0.5f * holes.y;
        float3 color = lerp(float3(0.30f, 0.20f, 0.14f), float3(0.62f, 0.52f, 0.42f), smoothstep(0.35f, 0.6f, rough + 0.12f * at.y));
        result = lerp(color, float3(0.86f, 0.80f, 0.72f), max(Spot(at, 170.f, 18.f, 20.f, edge), Spot(at, -165.f, 5.f, 18.f, edge)));
    }
    return result;
}

float3 SunColor(float3 at, float facing, float size)
{
    const float grain = Rough(at * 26.f + turned * 0.02f, size * 26.f), large = Rough(at * 5.f, size * 5.f);
    const float spots = smoothstep(0.66f, 0.72f, Rough(at * 7.f + 31.f, size * 7.f)) * exp(-pow((abs(at.y) - 0.3f) / 0.15f, 2.f));
    // Darker and redder to the edge.
    const float3 edge = pow(max(facing, 0.02f), float3(0.35f, 0.55f, 0.85f));
    return float3(1.f, 0.80f, 0.52f) * edge * (0.10f + 1.5f * grain * grain + 0.5f * large) * (1.f - 0.8f * spots) * brightness;
}

float ShadeOf(float3 at)
{
    const float3 to = shade.xyz - at;
    const float away = max(length(to), 1e-3f);
    const float apart = length(cross(to, light)) / away, size = shade.w / away;
    return shade.w <= 0.f || dot(to, light) < 0.f ? 1.f : smoothstep(size - sunRadius, size + sunRadius, apart);
}

float4 PS_Main(VS_OUT input) : SV_Target
{
    const float3 look = WayOf(input.uv);
    const float3 way = float3(dot(toPlanet[0].xyz, look), dot(toPlanet[1].xyz, look), dot(toPlanet[2].xyz, look));
    const float a = dot(way, way), b = dot(middle, way);
    const float3 closest = way * (b / a) - middle;      // from its middle
    const float beside = length(closest);

    [branch] if (glow > 0.f)
    {
        const float off = max(beside - 1.f, 0.f);
        const float light_ = b > 0.f ? 0.55f * exp(-off * 3.5f) + 0.10f * exp(-off * 0.9f) : 0.f;
        return float4(light_ * brightness * 0.06f * float3(1.f, 0.72f, 0.42f) * saturate((glow - beside) * 0.5f), 1.f);
    }

    float3 color = 0.f;
    float cover = b > 0.f ? saturate((1.f - beside) / pixel + 0.5f) : 0.f;
    float depth = 1e30f;
    [branch] if (cover > 0.f)
    {
        const float into = sqrt(max(1.f - beside * beside, 0.f));
        const float3 at = normalize(closest - way * (into / sqrt(a)));
        depth = b / a - into / sqrt(a);
        const float3 normal = normalize(float3(at.x, at.y / flatness, at.z)), back = -normalize(float3(way.x, way.y * flatness, way.z));
        const float facing = saturate(dot(normal, back));
        const float size = pixel / max(facing, 0.15f);
        if (kind == 0.f)
            color = SunColor(at, facing, size);
        else
        {
            float slope = 0.f;
            const float3 ground = Surface(at, light, size, slope);
            const float straight = dot(normal, light);
            const bool hasAir = kind == 2.f || kind >= 6.f && kind <= 9.f;
            // Dust throws the light back: the full Moon is as bright at the edge as in the middle.
            const float rocky = saturate(straight + 0.55f * slope * saturate(straight * 6.f)) * 2.f / (saturate(straight) + facing + 0.25f);
            float lit = hasAir ? smoothstep(-0.06f, 1.f, straight) * 1.15f * (0.55f + 0.45f * facing) : 0.62f * rocky * saturate(straight * 12.f);
            if (kind == 5.f)
                lit = lerp(lit, saturate(straight), 0.5f);
            const float shaded = ShadeOf(at);
            // From far away it is a dot, which should be seen from every side.
            const float seenFromFar = 0.22f * smoothstep(0.04f, 0.12f, pixel) * smoothstep(100.f, 1000.f, truly);
            // In the shadow of the Earth only what its air bends into it: red.
            const float3 left = lerp(float3(0.17f, 0.040f, 0.013f) * (kind == 4.f ? 1.f : 0.f), 1.f, shaded);
            if (kind == 7.f && light.y * at.y < 0.f)
            {
                const float3 on = at * float3(1.f, flatness, 1.f), hit = on - light * (on.y / light.y);
                lit *= 1.f - 0.85f * RingAt(length(hit.xz), 0.01f);
            }
            color = ground * (lit * left * brightness + 0.0025f + seenFromFar);
            if (kind == 5.f)   // a little dust in the air
                color += float3(0.30f, 0.20f, 0.14f) * pow(1.f - facing, 4.f) * saturate(straight + 0.1f) * brightness * 0.5f;
        }
    }

    [branch] if (kind == 7.f)
    {
        const float t = middle.y / way.y;
        const float3 on = way * t - middle;
        const float far = length(on.xz);
        const float size = pixel / max(abs(way.y) / length(way), 0.02f);
        if (t > 0.f)
        {
            float thick = RingAt(far, min(size, 0.1f));
            // Behind the ball it is hidden, before it the ball shines through.
            if (t > depth)
                thick *= 1.f - cover;
            const float3 lightHere = normalize(float3(light.x, light.y / flatness, light.z));
            const float along = dot(on, lightHere), aside = length(on - lightHere * along);
            const float shaded = along < 0.f ? smoothstep(0.985f, 1.015f, aside) : 1.f;
            const float bothSides = middle.y * light.y < 0.f ? 1.f : 0.30f;       // the eye and the Sun on the same side
            const float3 tone = lerp(float3(0.50f, 0.42f, 0.32f), float3(0.80f, 0.70f, 0.54f), smoothstep(1.5f, 1.7f, far)) * lerp(1.f, 0.82f, step(2.f, far));
            const float3 ring = tone * brightness * (0.9f * shaded * bothSides + 0.01f);
            const float over = thick + cover * (1.f - thick);
            color = (ring * thick + color * cover * (1.f - thick)) / max(over, 1e-4f);
            cover = over;
        }
    }
    if (cover <= 0.f)
        discard;

    float3 through;
    const float3 air = AirLight(skyEye, look, away, skySun, through);
    return float4(color * through + air, cover);
}
