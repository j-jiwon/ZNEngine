#pragma once
#include <algorithm>
#include <cstddef>

// How Fly and Land feel (WorldScene::SetFlying): the height of the eye over time. A smooth line goes through the
// points and never above or below two neighbours, so a turn is always at a point. Change the numbers, or add points.
namespace Flight
{
    struct Point { float t, value; };

    // Fly. Seconds, m above where it began: slowly off the ground, up, and a little floating.
    constexpr Point kRise[] = { { 0.0f, 0.0f }, { 0.85f, 0.09f }, { 1.48f, 0.24f }, { 3.25f, 1.42f }, { 4.44f, 1.39f }, { 5.37f, 1.35f } };

    // Land. 0..1 of the way down in time, how much of the height is left: starts at 1, touches the ground at 0.
    // The way up backwards: floats a moment, down, and slowly onto the ground.
    constexpr Point kDescend[] = { { 0.0f, 1.0f }, { 0.2f, 1.05f }, { 0.64f, 0.18f }, { 0.79f, 0.07f }, { 1.0f, 0.0f } };
    // How long that takes: seconds, and more for each m of the way.
    constexpr float kDescendSeconds = 3.5f, kDescendPerMetre = 0.4f, kDescendLongest = 6.0f;

    // After the feet touched the ground. Seconds, m: the knees.
    constexpr Point kTouch[] = { { 0.0f, 0.0f }, { 0.37f, -0.012f }, { 0.95f, 0.0f } };

    template <size_t N>
    constexpr float End(const Point (&points)[N]) { return points[N - 1].t; }

    template <size_t N>
    float At(const Point (&points)[N], float t)
    {
        if (t <= points[0].t)
            return points[0].value;
        if (t >= points[N - 1].t)
            return points[N - 1].value;
        size_t i = 0;
        while (t > points[i + 1].t)
            ++i;
        const auto steep = [&](size_t k) { return (points[k + 1].value - points[k].value) / (points[k + 1].t - points[k].t); };
        // Level at both ends and where it turns, else between the steepness on the two sides.
        const auto slope = [&](size_t k) {
            if (k == 0 || k == N - 1 || steep(k - 1) * steep(k) <= 0.0f)
                return 0.0f;
            return 2.0f * steep(k - 1) * steep(k) / (steep(k - 1) + steep(k));
        };
        const float width = points[i + 1].t - points[i].t, s = (t - points[i].t) / width;
        return points[i].value * (1.0f + 2.0f * s) * (1.0f - s) * (1.0f - s) + points[i + 1].value * s * s * (3.0f - 2.0f * s)
             + width * (slope(i) * s * (1.0f - s) * (1.0f - s) - slope(i + 1) * s * s * (1.0f - s));
    }
}
