#include "Hero.h"
#include <algorithm>
#include <cfloat>
#include <cmath>
#include <map>

using namespace ZNFramework;

namespace
{
    constexpr float kPi = 3.14159265f, kDegrees = 57.2957795f;
    constexpr float kWalk = 1.6f, kRun = 4.2f;   // m/s
    constexpr float kBodyCell = 0.010f, kHeadCell = 0.0055f;   // m, how fine the surfaces are
    constexpr float kLink = 0.114f;              // m, down the cape: it ends above the knees

    enum { Hips, Spine, Chest, Neck, Head, ThighL, ShinL, FootL, ThighR, ShinR, FootR, ArmL, ForeL, HandL, ArmR, ForeR, HandR };
    constexpr int kParents[] = { -1, Hips, Spine, Chest, Neck, Hips, ThighL, ShinL, Hips, ThighR, ShinR, Chest, ArmL, ForeL, Chest, ArmR, ForeR };

    // As it was grown: legs a little apart, arms away from the body. +z is ahead.
    constexpr float kLegOut = 9.0f, kArmOut = 48.0f;   // degrees
    constexpr float kThigh = 0.450f, kShin = 0.425f, kUpperArm = 0.275f, kForearm = 0.255f;
    const ZNVector3 kHip(0.096f, 0.950f, 0.0f), kShoulder(0.218f, 1.425f, -0.008f);

    float Mix(float a, float b, float t) { return a + (b - a) * t; }
    // The value for standing, walking and running.
    float ByPace(float pace, float stand, float walk, float run) { return pace < 1.0f ? Mix(stand, walk, pace) : Mix(walk, run, pace - 1.0f); }
    float Toward(float rate, float seconds) { return 1.0f - std::exp(-rate * seconds); }
    float Smooth(float t) { t = std::clamp(t, 0.0f, 1.0f); return t * t * (3.0f - 2.0f * t); }
    float Hump(float t) { return 6.75f * t * (1.0f - t) * (1.0f - t); }   // 0, soon 1, and gently back to 0

    // The steps. A stride is both feet, m; a foot is on the ground for a part of it.
    float Stride(float pace) { return ByPace(pace, 1.0f, 1.55f, 3.2f); }
    float OnGround(float pace) { return ByPace(pace, 0.66f, 0.60f, 0.31f); }
    // How far ahead of the body it comes down.
    float Ahead(float pace) { return ByPace(pace, 0.42f, 0.42f, 0.38f) * Stride(pace) * OnGround(pace); }
    float HeelUp(float pace) { return ByPace(pace, 20.0f, 46.0f, 62.0f); }   // degrees, when it leaves
    constexpr float kLeftLands = 0.6f * kPi;   // the phase
    constexpr float kAnkle = 0.0858f, kHeel = -0.07f, kBall = 0.115f;   // m: its height, and what touches the ground before and behind it

    ZNVector3 Along(const ZNVector3& from, float side, float degrees, float length)
    {
        return from + ZNVector3(side * std::sin(degrees / kDegrees), -std::cos(degrees / kDegrees), 0.0f) * length;
    }

    ZNVector3 Grown(int bone)
    {
        const auto limb = [](ZNVector3 top, int side, float out, float length) { top.x *= side; return Along(top, static_cast<float>(side), out, length); };
        switch (bone)
        {
        case Hips:   return ZNVector3(0.0f, 0.97f, 0.0f);
        case Spine:  return ZNVector3(0.0f, 1.05f, 0.0f);
        case Chest:  return ZNVector3(0.0f, 1.19f, -0.005f);
        case Neck:   return ZNVector3(0.0f, 1.455f, -0.012f);
        case Head:   return ZNVector3(0.0f, 1.555f, 0.0f);
        case ThighL: return limb(kHip, -1, kLegOut, 0.0f);
        case ShinL:  return limb(kHip, -1, kLegOut, kThigh);
        case FootL:  return limb(kHip, -1, kLegOut, kThigh + kShin);
        case ThighR: return limb(kHip, 1, kLegOut, 0.0f);
        case ShinR:  return limb(kHip, 1, kLegOut, kThigh);
        case FootR:  return limb(kHip, 1, kLegOut, kThigh + kShin);
        case ArmL:   return limb(kShoulder, -1, kArmOut, 0.0f);
        case ForeL:  return limb(kShoulder, -1, kArmOut, kUpperArm);
        case HandL:  return limb(kShoulder, -1, kArmOut, kUpperArm + kForearm);
        case ArmR:   return limb(kShoulder, 1, kArmOut, 0.0f);
        case ForeR:  return limb(kShoulder, 1, kArmOut, kUpperArm);
        default:     return limb(kShoulder, 1, kArmOut, kUpperArm + kForearm);
        }
    }

    // ---- The shape of the body: muscles and bones as simple shapes that melt into each other -------------

    struct Shape
    {
        int       bone;
        bool      round;       // an ellipsoid at a with the radii b, else a rod from a to b
        ZNVector3 a, b;
        float     from, to;    // radius of the rod at either end
        float     soft;        // m, how far it melts into the others
    };

    float Distance(const Shape& shape, const ZNVector3& p)
    {
        if (shape.round)
        {
            const ZNVector3 q = p - shape.a, r = shape.b;
            const ZNVector3 in(q.x / r.x, q.y / r.y, q.z / r.z), in2(in.x / r.x, in.y / r.y, in.z / r.z);
            const float k0 = in.Length(), k1 = in2.Length();
            return k1 < 1e-4f ? -(std::min)(r.x, (std::min)(r.y, r.z)) : k0 * (k0 - 1.0f) / k1;
        }
        const ZNVector3 way = shape.b - shape.a;
        const float     part = std::clamp(ZNVector3::Dot(p - shape.a, way) / ZNVector3::Dot(way, way), 0.0f, 1.0f);
        return (p - shape.a - way * part).Length() - Mix(shape.from, shape.to, part);
    }

    float Melt(float a, float b, float over)
    {
        const float h = (std::max)(over - std::fabs(a - b), 0.0f) / over;
        return (std::min)(a, b) - 0.25f * h * h * over;
    }

