// The ground of the Earth, one patch at a time (Graphics/Effects/ZNGlobe). Places are relative to the eye:
// on the scale of the Earth floats are too coarse for anything else.
#include "sea.hlsli"
#include "weather.hlsli"

cbuffer cbPatch : register(b1)
{
    float3 offset; float mix;            // from the eye to the middle of the patch, metres
    float4 part, coarsePart;             // of the pictures: corner and size
    float3 waveMiddle;                   // the middle of the patch, for the waves
    float photo;                         // 1: from a plane
};

Texture2D   picture : register(t0);
TextureCube night   : register(t1);
Texture2D   coarse  : register(t2);      // shown until the picture has faded in
TextureCube clouds  : register(t3);
Texture2D   climate : register(t4);      // see season.hlsli
Texture2D   cloudsBefore : register(t5); // see weather_step.hlsli
Texture2D   cloudsAfter  : register(t6);
Texture2D   air          : register(t7); // see weather_air.hlsli
SamplerState sampler0 : register(s0);
SamplerState clamped  : register(s2);

struct VS_IN
{
    float3 pos    : POSITION;
    float4 color  : COLOR;       // x: height of the ground, also below the sea
    float2 uv     : TEXCOORD;
    float3 normal : NORMAL;
};

struct VS_OUT
{
    float4 pos    : SV_Position;
    float3 away   : POSITION;    // from the eye, metres
    float2 uv     : TEXCOORD;
    float3 normal : NORMAL;
    float3 wave   : COLOR0;
    float  height : COLOR1;
};

VS_OUT VS_Main(VS_IN input)
{
    VS_OUT output;
    output.away = offset + input.pos;
    output.pos = mul(float4(output.away, 1.f), viewProjection);
    output.uv = input.uv;
    output.normal = input.normal;
    output.wave = waveMiddle + input.pos;
    output.height = input.color.x;
    return output;
}

// Where this line from the eye meets a ball a little larger than the Earth. Negative: it does not.
float DistanceToBall(float3 from, float3 way, float above)
{
    const float along = dot(from, way);
    const float3 aside = from - way * along;
    const float inside = (1.f + above) * (1.f + above) - dot(aside, aside);
    return inside < 0.f ? -1.f : -along - sqrt(inside);
}

// The calculated ones are carried on from the hour before and back from the hour after, so that they move
// evenly. What is smaller than their picture is made up, and goes with the wind for a while.
float CloudOfWeather(float3 up, float pixel)
{
    const float2 uv = OnPicture(up);
    const float3 wind = air.SampleLevel(sampler0, InHalf(uv, false), 0).xyz * kHourInRadii;
    const float4 water = lerp(cloudsBefore.SampleLevel(sampler0, OnPicture(normalize(up - wind * hourShare)), 0),
                              cloudsAfter.SampleLevel(sampler0, OnPicture(normalize(up + wind * (1.f - hourShare))), 0), hourShare);
    float small = 0.f;
    [unroll] for (int i = 0; i < 2; ++i)
    {
        const float turn = weatherHours / 8.f + 0.5f * i, share = frac(turn);
        const float3 at = up - wind * 8.f * (share - 0.5f) + 0.37f * i;
        float sum = 0.f, strength = 0.42f, size = 420.f;   // km
        [unroll] for (int k = 0; k < 5; ++k)
        {
            sum += strength * lerp(0.5f, Lumps(at * kEarth / size + 5.1f * k), saturate(1.5f - 3.f * pixel / (1000.f * size)));
            size *= 0.45f;
            strength *= 0.72f;
        }
        small += (1.f - abs(2.f * share - 1.f)) * sum / 1.2098f;
    }
    small = saturate(0.5f + 1.7f * (small - 0.5f));
    const float high = 1.f - exp(-2.1f * water.y * (0.12f + 2.6f * small * small));
    const float veil = 0.42f * smoothstep(0.78f, 1.06f, water.x + 0.45f * (small - 0.5f)) * (0.4f + 0.9f * small);
    const float low = 0.62f * smoothstep(0.35f, 0.85f, water.z + 0.9f * (small - 0.5f));
    return 1.f - (1.f - high) * (1.f - veil) * (1.f - low);
}

float Cloud(float3 at, float pixel)
{
    float cover = 0.f;
    // The picture is of no use at the poles.
    if (weather < 1.f)
        cover = smoothstep(0.05f, 0.75f, clouds.SampleLevel(sampler0, at, 0).r) * (1.f - smoothstep(0.93f, 0.98f, abs(normalize(at).y)));
    [branch] if (weather > 0.f)
        cover = lerp(cover, CloudOfWeather(normalize(at), pixel), weather);
    return cover * cloudiness;
}

