// Random looking values that are the same every frame.

float Hash(float2 p)
{
    float3 q = frac(p.xyx * 0.1031f);
    q += dot(q, q.yzx + 33.33f);
    return frac((q.x + q.y) * q.z);
}

float2 Hash2(float2 p)
{
    float3 q = frac(p.xyx * float3(0.1031f, 0.1030f, 0.0973f));
    q += dot(q, q.yzx + 33.33f);
    return frac((q.xx + q.yz) * q.zy);
}

// 0..1, one bump per unit.
float Noise(float2 p)
{
    float2 cell = floor(p), f = frac(p);
    f = f * f * (3.f - 2.f * f);
    // Not cell + 1: compilers fold that into the arithmetic of Hash, which then rounds differently than for the same
    // corner seen from the next cell, and a line shows between the two.
    const float2 next = floor(cell + 1.5f);
    return lerp(lerp(Hash(cell), Hash(float2(next.x, cell.y)), f.x),
                lerp(Hash(float2(cell.x, next.y)), Hash(next), f.x), f.y);
}

// Four sizes of noise added up, around 0. `pixel` is the size of a pixel in the same units: what is
// smaller than that is left out, or it would flicker.
float Fbm(float2 p, float pixel)
{
    float sum = 0.f, strength = 0.5f;
    [unroll] for (int i = 0; i < 4; ++i)
    {
        sum += strength * saturate(1.5f - 2.f * pixel) * (Noise(p) - 0.5f);
        p = p * 2.03f + 17.1f;
        pixel *= 2.03f;
        strength *= 0.5f;
    }
    return sum;
}

// Differs between neighbouring pixels as evenly as possible, 0..1 (interleaved gradient noise).
float PixelNoise(float2 pixel)
{
    return frac(52.9829189f * frac(dot(pixel, float2(0.06711056f, 0.00583715f))));
}