    std::vector<Shape> BodyShapes()
    {
        std::vector<Shape> shapes;
        const auto ball = [&](int bone, ZNVector3 at, ZNVector3 radii, float soft = 0.036f) { shapes.push_back({ bone, true, at, radii, 0.0f, 0.0f, soft }); };
        const auto rod = [&](int bone, ZNVector3 a, ZNVector3 b, float from, float to, float soft = 0.036f) { shapes.push_back({ bone, false, a, b, from, to, soft }); };

        // The body in one line from the wide chest to the narrow waist.
        ball(Hips, ZNVector3(0.0f, 0.965f, 0.000f), ZNVector3(0.130f, 0.100f, 0.098f));
        ball(Spine, ZNVector3(0.0f, 1.095f, 0.006f), ZNVector3(0.118f, 0.150f, 0.090f), 0.080f);
        ball(Chest, ZNVector3(0.0f, 1.225f, 0.000f), ZNVector3(0.142f, 0.150f, 0.102f), 0.080f);
        ball(Chest, ZNVector3(0.0f, 1.345f, -0.006f), ZNVector3(0.182f, 0.135f, 0.118f), 0.080f);
        rod(Neck, ZNVector3(0.0f, 1.430f, -0.022f), ZNVector3(0.0f, 1.640f, 0.004f), 0.100f, 0.092f, 0.060f);

        for (int side = 0; side < 2; ++side)
        {
            const float x = side == 0 ? -1.0f : 1.0f;
            const int   thigh = side == 0 ? ThighL : ThighR, arm = side == 0 ? ArmL : ArmR;
            const auto  at = [&](float ax, float y, float z) { return ZNVector3(ax * x, y, z); };

            ball(Hips, at(0.062f, 0.935f, -0.046f), ZNVector3(0.076f, 0.082f, 0.070f));
            ball(Chest, at(0.086f, 1.368f, 0.058f), ZNVector3(0.100f, 0.068f, 0.062f), 0.018f);    // chest
            ball(Chest, at(0.124f, 1.290f, -0.030f), ZNVector3(0.074f, 0.140f, 0.074f), 0.060f);   // back
            ball(Chest, at(0.080f, 1.390f, -0.070f), ZNVector3(0.076f, 0.078f, 0.040f), 0.050f);   // shoulder blade
            rod(Chest, at(0.030f, 1.530f, -0.030f), at(0.180f, 1.450f, -0.014f), 0.064f, 0.058f, 0.060f);
            for (int row = 0; row < 3; ++row)
                ball(Spine, at(0.034f, 1.075f + 0.062f * row, 0.072f + 0.004f * row), ZNVector3(0.036f, 0.032f, 0.026f), 0.016f);   // belly

            const ZNVector3 hip = Grown(thigh), knee = Grown(thigh + 1), ankle = Grown(thigh + 2);
            const auto leg = [&](const ZNVector3& a, const ZNVector3& b, float part, float sideways, float ahead) { return a + (b - a) * part + ZNVector3(sideways * x, 0.0f, ahead); };
            rod(thigh, hip, leg(hip, knee, 0.40f, 0.006f, 0.012f), 0.096f, 0.092f);
            rod(thigh, leg(hip, knee, 0.40f, 0.006f, 0.012f), knee, 0.092f, 0.060f);
            rod(thigh, leg(hip, knee, 0.45f, 0.020f, 0.034f), leg(hip, knee, 0.78f, 0.012f, 0.022f), 0.064f, 0.050f);   // over the knee
            ball(thigh + 1, knee + ZNVector3(0.0f, -0.004f, 0.024f), ZNVector3(0.042f, 0.046f, 0.042f), 0.024f);
            rod(thigh + 1, knee + ZNVector3(0.0f, 0.0f, 0.006f), ankle, 0.056f, 0.046f);
            rod(thigh + 1, leg(knee, ankle, 0.16f, 0.008f, -0.022f), leg(knee, ankle, 0.46f, 0.006f, -0.026f), 0.062f, 0.050f);   // calf
            // A paw: high, short and wide, with four round toes.
            const ZNVector3 ground(ankle.x, 0.0f, 0.0f);
            rod(thigh + 2, ground + ZNVector3(0.0f, 0.054f, -0.030f), ground + ZNVector3(0.004f * x, 0.056f, 0.068f), 0.052f, 0.066f, 0.024f);
            ball(thigh + 2, ground + ZNVector3(0.0f, 0.082f, 0.030f), ZNVector3(0.054f, 0.046f, 0.070f), 0.030f);
            for (int toe = 0; toe < 4; ++toe)
            {
                const float across = -0.060f + 0.040f * toe;
                ball(thigh + 2, ground + ZNVector3(across, 0.038f, 0.132f - 3.6f * across * across), ZNVector3(0.025f, 0.038f, 0.040f), 0.010f);
            }

            const ZNVector3 shoulder = Grown(arm), elbow = Grown(arm + 1), wrist = Grown(arm + 2);
            const ZNVector3 down = (wrist - shoulder) * (1.0f / (wrist - shoulder).Length()), out(-down.y * x, down.x * x, 0.0f), ahead(0.0f, 0.0f, 1.0f);
            const auto on = [&](const ZNVector3& from, float along, float outwards, float forward) { return from + down * along + out * outwards + ahead * forward; };
            ball(arm, on(shoulder, 0.018f, 0.010f, 0.0f), ZNVector3(0.088f, 0.088f, 0.084f));
            rod(arm, shoulder, elbow, 0.064f, 0.050f);
            rod(arm, on(shoulder, 0.120f, -0.006f, 0.018f), on(shoulder, 0.200f, -0.004f, 0.016f), 0.057f, 0.052f, 0.030f);    // biceps
            rod(arm, on(shoulder, 0.090f, 0.006f, -0.020f), on(shoulder, 0.190f, 0.004f, -0.016f), 0.054f, 0.048f, 0.030f);
            rod(arm + 1, elbow, on(elbow, 0.080f, 0.004f, 0.004f), 0.050f, 0.066f);
            rod(arm + 1, on(elbow, 0.080f, 0.004f, 0.004f), wrist, 0.066f, 0.046f);
            rod(arm + 1, on(elbow, 0.140f, 0.0f, 0.0f), on(elbow, 0.225f, 0.0f, 0.0f), 0.063f, 0.058f, 0.012f);                // wristband
            // A big paw of a hand, the fingers loosely closed.
            ball(arm + 2, on(wrist, 0.052f, 0.004f, 0.0f), ZNVector3(0.050f, 0.056f, 0.060f), 0.030f);
            for (int finger = 0; finger < 4; ++finger)
            {
                const float across = 0.057f - 0.038f * finger, less = 0.10f * across * across / 0.0032f * 0.10f;
                const ZNVector3 knuckle = on(wrist, 0.094f - less, 0.014f, across), middle = on(wrist, 0.128f - less, -0.014f, across), tip = on(wrist, 0.104f - less, -0.044f, across);
                rod(arm + 2, knuckle, middle, 0.0225f, 0.0215f, 0.008f);
                rod(arm + 2, middle, tip, 0.0215f, 0.019f, 0.008f);
            }
            rod(arm + 2, on(wrist, 0.026f, -0.010f, 0.050f), on(wrist, 0.078f, -0.040f, 0.064f), 0.025f, 0.021f, 0.012f);     // thumb
        }
        return shapes;
    }

    // Looks along +z. Ears apart, whose insides are carved out.
    std::vector<Shape> HeadShapes()
    {
        std::vector<Shape> shapes;
        const auto ball = [&](ZNVector3 at, ZNVector3 radii, float soft = 0.022f) { shapes.push_back({ Head, true, at, radii, 0.0f, 0.0f, soft }); };
        const auto rod = [&](ZNVector3 a, ZNVector3 b, float from, float to, float soft = 0.022f) { shapes.push_back({ Head, false, a, b, from, to, soft }); };
        ball(ZNVector3(0.0f, 1.706f, -0.014f), ZNVector3(0.116f, 0.096f, 0.114f));
        rod(ZNVector3(0.0f, 1.726f, 0.066f), ZNVector3(0.0f, 1.690f, 0.142f), 0.040f, 0.030f);    // bridge of the nose
        for (const float x : { -1.0f, 1.0f })
        {
            const auto at = [&](float ax, float y, float z) { return ZNVector3(ax * x, y, z); };
            ball(at(0.074f, 1.668f, 0.034f), ZNVector3(0.058f, 0.058f, 0.056f));                  // cheek
            // The ruff: a broad collar of fur around the face, in soft tips.
            rod(at(0.082f, 1.706f, -0.014f), at(0.146f, 1.676f, -0.040f), 0.050f, 0.008f, 0.030f);
            rod(at(0.080f, 1.676f, -0.008f), at(0.146f, 1.626f, -0.030f), 0.050f, 0.008f, 0.026f);
            rod(at(0.068f, 1.650f, 0.000f), at(0.120f, 1.584f, -0.018f), 0.048f, 0.008f, 0.026f);
            rod(at(0.044f, 1.638f, 0.010f), at(0.076f, 1.562f, 0.000f), 0.044f, 0.008f, 0.026f);
            rod(at(0.020f, 1.744f, 0.080f), at(0.070f, 1.757f, 0.050f), 0.019f, 0.012f, 0.034f);  // brow
            ball(at(0.033f, 1.646f, 0.122f), ZNVector3(0.044f, 0.034f, 0.046f), 0.012f);          // muzzle
        }
        ball(ZNVector3(0.0f, 1.690f, 0.166f), ZNVector3(0.027f, 0.017f, 0.015f), 0.008f);         // nose
        ball(ZNVector3(0.0f, 1.610f, 0.102f), ZNVector3(0.040f, 0.026f, 0.040f), 0.014f);         // chin
        return shapes;
    }

    // Seen from the middle of an ear, which leans outwards: x to the outside, y to its tip, z ahead.
    ZNVector3 OnEar(const ZNVector3& p)
    {
        const ZNVector3 q = ZNVector3(std::fabs(p.x), p.y, p.z) - ZNVector3(0.086f, 1.789f, -0.024f);
        constexpr float s = 0.4695f, c = 0.8829f;   // 28 degrees
        return ZNVector3(c * q.x - s * q.y, s * q.x + c * q.y, q.z);
    }
    float EarDistance(const ZNVector3& p) { return Distance({ Head, true, ZNVector3(), ZNVector3(0.037f, 0.041f, 0.018f), 0.0f, 0.0f, 0.0f }, OnEar(p)); }

    float HeadDistance(const std::vector<Shape>& shapes, const ZNVector3& p)
    {
        float all = FLT_MAX;
        for (const Shape& shape : shapes)
            all = all == FLT_MAX ? Distance(shape, p) : Melt(all, Distance(shape, p), shape.soft);
        const float hollow = Distance({ Head, true, ZNVector3(0.0f, 0.005f, 0.018f), ZNVector3(0.024f, 0.028f, 0.015f), 0.0f, 0.0f, 0.0f }, OnEar(p));
        return (std::max)(Melt(all, EarDistance(p), 0.016f), -hollow);
    }

    // ---- From a shape to triangles -----------------------------------------------------------------------

    struct Surface
    {
        std::vector<ZNVector3> at, normals;
        std::vector<uint32>    triangles;
    };