// Between the points of a picture that is shown larger than it is: a curve through 4x4 of them keeps edges sharp.
float3 Enlarged(Texture2D from, float2 at)
{
    float2 size;
    from.GetDimensions(size.x, size.y);
    const float2 on = at * size - 0.5f, first = floor(on), t = on - first;
    const float2 a = t * (-0.6f + t * (1.2f - 0.6f * t)), d = t * t * (-0.6f + 0.6f * t);
    const float2 b = 1.f + t * t * (-2.4f + 1.4f * t), c = t * (0.6f + t * (1.8f - 1.4f * t));
    const float2 middle = first + 0.5f + c / (b + c);
    const float2 x[3] = { float2(first.x - 0.5f, a.x), float2(middle.x, b.x + c.x), float2(first.x + 2.5f, d.x) };
    const float2 y[3] = { float2(first.y - 0.5f, a.y), float2(middle.y, b.y + c.y), float2(first.y + 2.5f, d.y) };
    float3 sum = 0.f;
    [unroll] for (int i = 0; i < 9; ++i)
        sum += from.SampleLevel(clamped, float2(x[i % 3].x, y[i / 3].x) / size, 0).rgb * x[i % 3].y * y[i / 3].y;
    return max(sum, 0.f);
}

// Seen from the side a pixel covers a long strip of the ground: the mean of a few places in it.
float3 Ground(Texture2D from, float4 at, float2 uv, float2 strip)
{
    [branch] if (max(abs(strip.x * at.z), abs(strip.y * at.w)) * 256.f < 0.8f)
        return Enlarged(from, at.xy + uv * at.zw);
    float3 sum = 0.f;
    [unroll] for (int i = 0; i < 4; ++i)
        sum += from.SampleLevel(clamped, at.xy + (uv + strip * ((i + 0.5f) / 4.f - 0.5f)) * at.zw, 0).rgb;
    return sum / 4.f;
}

// What the tone mapping (tonemap.hlsli) makes this color of. By itself it makes dark places darker and bright
// ones brighter, and of a photo only stains are left.
float3 BeforeToneMapping(float3 shown)
{
    const float3 y = min(shown, 0.92f), a = 2.51f - 2.43f * y, b = 0.03f - 0.59f * y;
    return (sqrt(b * b + 0.56f * a * y) - b) / (2.f * a);
}

struct Season { float snow; float land, sea; float ice; };   // mm of water; degrees; how much of the sea

Season SeasonAt(float3 up, float height)
{
    const float2 place = float2(atan2(up.z, up.x) / 6.2831853f + 0.5f, 0.25f - asin(clamp(up.y, -1.f, 1.f)) / 6.2831853f);
    const float down = clamp(place.y, 0.002f, 0.498f);
    const float4 snow = climate.SampleLevel(sampler0, float2(place.x, down), 0), rest = climate.SampleLevel(sampler0, float2(place.x, down + 0.5f), 0);
    height = max(height, 0.f);
    Season season;
    // At 0, 1500, 3000 and 5000 m.
    season.snow = lerp(lerp(lerp(snow.x, snow.y, saturate(height / 1500.f)), snow.z, saturate((height - 1500.f) / 1500.f)), snow.w, saturate((height - 3000.f) / 2000.f));
    season.land = rest.x - 0.0065f * height;
    season.sea = rest.y;
    season.ice = rest.z;
    return season;
}

// Uneven, as snow and ice are at their edges. 0 to 1, and even where it is smaller than a pixel.
float Uneven(float3 up, float pixel)
{
    float sum = 0.f, strength = 0.4f, size = 260000.f;
    [unroll] for (int i = 0; i < 5; ++i)
    {
        sum += strength * lerp(0.5f, Hills(up * kEarth * 1000.f / size + 7.3f * i).w, saturate(1.5f - 3.f * pixel / size));
        size *= 0.31f;
        strength *= 0.72f;
    }
    return sum / 1.1522f;
}

// The light that the tone mapping turns into this color of the screen.
float3 LightFor(float3 shown)
{
    const float3 y = pow(max(shown, 0.f), 2.2f), a = 2.51f - 2.43f * y, b = 0.03f - 0.59f * y;
    return (sqrt(b * b + 0.56f * a * y) - b) / (2.f * a);
}

// Must match kWarmth in EarthScene.
float3 WarmthColor(float degrees)
{
    static const float kAt[7] = { -40.f, -20.f, -5.f, 5.f, 15.f, 25.f, 35.f };
    static const float3 kColor[7] = { float3(0.36f, 0.20f, 0.55f), float3(0.20f, 0.36f, 0.78f), float3(0.60f, 0.80f, 0.93f), float3(0.55f, 0.77f, 0.55f),
                                      float3(0.96f, 0.86f, 0.42f), float3(0.92f, 0.52f, 0.22f), float3(0.70f, 0.12f, 0.12f) };
    float3 color = kColor[0];
    [unroll] for (int i = 1; i < 7; ++i)
        color = lerp(color, kColor[i], saturate((degrees - kAt[i - 1]) / (kAt[i] - kAt[i - 1])));
    return color;
}

