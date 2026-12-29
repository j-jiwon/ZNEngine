// One hour of the water in the air (Graphics/Effects/ZNWeather). x: how wet it is, 1 when it can hold no more.
// y: what has become a high cloud. z: low clouds over cool seas.
#include "fullscreen.hlsli"
#include "weather.hlsli"

cbuffer cbStep : register(b0)
{
    float2 size;     // of the picture
    float hour;      // since the start
    float padding0;
};

Texture2D before  : register(t0);
Texture2D air     : register(t1);   // see weather_air.hlsli
Texture2D climate : register(t2);   // see season.hlsli
SamplerState sampler0 : register(s0);

// Sharper than between the four next points: after hundreds of hours everything would be blurred.
float4 Sharp(float2 uv)
{
    const float2 at = uv * size, middle = floor(at - 0.5f) + 0.5f, f = at - middle;
    const float2 w0 = f * (-0.5f + f * (1.f - 0.5f * f)), w1 = 1.f + f * f * (-2.5f + 1.5f * f);
    const float2 w2 = f * (0.5f + f * (2.f - 1.5f * f)), w3 = f * f * (-0.5f + 0.5f * f);
    const float2 inner = w1 + w2;
    const float2 a = (middle - 1.f) / size, b = (middle + w2 / inner) / size, c = (middle + 2.f) / size;
    const float4 here = before.SampleLevel(sampler0, b, 0);
    const float4 left = before.SampleLevel(sampler0, float2(a.x, b.y), 0), right = before.SampleLevel(sampler0, float2(c.x, b.y), 0);
    const float4 up = before.SampleLevel(sampler0, float2(b.x, a.y), 0), down = before.SampleLevel(sampler0, float2(b.x, c.y), 0);
    const float4 sum = here * inner.x * inner.y + left * w0.x * inner.y + right * w3.x * inner.y + up * inner.x * w0.y + down * inner.x * w3.y;
    const float all = inner.x * inner.y + (w0.x + w3.x) * inner.y + inner.x * (w0.y + w3.y);
    return clamp(sum / all, min(here, min(min(left, right), min(up, down))), max(here, max(max(left, right), max(up, down))));
}

float4 PS_Main(VS_OUT input) : SV_Target
{
    const float3 here = FromPicture(input.uv);
    // Where this air was an hour ago.
    const float4 wind = air.SampleLevel(sampler0, InHalf(input.uv, false), 0);
    const float3 halfway = normalize(here - 0.5f * kHourInRadii * wind.xyz);
    const float3 from = normalize(here - kHourInRadii * air.SampleLevel(sampler0, InHalf(OnPicture(halfway), false), 0).xyz);
    float4 water = max(Sharp(OnPicture(from)), 0.f);

    const float4 ground = climate.SampleLevel(sampler0, InHalf(input.uv, true), 0);   // land, sea, ice, share of land
    const float sea = (1.f - ground.w) * (1.f - ground.z), warm = lerp(ground.y, ground.x, ground.w);
    const float rising = wind.w;

    // Air that rises gets colder and can hold less. Below, the sea gives water to it.
    const float small = Lumps(here * 36.f + 0.02f * hour) * 0.55f + Lumps(here * 90.f - 0.035f * hour) * 0.45f;
    water.x *= exp(0.006f * clamp(rising, -12.f, 20.f));
    water.x += (lerp(0.50f, 0.74f, sea) - water.x) * lerp(1.f / 90.f, 1.f / 40.f, sea);
    water.x += 0.03f * (small - 0.5f);

    // Warm wet air goes up by itself, in showers.
    const float shower = smoothstep(0.66f, 0.80f, Lumps(here * 28.f + float3(0.f, 0.09f * hour, 0.f)) * 0.5f + Lumps(here * 65.f + float3(0.13f * hour, 0.f, 0.f)) * 0.5f);
    const float showers = shower * smoothstep(20.f, 27.f, warm) * smoothstep(0.55f, 0.85f, water.x) * smoothstep(-3.f, 2.f, rising);
    const float more = max(water.x - 1.f, 0.f);
    water.x = min(water.x, 1.f);
    water.y = min(water.y + 3.5f * more + 0.22f * showers, 1.6f);
    water.y *= exp(-1.f / lerp(4.f, 14.f, smoothstep(0.55f, 0.95f, water.x)));

    // Where warm air sinks over a cool sea there is a lid, and below it flat clouds.
    const float low = sea * smoothstep(0.45f, 0.62f, small + 0.12f) * (1.f - 0.75f * smoothstep(18.f, 26.f, warm));
    water.z += (low - water.z) / 12.f;
    return water;
}
