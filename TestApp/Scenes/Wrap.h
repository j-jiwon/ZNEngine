#pragma once
#include <ZNFramework.h>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <map>
#include <utility>
#include <vector>

// From a shape to triangles: things without a model are written as the distance to their surface.

struct Surface
{
    std::vector<ZNFramework::ZNVector3> at, normals;
    std::vector<uint32>    triangles;
};

// One point in every cell that the surface passes through, joined to its neighbours. `inside` is the distance
// to the surface, negative within.
template <typename Inside>
Surface Wrap(const ZNFramework::ZNVector3& low, const ZNFramework::ZNVector3& high, float cell, const Inside& inside)
{
    constexpr int kBlock = 4;
    const auto count = [&](float length) { return (static_cast<int>(std::ceil(length / (cell * kBlock))) + 1) * kBlock; };
    const int  nx = count(high.x - low.x), ny = count(high.y - low.y), nz = count(high.z - low.z);
    const auto index = [&](int x, int y, int z) { return (static_cast<size_t>(z) * ny + y) * nx + x; };
    const auto place = [&](float x, float y, float z) { return low + ZNFramework::ZNVector3(x, y, z) * cell; };
    std::vector<float> field(static_cast<size_t>(nx) * ny * nz);
    for (int bz = 0; bz < nz; bz += kBlock)
        for (int by = 0; by < ny; by += kBlock)
            for (int bx = 0; bx < nx; bx += kBlock)
            {
                const float middle = inside(place(bx + 1.5f, by + 1.5f, bz + 1.5f));
                const bool  near_ = std::fabs(middle) < 0.06f;   // else the surface cannot be in this block
                for (int z = bz; z < bz + kBlock; ++z)
                    for (int y = by; y < by + kBlock; ++y)
                        for (int x = bx; x < bx + kBlock; ++x)
                            field[index(x, y, z)] = near_ ? inside(place(static_cast<float>(x), static_cast<float>(y), static_cast<float>(z))) : middle;
            }

    Surface surface;
    std::vector<uint32> points(field.size(), UINT32_MAX);
    for (int z = 0; z + 1 < nz; ++z)
        for (int y = 0; y + 1 < ny; ++y)
            for (int x = 0; x + 1 < nx; ++x)
            {
                float corner[8];
                int   within = 0;
                for (int i = 0; i < 8; ++i)
                    within += (corner[i] = field[index(x + (i & 1), y + (i >> 1 & 1), z + (i >> 2))]) < 0.0f;
                if (within == 0 || within == 8)
                    continue;
                ZNFramework::ZNVector3 sum;
                int       crossings = 0;
                for (int i = 0; i < 8; ++i)
                    for (int axis = 1; axis < 8; axis <<= 1)
                    {
                        const int j = i | axis;
                        if (j == i || (corner[i] < 0.0f) == (corner[j] < 0.0f))
                            continue;
                        const float part = corner[i] / (corner[i] - corner[j]);
                        const auto  to = [&](int bit) { return (i & bit) ? 1.0f : axis == bit ? part : 0.0f; };
                        sum = sum + ZNFramework::ZNVector3(to(1), to(2), to(4));
                        ++crossings;
                    }
                ZNFramework::ZNVector3 at = place(static_cast<float>(x), static_cast<float>(y), static_cast<float>(z)) + sum * (cell / crossings), normal;
                for (int again = 0; again < 2; ++again)   // onto the surface itself
                {
                    constexpr float e = 0.002f;
                    normal = ZNFramework::ZNVector3(inside(at + ZNFramework::ZNVector3(e, 0, 0)) - inside(at - ZNFramework::ZNVector3(e, 0, 0)), inside(at + ZNFramework::ZNVector3(0, e, 0)) - inside(at - ZNFramework::ZNVector3(0, e, 0)),
                                       inside(at + ZNFramework::ZNVector3(0, 0, e)) - inside(at - ZNFramework::ZNVector3(0, 0, e)));
                    normal = normal * (1.0f / (std::max)(normal.Length(), 1e-9f));
                    if (again == 0)
                        at = at - normal * std::clamp(inside(at), -0.5f * cell, 0.5f * cell);
                }
                points[index(x, y, z)] = static_cast<uint32>(surface.at.size());
                surface.at.push_back(at);
                surface.normals.push_back(normal);
            }

    // Four cells meet at every edge that goes from inside to outside.
    const size_t steps[] = { 1, static_cast<size_t>(nx), static_cast<size_t>(nx) * ny };
    for (int z = 1; z + 1 < nz; ++z)
        for (int y = 1; y + 1 < ny; ++y)
            for (int x = 1; x + 1 < nx; ++x)
                for (int axis = 0; axis < 3; ++axis)
                {
                    const size_t here = index(x, y, z);
                    const bool   in = field[here] < 0.0f;
                    if (in == (field[here + steps[axis]] < 0.0f))
                        continue;
                    const size_t u = steps[(axis + 1) % 3], v = steps[(axis + 2) % 3];
                    uint32 a = points[here - u - v], b = points[here - v], c = points[here], d = points[here - u];
                    if ((std::max)((std::max)(a, b), (std::max)(c, d)) == UINT32_MAX)
                        continue;
                    if (!in)
                        std::swap(b, d);
                    surface.triangles.insert(surface.triangles.end(), { a, b, c, a, c, d });
                }
    return surface;
}

// Takes the triangles where `where` is above 0 out of `triangles`, cut exactly along the line where it is 0.
template <typename Where>
std::vector<uint32> CutOut(Surface& surface, std::vector<uint32>& triangles, const Where& where)
{
    std::vector<float> values(surface.at.size());
    for (size_t i = 0; i < values.size(); ++i)
        values[i] = where(surface.at[i]);
    std::map<std::pair<uint32, uint32>, uint32> cuts;
    const auto cut = [&](uint32 a, uint32 b) {
        const auto [found, isNew] = cuts.try_emplace({ (std::min)(a, b), (std::max)(a, b) }, static_cast<uint32>(surface.at.size()));
        if (isNew)
        {
            const float part = values[a] / (values[a] - values[b]);
            const ZNFramework::ZNVector3 normal = surface.normals[a] + (surface.normals[b] - surface.normals[a]) * part;
            surface.at.push_back(surface.at[a] + (surface.at[b] - surface.at[a]) * part);
            surface.normals.push_back(normal * (1.0f / normal.Length()));
        }
        return found->second;
    };
    std::vector<uint32> out, rest;
    for (size_t t = 0; t < triangles.size(); t += 3)
    {
        uint32 c[3] = { triangles[t], triangles[t + 1], triangles[t + 2] };
        int above = 0;
        for (const uint32 i : c)
            above += values[i] > 0.0f;
        if (above == 0 || above == 3)
        {
            (above ? out : rest).insert((above ? out : rest).end(), c, c + 3);
            continue;
        }
        const bool lone = above == 1;   // the corner that is alone on its side comes first
        while ((values[c[0]] > 0.0f) != lone)
            std::rotate(c, c + 1, c + 3);
        const uint32 ab = cut(c[0], c[1]), ac = cut(c[0], c[2]);
        std::vector<uint32>&one = lone ? out : rest, &two = lone ? rest : out;
        one.insert(one.end(), { c[0], ab, ac });
        two.insert(two.end(), { ab, c[1], c[2], ab, c[2], ac });
    }
    triangles = std::move(rest);
    return out;
}
