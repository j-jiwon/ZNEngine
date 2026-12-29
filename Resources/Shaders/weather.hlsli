// Pictures of the whole Earth, shared by those that make the clouds and those that show them.

static const float kHourInRadii = 3600.f / 6371000.f;   // how far a wind of 1 m/s gets in an hour

// Longitude across, latitude down.
float2 OnPicture(float3 up)
{
    return float2(atan2(up.z, up.x) / 6.2831853f + 0.5f, 0.5f - asin(clamp(up.y, -1.f, 1.f)) / 3.14159265f);
}

float3 FromPicture(float2 uv)
{
    const float longitude = (uv.x - 0.5f) * 6.2831853f, latitude = (0.5f - uv.y) * 3.14159265f;
    return float3(cos(latitude) * cos(longitude), sin(latitude), cos(latitude) * sin(longitude));
}

// Two of them above each other in one picture.
float2 InHalf(float2 uv, bool lower)
{
    return float2(uv.x, clamp(0.5f * uv.y, 0.002f, 0.498f) + (lower ? 0.5f : 0.f));
}

uint Mixed(uint x)
{
    x ^= x >> 16;
    x *= 0x7feb352du;
    x ^= x >> 15;
    x *= 0x846ca68bu;
    return x ^ (x >> 16);
}

float Chance(int3 at) { return (Mixed(uint(at.x) + Mixed(uint(at.y) + Mixed(uint(at.z)))) & 0xffffffu) / 16777216.f; }

// Smooth between random numbers at whole places. 0 to 1.
float Lumps(float3 at)
{
    const float3 cell = floor(at), f = at - cell, u = f * f * (3.f - 2.f * f);
    const int3 c = int3(cell);
    const float4 x = lerp(float4(Chance(c), Chance(c + int3(0, 1, 0)), Chance(c + int3(0, 0, 1)), Chance(c + int3(0, 1, 1))),
                          float4(Chance(c + int3(1, 0, 0)), Chance(c + int3(1, 1, 0)), Chance(c + int3(1, 0, 1)), Chance(c + int3(1, 1, 1))), u.x);
    const float2 y = lerp(x.xz, x.yw, u.y);
    return lerp(y.x, y.y, u.z);
}