float4 PS_Main(VS_OUT input) : SV_Target
{
    float3 normal = normalize(input.normal);
    float3 away = input.away, wave = input.wave;
    const float toGround = length(away);
    const float3 way = away / toGround;
    float pixel = max(length(ddx(away)), length(ddy(away)));

    // Close to the sea this is its bottom. Seen from the air, the surface above it is drawn in its place.
    const float glass = diving > 0.f ? AtGlass(way) : 1.f;
    const bool isUnder = glass < 0.f, isBottom = diving > 0.f && input.height < 0.f;
    if (isUnder && !isBottom)
        discard;   // land, behind the surface
    [branch] if (isBottom && !isUnder)
    {
        const float there = DistanceToSea(way, max(altitude, 0.3f));
        if (there > 0.f && there < toGround)
        {
            away = way * there;
            wave = waveEye + away;
            normal = above;
            pixel = there * 0.0008f / max(-dot(way, above), 0.02f);
        }
    }
    const float distance = length(away);
    const float3 up = normalize(eye + away / (kEarth * 1000.f));
    const Day day = DayAt(up);
    const float height = day.height;
    const float2 acrossPixel = ddx(input.uv), downPixel = ddy(input.uv);
    const float2 strip = dot(acrossPixel, acrossPixel) > dot(downPixel, downPixel) ? acrossPixel : downPixel;
    float3 color = Ground(picture, part, input.uv, strip);
    if (mix < 1.f)
        color = lerp(Ground(coarse, coarsePart, input.uv, strip), color, mix);

    [branch] if (isUnder)
        return float4(EdgeAtGlass(ThroughSea(Bottom(color, normal, wave, way, distance, -input.height, day), way, distance, day), glass), 1.f);

    // The sea: below 0 and blue, or deep. There is land below 0 too.
    const float blue = saturate(4.f * (max(color.b, 0.9f * color.g) - 1.2f * color.r) / max(color.r + color.g + color.b, 0.01f));
    const float deep = smoothstep(-8.f, -25.f, input.height) * step(color.r, 1.4f * color.b);
    float sea = isBottom ? smoothstep(0.f, -0.5f, input.height) : (1.f - smoothstep(-1.f, 1.5f, input.height)) * max(blue, deep);
    if (up.y > 0.9962f)   // no picture and no heights there
        sea = 1.f;
    // A photo from a plane shows harbours, ships and waves by itself. Drawn only on the way down into it.
    const float water = sea;
    if (photo > 0.f)
        sea *= isBottom ? saturate((300.f - altitude) / 150.f) : 0.f;

    const float bright = saturate(4.f * dot(color, float3(0.3f, 0.6f, 0.1f)));

    // The picture is of summer: leaves fall, then snow falls and the sea freezes.
    float ice = 0.f, shownWarmth = 0.f;
    [branch] if (seasons > 0.f || showWarmth > 0.f)
    {
        const Season season = SeasonAt(up, input.height);
        shownWarmth = lerp(season.land, season.sea, water);
        const float uneven = Uneven(up, pixel);
        const float green = saturate(8.f * (color.g - 0.9f * max(color.r, color.b)) / max(color.r + color.g + color.b, 0.01f));
        // Close to the ground it would only hide what the picture shows.
        const float shown = seasons * lerp(0.15f, 1.f, smoothstep(8000.f, 120000.f, altitude));
        const float bare = shown * (1.f - water) * green * (1.f - smoothstep(2.f, 13.f, season.land));
        color = lerp(color, (0.35f * dot(color, float3(0.3f, 0.6f, 0.1f)) + 0.65f * sqrt(0.09f * dot(color, float3(0.3f, 0.6f, 0.1f)))) * float3(1.28f, 1.02f, 0.72f), 0.8f * bare);

        // Trees stand out of it, and in dry places (brown in the picture) little falls.
        const float light = dot(color, float3(0.3f, 0.6f, 0.1f));
        const float dry = saturate(6.f * (color.r - color.g) / max(color.r + color.g + color.b, 0.01f)) * saturate(8.f * (light - 0.06f)) * (1.f - bare);
        const float amount = season.snow * (1.f - 0.93f * dry);
        const float snow = shown * (1.f - water) * smoothstep(0.f, 1.f, amount / 18.f + 1.3f * (uneven - 0.5f) * saturate(amount / 4.f));
        color = lerp(color, lerp(float3(0.20f, 0.22f, 0.24f), float3(0.64f, 0.68f, 0.74f), smoothstep(0.02f, 0.20f, light)), 0.93f * snow);
        ice = seasons * sea * smoothstep(0.35f, 0.65f, season.ice + 0.9f * (uneven - 0.5f)) * lerp(0.72f, 0.95f, season.ice) * saturate((altitude - 300.f) / 2000.f);
    }

    // The sun, and the sky, which still shines a little after sunset.
    // The picture has shadows of its own: only a part of what the slopes would do.
    const float slope = lerp(height, dot(normal, sun), 0.75f * (1.f - water));
    const float cloudShadow = 1.f - 0.6f * (cloudiness > 0.f ? Cloud(up + sun * 0.004f, pixel) : 0.f);
    const float3 sunlight = day.beam * saturate(slope) * cloudShadow;
    // The deep sea has no color of its own to show, only the seams between pictures of different days.
    color = lerp(color, kDeepSea, max(0.85f * closeness, saturate((300.f - altitude) / 150.f) * diving) * sea * smoothstep(-15.f, -60.f, input.height));

    // Snow and clouds in the picture would only be white.
    const float brightness = dot(color, float3(0.3f, 0.6f, 0.1f));
    color *= 1.f / (1.f + 1.2f * max(brightness - 0.15f, 0.f));
    color *= sunlight + day.sky + day.night;

    // From just above, the bottom can be seen through it.
    [branch] if (isBottom && altitude < 80.f && input.height > -60.f)
    {
        const float depth = -input.height, path = max(toGround - distance, 0.f) * 0.8f;
        const float3 bottom = Bottom(color, normalize(input.normal), input.wave, way, toGround, depth, day);
        const float3 clear = bottom * exp(-kBeamLoss * path) + kDeepSea * DayUnderSea(day, 0.f) * (1.f - exp(-(kBeamLoss + kDayLoss) * path));
        color = lerp(color, clear, sea * saturate((80.f - altitude) / 50.f));
    }

    [branch] if (sea > 0.f)
    {
        color = SeaFromAbove(color, up, way, wave, pixel, day, cloudShadow, sea);
        color = lerp(color, float3(0.42f, 0.47f, 0.52f) * (day.beam * saturate(height) * cloudShadow + day.sky + day.night), ice);
    }

    // The picture of the night is dark blue where there are no lights.
    const float3 lights = max(night.Sample(sampler0, up).rgb - float3(0.012f, 0.012f, 0.026f), 0.f);
    // Near the ground one pixel of that picture is a whole town: let the bright parts of it shine.
    color += lights * nightLights * lerp(1.f, 0.35f * bright * bright * bright, closeness) * (1.f - smoothstep(-0.12f, 0.03f, height));

    if (showWarmth > 0.f)
        color = LightFor(WarmthColor(shownWarmth) * lerp(0.82f, 1.f, saturate(0.5f + 0.5f * dot(normal, sun) + 0.25f * bright)));

    if (showPatches > 0.f)
    {
        const float2 edge = min(input.uv, 1.f - input.uv) / max(fwidth(input.uv), 1e-6f);
        color = lerp(float3(1.f, 0.25f, 0.05f), color, saturate(min(edge.x, edge.y) - 0.5f));
    }

    [branch] if (cloudiness > 0.f)
    {
        const float there = DistanceToBall(eye, way, 7.f / kEarth);
        if (there > 0.f)
        {
            const float3 at = eye + way * there;
            const float cover = 0.92f * Cloud(at, pixel);
            // Thicker ones towards the sun throw a shadow on it.
            const float shade = weather > 0.f ? 1.f - 0.45f * weather * saturate(1.5f * (Cloud(at + 0.0045f * (sun - at * dot(at, sun)), pixel) - cover)) : 1.f;
            const float sunHeight = dot(normalize(at), sun);
            const float3 lit = 0.75f * (3.0f * shade * saturate(sunHeight * 1.1f + 0.05f) * SunlightAt(at, sun) + day.sky) + 0.3f * day.night;
            color = lerp(color, lit, cover);
        }
    }

    float through = distance / (kEarth * 1000.f);
    // From far away the pieces are large, and their flat triangles kilometres below the round ground.
    const float along = dot(eye, way);
    const float3 aside = eye - way * along;
    if (dot(eye, eye) > 1.01f)
        through = min(through, -along - sqrt(max(1.f - dot(aside, aside), 0.f)));
    if (showWarmth <= 0.f)
    {
        color = ThroughAir(color, up, way, through);
        // Close to the ground it is all about the picture.
        color = lerp(BeforeToneMapping(0.75f * color), color, smoothstep(20000.f, 400000.f, altitude));
    }
    return float4(diving > 0.f ? EdgeAtGlass(color, glass) : color, 1.f);
}