    // One point in every cell that the surface passes through, joined to its neighbours. `inside` is the distance
    // to the surface, negative within.
    template <typename Inside>
    Surface Wrap(const ZNVector3& low, const ZNVector3& high, float cell, const Inside& inside)
    {
        constexpr int kBlock = 4;
        const auto count = [&](float length) { return (static_cast<int>(std::ceil(length / (cell * kBlock))) + 1) * kBlock; };
        const int  nx = count(high.x - low.x), ny = count(high.y - low.y), nz = count(high.z - low.z);
        const auto index = [&](int x, int y, int z) { return (static_cast<size_t>(z) * ny + y) * nx + x; };
        const auto place = [&](float x, float y, float z) { return low + ZNVector3(x, y, z) * cell; };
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
                    ZNVector3 sum;
                    int       crossings = 0;
                    for (int i = 0; i < 8; ++i)
                        for (int axis = 1; axis < 8; axis <<= 1)
                        {
                            const int j = i | axis;
                            if (j == i || (corner[i] < 0.0f) == (corner[j] < 0.0f))
                                continue;
                            const float part = corner[i] / (corner[i] - corner[j]);
                            const auto  to = [&](int bit) { return (i & bit) ? 1.0f : axis == bit ? part : 0.0f; };
                            sum = sum + ZNVector3(to(1), to(2), to(4));
                            ++crossings;
                        }
                    ZNVector3 at = place(static_cast<float>(x), static_cast<float>(y), static_cast<float>(z)) + sum * (cell / crossings), normal;
                    for (int again = 0; again < 2; ++again)   // onto the surface itself
                    {
                        constexpr float e = 0.002f;
                        normal = ZNVector3(inside(at + ZNVector3(e, 0, 0)) - inside(at - ZNVector3(e, 0, 0)), inside(at + ZNVector3(0, e, 0)) - inside(at - ZNVector3(0, e, 0)),
                                           inside(at + ZNVector3(0, 0, e)) - inside(at - ZNVector3(0, 0, e)));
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
                const ZNVector3 normal = surface.normals[a] + (surface.normals[b] - surface.normals[a]) * part;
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

    // ---- Fur and suit ------------------------------------------------------------------------------------
    // Each says where one color is: above 0 inside, in meters from its edge.

    float Oval(float x, float y, float rx, float ry)
    {
        return (1.0f - std::sqrt(x * x / (rx * rx) + y * y / (ry * ry))) * (std::min)(rx, ry);
    }

    // Bands every `apart`, each a little different. Below 0 between them.
    float Bands(float along, float apart, float half)
    {
        const float place = along / apart, number = std::floor(place);
        return half * (1.0f + 0.30f * std::sin(number * 2.4f)) - std::fabs(place - number - 0.5f) * apart;
    }

    struct Limb { float along, off, around; };   // from the top, from the middle, 0 at the outside

    Limb OnArm(const ZNVector3& p)
    {
        const ZNVector3 q = ZNVector3(std::fabs(p.x), p.y, p.z) - kShoulder, way = Along(ZNVector3(), 1.0f, kArmOut, 1.0f);
        const float along = ZNVector3::Dot(q, way), out = ZNVector3::Dot(q, ZNVector3(-way.y, way.x, 0.0f));
        return { along, std::sqrt(out * out + q.z * q.z), std::atan2(q.z, out) };
    }

    float Bare(const ZNVector3& p)   // arms, neck and the legs below the suit
    {
        const Limb arm = OnArm(p);
        const float sleeve = (std::min)(arm.along - 0.060f, 0.115f - arm.off);
        return (std::max)((std::max)(sleeve, 0.735f + 0.10f * p.z - p.y), (std::min)(p.y - 1.475f, 0.125f - std::fabs(p.x)));
    }

    float Gold(const ZNVector3& p)
    {
        const Limb  arm = OnArm(p);
        const float band = (std::min)(0.042f - std::fabs(arm.along - 0.458f), 0.115f - arm.off);
        const float x = std::fabs(p.x);
        const float belt = (p.z > 0.0f ? (std::max)(0.021f, (std::min)(0.040f, 0.072f - x)) : 0.021f) - std::fabs(p.y - 1.018f);
        const float onBody = arm.along > 0.30f && arm.off < 0.115f ? -1.0f : belt;
        // Three marks of a claw across the chest.
        const float dx = p.x + 0.01f, dy = p.y - 1.335f, down = 0.88f * dy + 0.47f * dx, across = 0.88f * dx - 0.47f * dy;
        const float which = std::clamp(std::round(across / 0.052f), -1.0f, 1.0f);
        const float mark = (std::min)(0.017f * (1.0f - std::pow(std::fabs(down - 0.012f * which) / (0.098f - 0.018f * std::fabs(which)), 2.0f))
                                      - std::fabs(across - 0.052f * which - 1.1f * down * down), p.z);
        const float clasp = p.z > 0.0f ? Oval(x - 0.132f, p.y - 1.452f, 0.030f, 0.030f) : -1.0f;
        return (std::max)((std::max)(band, onBody), (std::max)(mark, clasp));
    }

    float BodyStripes(const ZNVector3& p)
    {
        const Limb arm = OnArm(p);
        float stripe = -1.0f;
        if (arm.off < 0.115f && arm.along > 0.0f)
            stripe = Bands(arm.along + 0.022f * std::cos(2.0f * arm.around) + 0.006f * std::sin(5.0f * arm.around), 0.108f, 0.016f * (0.45f + 0.85f * std::cos(0.62f * arm.around)));
        else if (p.y < 0.80f)
        {
            const float middle = kHip.x + (kHip.y - p.y) * std::tan(kLegOut / kDegrees);
            const float around = std::atan2(p.z, std::fabs(p.x) - middle);   // tapers to the inside
            stripe = (std::min)(Bands(p.y + 0.024f * std::cos(2.0f * around) + 0.006f * std::sin(5.0f * around), 0.122f, 0.019f * (0.40f + 0.90f * std::cos(0.62f * around))), p.y - 0.12f);
        }
        return (std::min)(stripe, Bare(p));
    }

    float Paws(const ZNVector3& p)   // light toes, the fingers, and the throat
    {
        const float throat = (std::min)(p.y - 1.480f, p.z - 0.050f - 0.5f * std::fabs(p.x));
        return (std::max)(throat, (std::max)((std::min)(0.105f - p.y, p.z - 0.072f - 0.4f * p.y), (std::min)(OnArm(p).along - 0.612f, 0.13f - OnArm(p).off)));
    }

    // Slanted ovals, higher at the outside.
    float Eye(const ZNVector3& p, float larger)
    {
        const float x = std::fabs(p.x) - 0.053f, y = p.y - 1.714f;
        return p.z > 0.03f ? Oval(0.92f * x + 0.39f * y, 0.92f * y - 0.39f * x, 0.024f + larger, 0.0115f + larger) : -1.0f;
    }

    float Pupil(const ZNVector3& p) { return p.z > 0.03f ? Oval(std::fabs(p.x) - 0.049f, p.y - 1.714f, 0.0065f, 0.012f) : -1.0f; }
    float Nose(const ZNVector3& p) { return (std::min)(Oval(p.x, p.y - 1.691f, 0.029f, 0.019f), p.z - 0.152f); }

    float EarSpot(const ZNVector3& p, float rx, float ry) { const ZNVector3 q = OnEar(p); return Oval(q.x, q.y - 0.005f, rx, ry); }
    float OfEar(const ZNVector3& p) { return 0.004f - EarDistance(p); }   // above 0 on an ear

    float HeadStripes(const ZNVector3& p)
    {
        const float x = std::fabs(p.x);
        float dark = (std::max)(Eye(p, 0.0065f), -1.0f);
        // The tear line from the eye down to the muzzle, and the mouth.
        if (p.z > 0.06f)
        {
            dark = (std::max)(dark, (std::min)(0.0055f - std::fabs(x - 0.036f - 0.25f * (p.y - 1.694f)), 0.018f - std::fabs(p.y - 1.694f)));
            dark = (std::max)(dark, (std::min)(0.0045f - x, 0.022f - std::fabs(p.y - 1.655f)));
            dark = (std::max)(dark, (std::min)(0.0045f - std::fabs(p.y - 1.629f - 4.5f * (x - 0.026f) * (x - 0.026f)), 0.068f - x));
        }
        // Over the head from the brow to the neck, pointed at the sides.
        const float over = std::atan2(p.z + 0.012f, p.y - 1.700f);   // 0 on top, more to the front
        if (over < 0.95f)
            dark = (std::max)(dark, Bands(0.112f * over + 0.35f * x, 0.064f, 0.0120f * (1.15f - x / 0.085f)));
        if (p.z > 0.05f && p.y > 1.735f)
            dark = (std::max)(dark, 0.006f - x);
        // The cheeks and the ruff.
        if (p.z < 0.075f)
            dark = (std::max)(dark, (std::min)(Bands(p.y + 0.45f * p.z - 0.25f * x, 0.046f, 0.0110f * (std::min)(1.0f, (x - 0.070f) / 0.025f)), 1.752f - p.y));
        // The back of the ears, but for one light spot, and their rims.
        const float behind = -0.004f - OnEar(p).z;
        const float ear = (std::max)((std::min)(behind, -EarSpot(p, 0.014f, 0.013f)), -EarSpot(p, 0.029f, 0.033f));
        return (std::max)((std::min)(dark, -OfEar(p)), (std::min)(ear, OfEar(p)));
    }

    float HeadLight(const ZNVector3& p)
    {
        const float x = std::fabs(p.x);
        const float muzzle = (std::min)(1.680f - 0.10f * x - p.y, p.z - 0.070f);
        const float jaw = (std::min)(1.640f + 0.20f * x - p.y, p.z + 0.042f);
        const float brow = p.z > 0.03f ? Oval(x - 0.052f, p.y - 1.742f, 0.026f, 0.012f) : -1.0f;
        const float ear = (std::min)(EarSpot(p, 0.029f, 0.033f), OfEar(p));   // inside, and the spot behind
        return (std::max)((std::max)(muzzle, jaw), (std::max)(brow, ear));
    }

    // The upper edge of the cape: from one shoulder behind the neck to the other. u from -1 to 1.
    ZNVector3 CapeEdge(float u)
    {
        const float around = 1.70f * u;
        return ZNVector3(0.200f * std::sin(around), 1.520f - 0.026f * u * u, -0.018f - 0.130f * std::cos(around));
    }
    constexpr int kFiner = 5;   // it is drawn with this many pieces between two of its points
}

// ---- Turns ----------------------------------------------------------------------------------------------

Hero::Turn Hero::Pitch(float degrees)
{
    const float s = std::sin(degrees / kDegrees), c = std::cos(degrees / kDegrees);
    return { { { 1, 0, 0 }, { 0, c, s }, { 0, -s, c } } };
}

Hero::Turn Hero::Yaw(float degrees)
{
    const float s = std::sin(degrees / kDegrees), c = std::cos(degrees / kDegrees);
    return { { { c, 0, s }, { 0, 1, 0 }, { -s, 0, c } } };
}

Hero::Turn Hero::Roll(float degrees)
{
    const float s = std::sin(degrees / kDegrees), c = std::cos(degrees / kDegrees);
    return { { { c, -s, 0 }, { s, c, 0 }, { 0, 0, 1 } } };
}

Hero::Turn Hero::Then(const Turn& a, const Turn& b)
{
    Turn out;
    for (int i = 0; i < 3; ++i)
        for (int j = 0; j < 3; ++j)
            out.m[i][j] = a.m[i][0] * b.m[0][j] + a.m[i][1] * b.m[1][j] + a.m[i][2] * b.m[2][j];
    return out;
}

ZNVector3 Hero::Apply(const Turn& t, const ZNVector3& v)
{
    return ZNVector3(t.m[0][0] * v.x + t.m[0][1] * v.y + t.m[0][2] * v.z, t.m[1][0] * v.x + t.m[1][1] * v.y + t.m[1][2] * v.z,
                     t.m[2][0] * v.x + t.m[2][1] * v.y + t.m[2][2] * v.z);
}

ZNVector3 Hero::ToWorld(const ZNVector3& local) const { return feet + Apply(Yaw(heading * kDegrees), local); }
ZNVector3 Hero::ToLocal(const ZNVector3& world) const { return Apply(Yaw(-heading * kDegrees), world - feet); }

// ---- Building -------------------------------------------------------------------------------------------

void Hero::Build(ZNScene& scene, const Looks& looks)
{
    root = new ZNGameObject();
    root->SetName("Hero");
    scene.AddGameObject(root);
    const auto show = [&](Part& part, ZNMaterial* look, const std::vector<uint32>& indices, const char* name) {
        part.mesh.reset(Platform::CreateMesh());
        part.mesh->Init(part.vertices, indices);
        part.object = new ZNGameObject();
        part.object->SetName(name);
        part.object->SetMesh(part.mesh.get());
        part.object->SetMaterial(look);
        root->AddChild(part.object);
        scene.AddGameObject(part.object);
    };

    const std::vector<Shape> shapes = BodyShapes();
    const auto body = [&](const ZNVector3& p) {
        float all = FLT_MAX;
        for (const Shape& shape : shapes)
            all = all == FLT_MAX ? Distance(shape, p) : Melt(all, Distance(shape, p), shape.soft);
        return (std::max)(all, 0.002f - p.y);   // flat soles
    };
    Surface surface = Wrap(ZNVector3(-0.86f, -0.03f, -0.28f), ZNVector3(0.86f, 1.74f, 0.26f), kBodyCell, body);

    std::vector<uint32> rest = surface.triangles;
    std::vector<std::pair<ZNMaterial*, std::vector<uint32>>> colored;
    colored.push_back({ looks.gold, CutOut(surface, rest, Gold) });
    colored.push_back({ looks.suit, CutOut(surface, rest, [](const ZNVector3& p) { return -Bare(p); }) });
    colored.push_back({ looks.stripe, CutOut(surface, rest, BodyStripes) });
    colored.push_back({ looks.light, CutOut(surface, rest, Paws) });
    colored.push_back({ looks.fur, std::move(rest) });

    // The nearest bone moves a point, near a joint together with the bones that it is joined to.
    std::vector<Skin> skins(surface.at.size());
    for (size_t i = 0; i < skins.size(); ++i)
    {
        Skin& skin = skins[i];
        skin.at = surface.at[i];
        skin.normal = surface.normals[i];
        float near_[kBones];
        std::fill(std::begin(near_), std::end(near_), FLT_MAX);
        for (const Shape& shape : shapes)
            near_[shape.bone] = (std::min)(near_[shape.bone], Distance(shape, skin.at));
        const int nearest = static_cast<int>(std::min_element(std::begin(near_), std::end(near_)) - std::begin(near_));
        std::vector<std::pair<float, int>> pulls;
        for (int bone = 0; bone < kBones; ++bone)
            if (bone == nearest || kParents[bone] == nearest || kParents[nearest] == bone)
                pulls.push_back({ -std::exp((near_[nearest] - near_[bone]) / 0.013f), bone });
        std::sort(pulls.begin(), pulls.end());
        float sum = 0.0f;
        for (size_t k = 0; k < (std::min<size_t>)(3, pulls.size()); ++k)
            sum -= pulls[k].first;
        for (size_t k = 0; k < 3; ++k)
        {
            skin.bones[k] = k < pulls.size() ? pulls[k].second : 0;
            skin.weights[k] = k < pulls.size() ? -pulls[k].first / sum : 0.0f;
        }
    }

    std::vector<std::vector<uint32>> partIndices;
    const auto addPart = [&](const std::vector<Skin>& all, const std::vector<uint32>& triangles, ZNMaterial* look, const char* name) {
        Part& part = parts.emplace_back();
        std::vector<uint32> indices, places(all.size(), UINT32_MAX);
        for (const uint32 i : triangles)
        {
            if (places[i] == UINT32_MAX)
            {
                places[i] = static_cast<uint32>(part.skin.size());
                part.skin.push_back(all[i]);
                part.vertices.push_back(Vertex(all[i].at, ZNVector4(1, 1, 1, 1), ZNVector2(0, 0), all[i].normal));
            }
            indices.push_back(places[i]);
        }
        show(part, look, indices, name);
        partIndices.push_back(std::move(indices));
    };
    for (const auto& [look, triangles] : colored)
        addPart(skins, triangles, look, "Hero");

    // The head moves as one piece.
    const std::vector<Shape> headShapes = HeadShapes();
    Surface face = Wrap(ZNVector3(-0.19f, 1.53f, -0.16f), ZNVector3(0.19f, 1.87f, 0.21f), kHeadCell, [&](const ZNVector3& p) { return HeadDistance(headShapes, p); });
    std::vector<uint32> restOfFace = face.triangles;
    std::vector<std::pair<ZNMaterial*, std::vector<uint32>>> faceColors;
    faceColors.push_back({ looks.nose, CutOut(face, restOfFace, Nose) });
    faceColors.push_back({ looks.stripe, CutOut(face, restOfFace, Pupil) });
    faceColors.push_back({ looks.eye, CutOut(face, restOfFace, [](const ZNVector3& p) { return Eye(p, 0.0f); }) });
    faceColors.push_back({ looks.stripe, CutOut(face, restOfFace, HeadStripes) });
    faceColors.push_back({ looks.light, CutOut(face, restOfFace, HeadLight) });
    faceColors.push_back({ looks.fur, std::move(restOfFace) });
    const ZNVector3 neck(0.0f, 1.600f, -0.010f);
    std::vector<Skin> faceSkin(face.at.size());
    for (size_t i = 0; i < faceSkin.size(); ++i)
    {
        faceSkin[i].at = neck + (face.at[i] - neck) * 1.14f + ZNVector3(0.0f, -0.024f, 0.014f);   // a tiger has a big head
        faceSkin[i].normal = face.normals[i];
        faceSkin[i].bones[0] = Head;
    }
    for (const auto& [look, triangles] : faceColors)
        addPart(faceSkin, triangles, look, "Head");

    // The collar of the cape: folds around the neck.
    const auto folds = [](const ZNVector3& p) {
        const ZNVector3 q = p - ZNVector3(0.0f, 1.506f + 0.22f * -p.z, -0.008f);
        const float around = std::atan2(q.x, q.z), out = std::sqrt(q.x * q.x + q.z * q.z * 1.1f) - 0.122f;
        const float thick = 0.030f + 0.004f * std::sin(3.0f * around + 1.0f);
        const float upper = std::sqrt(out * out + (q.y - 0.020f) * (q.y - 0.020f)) - 0.8f * thick;
        const float lower = std::sqrt((out - 0.014f) * (out - 0.014f) + (q.y + 0.014f) * (q.y + 0.014f)) - thick;
        return Melt(upper, lower, 0.010f);
    };
    const Surface loop = Wrap(ZNVector3(-0.21f, 1.38f, -0.21f), ZNVector3(0.21f, 1.63f, 0.21f), kBodyCell, folds);
    std::vector<Skin> loopSkin(loop.at.size());
    for (size_t i = 0; i < loopSkin.size(); ++i)
    {
        loopSkin[i].at = loop.at[i];
        loopSkin[i].normal = loop.normals[i];
        loopSkin[i].bones[0] = Chest;
        loopSkin[i].bones[1] = Neck;
        loopSkin[i].weights[0] = 0.7f;
        loopSkin[i].weights[1] = 0.3f;
    }
    addPart(loopSkin, loop.triangles, looks.cape, "Cape");

    // Both sides of the cape.
    constexpr uint32 kWide = kFiner * (kAcross - 1) + 1, kLong = kFiner * (kDown - 1) + 1;
    std::vector<uint32> capeIndices, ringIndices[2];
    for (uint32 side = 0; side < 2; ++side)
        for (uint32 i = 0; i + 1 < kLong; ++i)
            for (uint32 k = 0; k + 1 < kWide; ++k)
            {
                const uint32 a = side * kWide * kLong + kWide * i + k, b = a + 1, c = a + kWide, d = c + 1;
                if (side == 0) capeIndices.insert(capeIndices.end(), { a, b, c, b, d, c });
                else           capeIndices.insert(capeIndices.end(), { a, c, b, b, c, d });
            }
    const Vertex blank(ZNVector3(), ZNVector4(1, 1, 1, 1), ZNVector2(0, 0), ZNVector3(0, 0, 1));
    cape.vertices.assign(2 * kWide * kLong, blank);
    show(cape, looks.cape, capeIndices, "Cape");

    for (uint32 i = 0; i + 1 < kRings; ++i)   // dark rings, and a dark tip
        for (uint32 k = 0; k < kAround; ++k)
        {
            const uint32 a = kAround * i + k, b = kAround * i + (k + 1) % kAround, c = a + kAround, d = b + kAround;
            std::vector<uint32>& own = ringIndices[i % 5 >= 3 || i + 6 > kRings];
            own.insert(own.end(), { a, c, b, b, c, d });
        }
    for (int i = 0; i < 2; ++i)
    {
        tail[i].vertices.assign(kRings * kAround, blank);
        show(tail[i], i ? looks.stripe : looks.fur, ringIndices[i], "Tail");
    }
    std::vector<uint32> all;
    const auto append = [&](const Part& part, const std::vector<uint32>& own) {
        for (const uint32 i : own)
            all.push_back(static_cast<uint32>(everything.size()) + i);
        everything.insert(everything.end(), part.vertices.begin(), part.vertices.end());
    };
    for (size_t i = 0; i < parts.size(); ++i)
        append(parts[i], partIndices[i]);
    append(cape, capeIndices);
    for (int i = 0; i < 2; ++i)
        append(tail[i], ringIndices[i]);
    for (Echo& echo : echoes)
    {
        echo.mesh.reset(Platform::CreateMesh());
        echo.mesh->Init(everything, all);
    }
    way = ZNVector3(0.0f, 0.0f, 1.0f);
    PlaceFeet();
    Pose();
    Bend();
}

void Hero::SetVisible(bool visible)
{
    for (Part& part : parts)
        part.object->SetVisible(visible);
    cape.object->SetVisible(visible);
    for (Part& part : tail)
        part.object->SetVisible(visible);
}

// ---- Moving ---------------------------------------------------------------------------------------------

void Hero::Update(const ZNVector3& newFeet, const ZNVector3& newVelocity, bool onGround, float seconds, float perSecond)
{
    const float speed = std::sqrt(newVelocity.x * newVelocity.x + newVelocity.z * newVelocity.z);
    float turned = 0.0f;
    if (speed > 0.2f && seconds > 0.0f)
    {
        turned = std::remainder(std::atan2(newVelocity.x, newVelocity.z) - heading, 2.0f * kPi) * Toward(10.0f, seconds);
        heading += turned;
        leaning += (std::clamp(turned / seconds * speed * 1.2f, -16.0f, 16.0f) - leaning) * Toward(6.0f, seconds);
    }
    else
        leaning *= 1.0f - Toward(6.0f, seconds);

    if (speed > 0.2f)
        way = ZNVector3(newVelocity.x / speed, 0.0f, newVelocity.z / speed);
    if (seconds > 0.0f)
        pushing += (std::clamp(0.45f * (speed - lastSpeed) / seconds, -7.0f, 9.0f) * (1.0f - air) - pushing) * Toward(7.0f, seconds);
    lastSpeed = speed;

    const float wanted = speed < kWalk ? speed / kWalk : (std::min)(2.0f, 1.0f + (speed - kWalk) / (kRun - kWalk));
    pace += (wanted - pace) * Toward(9.0f, seconds);
    if (onGround && !wasOnGround && air > 0.5f && falling > 2.0f)
    {
        landed = std::clamp(falling / 4.0f, 0.4f, 1.0f);
        Say(DrawingMarks::Sound::Bam, 0.0f);
    }
    if (wasOnGround && !onGround && newVelocity.y > 1.0f)
        Say(DrawingMarks::Sound::Roar, 0.0f);
    wasOnGround = onGround;
    if (!onGround)
        falling = -newVelocity.y;
    else if (air < 0.4f)
        falling = 0.0f;
    air += ((onGround ? 0.0f : 1.0f) - air) * Toward(onGround ? 22.0f : 14.0f, seconds);
    rising += ((newVelocity.y > 0.6f ? 1.0f : 0.0f) - rising) * Toward(9.0f, seconds);
    landed = (std::max)(0.0f, landed - seconds * (pace > 0.5f ? 4.0f : 1.3f));
    giving += (landed - giving) * Toward(24.0f, seconds);
    const ZNVector3 step = newFeet - feet;
    const float moved = std::sqrt(step.x * step.x + step.z * step.z), before = phase;
    feet = newFeet;
    velocity = newVelocity;
    if (seconds > 0.0f || moved > 1.0f)
        Step(seconds, moved);
    clock += seconds;

    // A foot comes down when its leg has swung all the way ahead.
    const auto passed = [&](float at) { return before <= phase ? before < at && at <= phase : at > before || at <= phase; };
    if (onGround && air < 0.3f && speed > 0.6f && before != phase)
        for (const float side : { -1.0f, 1.0f })
            if (passed(side < 0.0f ? 0.6f * kPi : 1.6f * kPi))
                Say(pace > 1.4f ? DrawingMarks::Sound::Thud : DrawingMarks::Sound::Tap, side);
    std::erase_if(words, [&](DrawingMarks::Word& word) { return (word.age += seconds) > word.lasts; });
    root->GetTransform().position = feet;
    root->GetTransform().rotation.y = heading * kDegrees;
    held += seconds;
    if (perSecond <= 0.0f || held >= 1.0f / perSecond || !started)
    {
        Pose();
        Bend();
        MoveTail(held);
        MoveCape(held);   // for as long as the last pose was held
        held = 0.0f;
        ShowCape();
        ShowTail();
    }
    LeaveEchoes(seconds);
}

void Hero::Say(DrawingMarks::Sound sound, float side)
{
    const bool loud = sound == DrawingMarks::Sound::Bam || sound == DrawingMarks::Sound::Roar;
    if (side == 0.0f)
        side = sound == DrawingMarks::Sound::Roar || said % 2 ? 1.0f : -1.0f;   // the camera leaves more room on the right
    DrawingMarks::Word word;
    word.sound = sound;
    word.at = ToWorld(sound == DrawingMarks::Sound::Roar ? ZNVector3(1.12f * side, 1.62f, 0.25f) : loud ? ZNVector3(0.95f * side, 0.70f, 0.2f) : ZNVector3(0.62f * side, 0.26f, 0.35f));
    word.size = sound == DrawingMarks::Sound::Bam ? 0.36f : sound == DrawingMarks::Sound::Roar ? 0.40f : sound == DrawingMarks::Sound::Thud ? 0.24f : 0.19f;
    word.tilt = side * 0.10f + 0.12f * std::sin(2.4f * said++);
    word.lasts = sound == DrawingMarks::Sound::Roar ? 1.0f : loud ? 0.75f : sound == DrawingMarks::Sound::Thud ? 0.50f : 0.60f;
    words.push_back(word);
}

// Running, a copy of the pose stays behind again and again. The oldest is drawn first.
void Hero::LeaveEchoes(float seconds)
{
    constexpr float kEvery = 0.075f, kLasts = kEvery * kEchoes;
    sinceEcho += seconds;
    for (Echo& echo : echoes)
        echo.age += seconds;
    if (seconds > 0.0f && sinceEcho >= kEvery && (pace > 1.5f || air > 0.5f))
    {
        sinceEcho = 0.0f;
        size_t at = 0;
        const auto append = [&](const Part& part) { at = std::copy(part.vertices.begin(), part.vertices.end(), everything.begin() + at) - everything.begin(); };
        for (const Part& part : parts)
            append(part);
        append(cape);
        for (const Part& part : tail)
            append(part);
        Echo& echo = echoes[nextEcho];
        nextEcho = (nextEcho + 1) % kEchoes;
        echo.mesh->UpdateVertices(everything);
        echo.at = feet;
        echo.heading = heading;
        echo.age = 0.0f;
        echo.color = echoCount++ % 3;
    }
    shownEchoes.clear();
    for (int i = 0; i < kEchoes; ++i)
        if (const Echo& echo = echoes[(nextEcho + i) % kEchoes]; echo.age < kLasts)
            shownEchoes.push_back({ echo.mesh.get(), echo.at, echo.heading, echo.age / kLasts, echo.color });
}

// ---- The feet -------------------------------------------------------------------------------------------
// They decide the rest: one stands still in the world while the body goes over it, the other swings to where
// it will be needed next. The legs only connect them with the body.

float Hero::Turned(int side) const
{
    const float turn = (phase - kLeftLands) / (2.0f * kPi) + 0.5f * side;
    return turn - std::floor(turn);
}

ZNVector3 Hero::Rest(int side) const { return ToWorld(side == 0 ? ZNVector3(-0.175f, 0.0f, 0.055f) : ZNVector3(0.150f, 0.0f, -0.075f)); }

void Hero::PlaceFeet()
{
    const float ground = OnGround(pace), stride = Stride(pace);
    for (int side = 0; side < 2; ++side)
    {
        const ZNVector3 beside = Apply(Yaw(heading * kDegrees), ZNVector3((side == 0 ? -1.0f : 1.0f) * ByPace(pace, 0.12f, 0.078f, 0.050f), 0.0f, 0.0f));
        Foot& foot = steps[side];
        foot = Foot();
        foot.turn = Turned(side);
        foot.yaw = foot.fromYaw = heading;
        foot.at = foot.from = Rest(side);
        if (!moves)
            continue;
        foot.swings = foot.turn > ground;
        foot.at = foot.from = feet + beside + way * (Ahead(pace) - stride * (std::min)(foot.turn, ground));
        foot.part = foot.swings ? (foot.turn - ground) / (1.0f - ground) : 0.0f;
        foot.fromPitch = foot.pitch = foot.swings ? -HeelUp(pace) : 0.0f;
    }
}

void Hero::Step(float seconds, float moved)
{
    const float speed = seconds > 0.0f ? moved / seconds : 0.0f, ground = OnGround(pace), stride = Stride(pace);
    const bool  moved_ = moves;
    moves = speed > (moves ? 0.25f : 0.4f);
    if (moved < 1.0f)
        phase = std::fmod(phase + 2.0f * kPi * moved / stride * (1.0f - 0.85f * air), 2.0f * kPi);
    if (!wasOnGround || moved >= 1.0f)
    {
        PlaceFeet();
        return;
    }

    const auto lift = [](Foot& foot) {
        foot.swings = true;
        foot.from = foot.at;
        foot.fromYaw = foot.yaw;
        foot.fromPitch = foot.pitch;
        foot.fromLift = foot.lift;
        foot.part = 0.0f;
    };
    if (moved_ && !moves)
        for (Foot& foot : steps)
            if (foot.swings)
                lift(foot);   // from where it is now, to its rest
    if (moves && !moved_)
    {
        // The foot that swings goes on, else the one behind leaves the ground first.
        int first = steps[1].swings || (!steps[0].swings && ZNVector3::Dot(steps[1].at - steps[0].at, way) < 0.0f) ? 1 : 0;
        const float turn = steps[first].swings ? Mix(ground, 1.0f, steps[first].part) : ground + 0.002f;
        phase = std::fmod(2.0f * kPi * (turn + 1.0f - 0.5f * first) + kLeftLands, 2.0f * kPi);
        for (int side = 0; side < 2; ++side)
        {
            steps[side].turn = Turned(side);
            steps[side].landed = 0.0f;
        }
    }

    const auto swing = [](Foot& foot, const ZNVector3& to, float yaw, float height, float pitch, float tuck) {
        const float t = Smooth(foot.part);
        foot.at = foot.from + (to - foot.from) * t;
        foot.yaw = foot.fromYaw + std::remainder(yaw - foot.fromYaw, 2.0f * kPi) * t;
        foot.lift = foot.fromLift * (1.0f - t) + height * Hump(foot.part);
        foot.pitch = Mix(foot.fromPitch, pitch, t) - tuck * Hump(foot.part);
    };
    const auto land = [](Foot& foot) {
        foot.swings = false;
        foot.lift = 0.0f;
        foot.landed = foot.pitch;
    };

    for (int side = 0; side < 2; ++side)
    {
        Foot& foot = steps[side];
        const float toes = (side == 0 ? -1.0f : 1.0f) * ByPace(pace, 14.0f, 6.0f, 2.0f) / kDegrees;
        if (moves)
        {
            const float before = foot.turn;
            foot.turn = Turned(side);
            if (!foot.swings && foot.turn > ground && foot.turn < 0.97f)
                lift(foot);
            if (foot.swings)
            {
                const bool down = foot.turn < 0.25f;
                foot.part = down ? 1.0f : 1.0f - (1.0f - foot.part) * std::clamp((1.0f - foot.turn) / (std::max)(1.0f - before, 1e-4f), 0.0f, 1.0f);
                const ZNVector3 beside = Apply(Yaw(heading * kDegrees), ZNVector3((side == 0 ? -1.0f : 1.0f) * ByPace(pace, 0.12f, 0.078f, 0.050f), 0.0f, 0.0f));
                const float left = down ? -foot.turn : 1.0f - foot.turn;   // of the stride, until it comes down
                swing(foot, feet + beside + way * (Ahead(pace) + left * stride), heading + toes, ByPace(pace, 0.05f, 0.055f, 0.25f), ByPace(pace, 0.0f, 16.0f, 5.0f), ByPace(pace, 5.0f, 14.0f, 34.0f));
                if (down)
                    land(foot);
            }
            else
            {
                const float t = foot.turn / ground, heel = std::clamp((t - 0.48f) / 0.52f, 0.0f, 1.0f);
                foot.pitch = foot.landed * (1.0f - Smooth(t / 0.22f)) - HeelUp(pace) * std::pow(heel, 1.6f);
            }
            continue;
        }
        // Stopped. One foot after the other goes to where it rests.
        const ZNVector3 rest = Rest(side), away = rest - foot.at;
        if (!foot.swings && !steps[1 - side].swings && (std::sqrt(away.x * away.x + away.z * away.z) > 0.05f || std::fabs(std::remainder(heading + toes - foot.yaw, 2.0f * kPi)) > 0.30f))
            lift(foot);
        if (foot.swings)
        {
            foot.part = (std::min)(1.0f, foot.part + seconds / 0.27f);
            swing(foot, rest, heading + toes, 0.05f, 0.0f, 10.0f);
            if (foot.part >= 1.0f)
                land(foot);
        }
        else
            foot.pitch *= 1.0f - Toward(12.0f, seconds);
    }
}

// Every limb hangs straight down before it is turned.
void Hero::Pose()
{
    const float bent = (std::min)(1.0f, 1.6f * giving), land = bent * bent * (3.0f - 2.0f * bent), ground = 1.0f - air;
    const float calm = (std::max)(0.0f, 1.0f - pace) * ground;   // standing
    const float kneel = land * (std::max)(0.0f, 1.0f - 2.0f * pace), dip = land - kneel;   // going on, only the knees give way
    const float breath = std::sin(1.9f * clock);
    const auto  mixed = [&](float usual, float up, float down) { return Mix(usual, Mix(down, up, rising), air); };
    // Each part of the body follows the one below it a little later.
    const auto  swayed = [&](float later) { return std::sin(phase - later); };
    const float over = phase - kLeftLands - kPi * OnGround(pace);   // 0 when the body is right over the left foot

    const float lean = Mix(mixed(ByPace(pace, -2.0f, 4.0f, 15.0f) + pushing, 8.0f, 14.0f) + 10.0f * dip, 48.0f, kneel);
    const float hipYaw = mixed(ByPace(pace, -12.0f, 0.0f, 0.0f) + ByPace(pace, 0.0f, 7.0f, 11.0f) * swayed(0.0f), -22.0f, 14.0f);
    const float hipRoll = Mix(-ByPace(pace, 0.0f, 3.5f, 3.0f) * std::cos(over), 3.5f, calm) * ground - 0.6f * leaning;

    // The body goes up over the standing foot while walking, and is caught by it while running.
    float height = ByPace(pace, 0.945f, 0.925f, 0.895f) + ByPace(pace, 0.0f, 0.024f, -0.034f) * std::cos(2.0f * over) + 0.002f * breath * calm - 0.10f * dip;
    height = Mix(Mix(height, 0.95f, air), 0.575f, kneel);
    const float aside = -ByPace(pace, 0.0f, 0.024f, 0.012f) * std::cos(over) * ground;   // over the foot that stands

    Bone* b = bones;
    b[Hips].turn = Then(Yaw(hipYaw), Then(Roll(hipRoll), Pitch(-0.45f * lean)));
    b[Hips].at = ZNVector3(aside, height, 0.0f);
    const auto on = [&](int bone, const Turn& turn) {
        const int parent = kParents[bone];
        b[bone].turn = Then(b[parent].turn, turn);
        b[bone].at = b[parent].at + Apply(b[parent].turn, Grown(bone) - Grown(parent));
    };
    const float twist = -hipYaw - mixed(ByPace(pace, 0.0f, 8.0f, 13.0f) * swayed(0.25f), -20.0f, 10.0f);
    on(Spine, Then(Yaw(0.4f * twist), Then(Roll(-0.7f * hipRoll), Pitch(-0.25f * lean + 1.0f * calm * breath))));
    on(Chest, Then(Yaw(0.6f * twist), Then(Roll(-0.6f * hipRoll), Pitch(-0.35f * lean + 4.0f * calm + 0.8f * breath - ByPace(pace, 0.0f, 0.8f, 2.0f) * std::cos(2.0f * over - 0.6f) * ground))));
    // The head stays level and looks ahead, standing it looks around a little.
    const float look = calm * 14.0f * std::sin(0.55f * clock) * std::sin(0.23f * clock + 1.0f);
    on(Neck, Pitch(0.0f));
    b[Neck].turn = Then(Yaw(0.5f * look), Then(Roll(-0.3f * leaning), Pitch(-0.45f * lean)));
    on(Head, Pitch(0.0f));
    b[Head].turn = Then(Yaw(look), Then(Roll(-0.2f * leaning), Pitch(mixed(-0.05f * lean, 14.0f, -16.0f) + 6.0f * kneel)));

    for (int side = 0; side < 2; ++side)
    {
        const float x = side == 0 ? -1.0f : 1.0f;
        const int   thigh = side == 0 ? ThighL : ThighR, arm = side == 0 ? ArmL : ArmR;
        const bool  first = side == 0;
        const ZNVector3 hip = b[Hips].at + Apply(b[Hips].turn, Grown(thigh) - Grown(Hips));

        // Where the ankle is: on its foot, below the body in the air, or knelt down.
        const Foot& foot = steps[side];
        const float toes = std::remainder(foot.yaw - heading, 2.0f * kPi) * kDegrees;
        const auto  rolled = [&](float pitch) {   // over the heel or the ball of the foot
            const float edge = kBall + (kHeel - kBall) * std::clamp(pitch / 4.0f + 0.5f, 0.0f, 1.0f);
            const ZNVector3 up = Apply(Pitch(pitch), ZNVector3(0.0f, kAnkle, -edge));
            const float toe = -Apply(Pitch(pitch), ZNVector3(0.0f, 0.010f - kAnkle, 0.160f)).y;   // not into the ground
            return Apply(Yaw(toes), ZNVector3(0.0f, (std::max)(up.y, toe), edge + up.z));
        };
        ZNVector3 flat = ToLocal(foot.at);
        flat.y = foot.lift;
        const auto hang = [&](float forward, float knee, float out) {   // a leg with these angles
            return hip + Apply(Then(Yaw(toes), Roll(x * out)), Apply(Pitch(forward), ZNVector3(0.0f, -kThigh, 0.0f)) + Apply(Pitch(forward - knee), ZNVector3(0.0f, -kShin, 0.0f)));
        };
        ZNVector3 knelt = hang(first ? 88.0f : 12.0f, 112.0f, first ? 16.0f : 22.0f);
        knelt.y = first ? kAnkle : 0.205f;
        const ZNVector3 aloft = hang(Mix(first ? 48.0f : 18.0f, first ? 82.0f : -22.0f, rising), Mix(first ? 62.0f : 58.0f, first ? 105.0f : 38.0f, rising), Mix(12.0f, 6.0f, rising));
        const float aloftPitch = Mix(first ? 10.0f : -52.0f, first ? 8.0f : -75.0f, rising);
        constexpr float kLeg = kThigh + kShin, kGives = 0.012f;
        float pitch = Mix(Mix(foot.pitch, aloftPitch, air), first ? 0.0f : -62.0f, kneel);
        const auto ankleFor = [&](float p) {
            ZNVector3 at = flat + rolled(p);
            at = at + (aloft - at) * air;
            at = at + (knelt - at) * kneel;
            at.y += 0.24f * kneel * (1.0f - kneel) * (first ? 0.0f : 1.0f);   // not dragged over the ground
            return at;
        };
        ZNVector3 ankle = ankleFor(pitch);
        if ((ankle - hip).Length() > kLeg - kGives && pitch <= 0.0f)   // too far behind: the heel comes up more
        {
            float low = (std::min)(pitch, -80.0f), high = pitch;
            for (int again = 0; again < 9; ++again)
            {
                const float middle = 0.5f * (low + high);
                ((ankleFor(middle) - hip).Length() > kLeg - kGives ? high : low) = middle;
            }
            pitch = low;
            ankle = ankleFor(pitch);
        }

        // The knee, between the hip and the ankle and to the front.
        ZNVector3 reach = ankle - hip;
        float length = (std::max)(reach.Length(), 0.15f);
        reach = reach * (1.0f / length);
        if (length > kLeg - 2.0f * kGives)
            length = kLeg - kGives * std::exp(-(length - kLeg + 2.0f * kGives) / kGives) - 1e-4f;   // never quite straight
        const ZNVector3 ahead = Apply(Yaw(0.5f * toes + 0.3f * hipYaw + x * 3.0f), ZNVector3(0.0f, 0.0f, 1.0f));
        ZNVector3 bend = ahead - reach * ZNVector3::Dot(ahead, reach);
        bend = bend * (1.0f / (std::max)(bend.Length(), 1e-4f));
        const float cosine = std::clamp((kThigh * kThigh + length * length - kShin * kShin) / (2.0f * kThigh * length), -1.0f, 1.0f);
        const ZNVector3 upper = reach * cosine + bend * std::sqrt(1.0f - cosine * cosine);
        const ZNVector3 lower = (reach * length - upper * kThigh) * (1.0f / kShin);
        const ZNVector3 hinge = ZNVector3::Cross(reach * -1.0f, bend);
        const auto along = [&](const ZNVector3& down) {
            const ZNVector3 up = down * (-1.0f / down.Length()), front = ZNVector3::Cross(hinge, up);
            return Turn{ { { hinge.x, up.x, front.x }, { hinge.y, up.y, front.y }, { hinge.z, up.z, front.z } } };
        };
        b[thigh].turn = along(upper);
        b[thigh].at = hip;
        b[thigh + 1].turn = along(lower);
        b[thigh + 1].at = hip + upper * kThigh;
        b[thigh + 2].turn = Then(Yaw(toes), Pitch(pitch));
        b[thigh + 2].at = hip + reach * length;

        // Arms: loose while walking, driving while running, thrown up and out in the air, one fist down on landing.
        const float s = -x * swayed(0.15f), later = -x * swayed(0.55f);
        float forward = -ByPace(pace, 0.0f, 21.0f, 46.0f) * s + ByPace(pace, first ? 4.0f : -6.0f, -2.0f, 0.0f);
        float elbow = ByPace(pace, first ? 24.0f : 30.0f, 26.0f - 12.0f * later, 88.0f - 16.0f * later);
        float away = ByPace(pace, 17.0f, 11.0f, 13.0f) + 1.0f * breath * calm;
        forward = Mix(mixed(forward, first ? -48.0f : 150.0f, first ? 20.0f : 34.0f), first ? -62.0f : 58.0f, kneel);
        elbow = Mix(mixed(elbow, first ? 42.0f : 26.0f, first ? 34.0f : 48.0f), first ? 12.0f : 14.0f, kneel);
        away = Mix(mixed(away, first ? 34.0f : 12.0f, 74.0f), first ? 48.0f : 6.0f, kneel);
        const Turn whole = Then(Roll(x * away), Then(Pitch(forward), Yaw(-x * ByPace(pace, 18.0f, 16.0f, 22.0f))));
        b[arm].turn = Then(b[Chest].turn, whole);
        b[arm].at = b[Chest].at + Apply(b[Chest].turn, Grown(arm) - Grown(Chest));
        b[arm + 1].turn = Then(b[arm].turn, Pitch(elbow));
        b[arm + 1].at = b[arm].at + Apply(b[arm].turn, ZNVector3(0.0f, -kUpperArm, 0.0f));
        b[arm + 2].turn = Then(b[arm + 1].turn, Then(Pitch(10.0f - ByPace(pace, 0.0f, 8.0f, 10.0f) * -x * swayed(0.95f)), Roll(-x * 6.0f)));
        b[arm + 2].at = b[arm + 1].at + Apply(b[arm + 1].turn, ZNVector3(0.0f, -kForearm, 0.0f));
    }
}

void Hero::Bend()
{
    // How each bone turned and moved since the body was grown.
    struct Moved { float m[3][4]; } moved[kBones];
    for (int i = 0; i < kBones; ++i)
    {
        const bool left = i == ThighL || i == ShinL || (i >= ArmL && i <= HandL), right = i == ThighR || i == ShinR || i >= ArmR;
        const Turn straight = left || right ? Roll((right ? -1.0f : 1.0f) * (i >= ArmL ? kArmOut : kLegOut)) : Turn();
        const Turn turn = Then(bones[i].turn, straight);
        const ZNVector3 shift = bones[i].at - Apply(turn, Grown(i));
        for (int row = 0; row < 3; ++row)
        {
            std::copy(turn.m[row], turn.m[row] + 3, moved[i].m[row]);
            moved[i].m[row][3] = row == 0 ? shift.x : row == 1 ? shift.y : shift.z;
        }
    }
    for (Part& part : parts)
    {
        for (size_t i = 0; i < part.skin.size(); ++i)
        {
            const Skin& skin = part.skin[i];
            float m[3][4] = {};
            for (int k = 0; k < 3; ++k)
                if (skin.weights[k] > 0.001f)
                    for (int row = 0; row < 3; ++row)
                        for (int column = 0; column < 4; ++column)
                            m[row][column] += skin.weights[k] * moved[skin.bones[k]].m[row][column];
            const ZNVector3 &p = skin.at, &n = skin.normal;
            Vertex& out = part.vertices[i];
            out.pos = ZNVector3(m[0][0] * p.x + m[0][1] * p.y + m[0][2] * p.z + m[0][3], m[1][0] * p.x + m[1][1] * p.y + m[1][2] * p.z + m[1][3],
                                m[2][0] * p.x + m[2][1] * p.y + m[2][2] * p.z + m[2][3]);
            const ZNVector3 normal(m[0][0] * n.x + m[0][1] * n.y + m[0][2] * n.z, m[1][0] * n.x + m[1][1] * n.y + m[1][2] * n.z, m[2][0] * n.x + m[2][1] * n.y + m[2][2] * n.z);
            out.normal = normal * (1.0f / (std::max)(normal.Length(), 1e-6f));
        }
        part.mesh->UpdateVertices(part.vertices);
    }
}

// ---- The tail -------------------------------------------------------------------------------------------

// Hangs down and curls up at the side. Running, it is stretched out behind. Every ring turns to where it wants
// to be, the further out the later, so the tail sweeps after the body.
void Hero::MoveTail(float seconds)
{
    const float fast = Mix(std::clamp(pace - 1.0f, 0.0f, 1.0f), 0.6f, air);
    const Turn  there = Yaw(heading * kDegrees), back = Yaw(-heading * kDegrees);
    ZNVector3 at = bones[Hips].at + Apply(bones[Hips].turn, ZNVector3(0.0f, 0.985f, -0.085f) - Grown(Hips));
    const float link = 0.90f / (kRings - 1);
    for (int i = 0; i < kRings; ++i)
    {
        const float t = static_cast<float>(i) / (kRings - 1);
        const float wave = std::sin((1.5f + 0.5f * pace) * clock - 2.6f * t);
        const float up = Mix(-80.0f - 6.0f * std::sin(kPi * t) + 140.0f * t * t * t, -38.0f + 44.0f * t + 7.0f * wave * t, fast) / kDegrees;
        const float side = (Mix(78.0f * std::sqrt(t), 10.0f, fast) + 14.0f * wave * t) / kDegrees;
        const ZNVector3 wanted = Apply(there, ZNVector3(-std::sin(side) * std::cos(up), std::sin(up), -std::cos(side) * std::cos(up)));
        ZNVector3& now = tailWay[i];
        now = now + (wanted - now) * (started ? Toward(Mix(26.0f, 4.5f, std::sqrt(t)), seconds) : 1.0f);
        now = now * (1.0f / (std::max)(now.Length(), 1e-3f));
        tailAt[i] = at;
        at = at + Apply(back, now) * link;
        at.y = (std::max)(at.y, 0.035f);
    }
}

void Hero::ShowTail()
{
    for (int i = 0; i < kRings; ++i)
    {
        ZNVector3 along = tailAt[(std::min)(i + 1, kRings - 1)] - tailAt[(std::max)(i - 1, 0)];
        along = along * (1.0f / (std::max)(along.Length(), 1e-5f));
        ZNVector3 across = ZNVector3::Cross(ZNVector3(0.0f, 1.0f, 0.02f), along);
        across = across * (1.0f / (std::max)(across.Length(), 1e-5f));
        const ZNVector3 up = ZNVector3::Cross(along, across);
        const float left = static_cast<float>(kRings - 1 - i) / 2.5f;   // round at the end
        const float radius = Mix(0.031f, 0.026f, static_cast<float>(i) / kRings) * (left < 1.0f ? std::sqrt((std::max)(0.0f, 1.0f - (1.0f - left) * (1.0f - left))) : 1.0f);
        for (int k = 0; k < kAround; ++k)
        {
            const float around = 2.0f * kPi * k / kAround;
            const ZNVector3 out = across * std::cos(around) + up * std::sin(around);
            for (Part& part : tail)
            {
                part.vertices[i * kAround + k].pos = tailAt[i] + out * radius;
                part.vertices[i * kAround + k].normal = left < 0.5f ? along : out;
            }
        }
    }
    for (Part& part : tail)
        part.mesh->UpdateVertices(part.vertices);
}

// ---- The cape -------------------------------------------------------------------------------------------

// It hangs down the back in rows. Each row swings on a spring to where its weight and the air pull it, the lower
// ones later, so it follows the body and can never crumple up.
void Hero::MoveCape(float seconds)
{
    const float chest = bones[Chest].at.y;
    const float bounce = started && seconds > 0.0f ? std::clamp((chest - lastChest) / seconds, -1.5f, 1.5f) : 0.0f;
    lastChest = chest;
    const ZNVector3 air_ = Apply(Yaw(-heading * kDegrees), velocity * -1.0f) - ZNVector3(0.0f, 0.6f * bounce, 0.0f);
    const ZNVector3 pull = air_ * (0.7f + 0.34f * air_.Length()) + ZNVector3(0.0f, -9.8f, 0.0f);
    const float down = (std::max)(-pull.y, 3.0f), speed = air_.Length();
    const float back = std::clamp(std::atan2(-pull.z, down) * kDegrees, -5.0f, 68.0f), aside = std::clamp(std::atan2(pull.x, down) * kDegrees, -35.0f, 35.0f);

    ZNVector3 rest[kDown][kAcross];   // seen from the chest, standing still
    for (int i = 0; i < kDown; ++i)
        for (int k = 0; k < kAcross; ++k)
        {
            const float     u = 2.0f * k / (kAcross - 1) - 1.0f, t = static_cast<float>(i) / (kDown - 1);
            const ZNVector3 edge = CapeEdge(u);
            rest[i][k] = ZNVector3(Mix(edge.x, Mix(0.235f, 0.275f, t) * u, Smooth(1.6f * t)), edge.y - kLink * i, Mix(edge.z, -0.020f - 0.150f * std::sqrt(1.0f - 0.72f * u * u), Smooth(3.0f * t)));
        }

    // Out of the back, for the leaning body comes up against it. Below the hips it hangs free again.
    const auto pushOut = [&](ZNVector3& p) {
        for (const int bone : { Chest, Hips })
        {
            const Turn& turn = bones[bone].turn;
            const ZNVector3 from = p - bones[bone].at;
            ZNVector3 q(turn.m[0][0] * from.x + turn.m[1][0] * from.y + turn.m[2][0] * from.z, turn.m[0][1] * from.x + turn.m[1][1] * from.y + turn.m[2][1] * from.z,
                        turn.m[0][2] * from.x + turn.m[1][2] * from.y + turn.m[2][2] * from.z);
            const float half = 0.42f, deep = bone == Chest ? 0.160f : 0.145f;
            const float part = bone == Chest ? Smooth((q.y + 0.16f) / 0.10f) : Smooth((q.y + 0.24f) / 0.14f) * Smooth((0.26f - q.y) / 0.10f);
            const float behind = -deep * std::sqrt((std::max)(0.0f, 1.0f - q.x * q.x / (half * half)));
            if (q.z > behind)
            {
                q.z = Mix(q.z, behind, part);
                p = bones[bone].at + Apply(turn, q);
            }
        }
    };
    const int   pieces = std::clamp(static_cast<int>(std::ceil(seconds * 60.0f)), 1, 12);
    const float dt = (std::min)(seconds / pieces, 1.0f / 60.0f);
    for (int k = 0; k < kAcross; ++k)
        cloth[0][k] = bones[Chest].at + Apply(bones[Chest].turn, rest[0][k] - Grown(Chest));
    for (int i = 1; i < kDown; ++i)
    {
        const float t = static_cast<float>(i) / (kDown - 1), quick = Mix(12.0f, 5.5f, t);
        const float wantedBack = back * Mix(0.70f, 1.08f, t), wantedAside = aside * Mix(0.5f, 1.0f, t);
        Swing& swing = capeRows[i];
        if (!started)
            swing = { wantedBack, wantedAside, 0.0f, 0.0f };
        for (int piece = 0; piece < pieces; ++piece)
        {
            swing.backSpeed += (quick * quick * (wantedBack - swing.back) - 1.4f * quick * swing.backSpeed) * dt;
            swing.asideSpeed += (quick * quick * (wantedAside - swing.aside) - 1.4f * quick * swing.asideSpeed) * dt;
            swing.back += swing.backSpeed * dt;
            swing.aside += swing.asideSpeed * dt;
        }
        for (int k = 0; k < kAcross; ++k)
        {
            const float     wave = (1.6f + 0.9f * speed) * clock - 0.9f * i + 0.7f * k;
            const float     flutter = (1.0f + 1.1f * speed) * t * std::sin(wave);
            const ZNVector3 way_ = rest[i][k] - rest[i - 1][k];
            const Turn      turn = Then(Roll(swing.aside), Pitch(-swing.back - flutter));
            cloth[i][k] = cloth[i - 1][k] + Apply(turn, way_);
            pushOut(cloth[i][k]);
        }
    }
    // Over the tail, which stays below it.
    for (int i = 1; i < kDown; ++i)
        for (int k = 0; k < kAcross; ++k)
        {
            ZNVector3& p = cloth[i][k];
            float behind = p.z;
            for (const ZNVector3& ring : tailAt)
            {
                const float across = (p.x - ring.x) / 0.16f, level = (p.y - ring.y) / 0.11f, far_ = across * across + level * level;
                if (far_ < 1.0f)
                    behind = (std::min)(behind, Mix(p.z, (std::min)(p.z, ring.z - 0.060f), Smooth(2.0f - 2.0f * far_)));
            }
            p.z = behind;
        }
    started = true;
}

void Hero::ShowCape()
{
    constexpr int kWide = kFiner * (kAcross - 1) + 1, kLong = kFiner * (kDown - 1) + 1;
    // On smooth curves through the points, first down and then across.
    const auto curve = [](const auto& point, int count, int place) {
        const int   i = (std::min)(place / kFiner, count - 2);
        const float t = static_cast<float>(place) / kFiner - i;
        const ZNVector3 b = point(i), c = point(i + 1);
        const ZNVector3 a = i > 0 ? point(i - 1) : b * 2.0f - c, d = i + 2 < count ? point(i + 2) : c * 2.0f - b;
        return b + ((c - a) + (a * 2.0f - b * 5.0f + c * 4.0f - d) * t + (b * 3.0f - a - c * 3.0f + d) * (t * t)) * (0.5f * t);
    };
    ZNVector3 strings[kLong][kAcross], flat[kLong][kWide], at[kLong][kWide];
    for (int k = 0; k < kAcross; ++k)
        for (int i = 0; i < kLong; ++i)
            strings[i][k] = curve([&](int j) { return cloth[j][k]; }, kDown, i);
    for (int i = 0; i < kLong; ++i)
        for (int k = 0; k < kWide; ++k)
            flat[i][k] = curve([&](int j) { return strings[i][j]; }, kAcross, k);
    // Folds, deeper further down, and only outwards.
    for (int i = 0; i < kLong; ++i)
        for (int k = 0; k < kWide; ++k)
        {
            const ZNVector3 across = flat[i][(std::min)(k + 1, kWide - 1)] - flat[i][(std::max)(k - 1, 0)], down = flat[(std::min)(i + 1, kLong - 1)][k] - flat[(std::max)(i - 1, 0)][k];
            const ZNVector3 out = ZNVector3::Cross(across, down);
            const float t = static_cast<float>(i) / (kLong - 1), u = static_cast<float>(k) / (kWide - 1);
            at[i][k] = flat[i][k] + out * ((0.003f + 0.011f * t) * (1.0f + std::cos(2.0f * kPi * 4.0f * u + 0.5f * std::sin(2.5f * t))) / (std::max)(out.Length(), 1e-9f));
        }
    for (int i = 0; i < kLong; ++i)
        for (int k = 0; k < kWide; ++k)
        {
            const ZNVector3 across = at[i][(std::min)(k + 1, kWide - 1)] - at[i][(std::max)(k - 1, 0)], down = at[(std::min)(i + 1, kLong - 1)][k] - at[(std::max)(i - 1, 0)][k];
            ZNVector3 normal = ZNVector3::Cross(across, down);
            normal = normal * (1.0f / (std::max)(normal.Length(), 1e-9f));
            for (int side = 0; side < 2; ++side)
            {
                Vertex& out = cape.vertices[(side * kLong + i) * kWide + k];
                const ZNVector3 outwards = normal * (side == 0 ? 1.0f : -1.0f);
                out.pos = at[i][k] + outwards * 0.004f;
                out.normal = outwards;
            }
        }
    cape.mesh->UpdateVertices(cape.vertices);
}
