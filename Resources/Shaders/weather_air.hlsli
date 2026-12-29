// The air of one hour (Globe/Weather) as a picture: longitude across, latitude down. Upper half: the wind where
// the clouds are, on the axes of the Earth, and how fast it rises. Lower half: near the ground, and the pressure.
#include "fullscreen.hlsli"

struct Cell { float4 clouds, below; };

cbuffer cbAir : register(b0)
{
    float2 squares;    // across and down
    float2 padding0;
};

StructuredBuffer<Cell> cells : register(t1);

float4 Weights(float at)   // of a B-spline
{
    const float back = 1.f - at, a = at * at, b = a * at;
    return float4(back * back * back, 3.f * b - 6.f * a + 4.f, -3.f * b + 3.f * a + 3.f * at + 1.f, b) / 6.f;
}

float4 PS_Main(VS_OUT input) : SV_Target
{
    const bool lower = input.uv.y > 0.5f;
    // The first column is at longitude 0, and the rows start in the south (see WindLines::WindAt).
    const float2 at = float2((input.uv.x - 0.5f) * squares.x + squares.x, (1.f - frac(2.f * input.uv.y)) * (squares.y + 0.5f) - 0.75f);
    const int2 cell = int2(floor(at));
    const float4 across = Weights(at.x - floor(at.x)), down = Weights(at.y - floor(at.y));
    float4 sum = 0.f;
    for (int y = 0; y < 4; ++y)
        for (int x = 0; x < 4; ++x)
        {
            const int column = int(uint(cell.x + x - 1 + int(squares.x)) % uint(squares.x)), row = clamp(cell.y + y - 1, 0, int(squares.y) - 1);
            const Cell one = cells[row * int(squares.x) + column];
            sum += across[x] * down[y] * (lower ? one.below : one.clouds);
        }
    return sum;
}
