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
    constexpr float kCell = 0.010f;              // m, how fine the surface is
    constexpr float kLink = 0.068f;              // m, of the scarf

    enum { Hips, Spine, Chest, Neck, Head, ThighL, ShinL, FootL, ThighR, ShinR, FootR, ArmL, ForeL, HandL, ArmR, ForeR, HandR };
    constexpr int kParents[] = { -1, Hips, Spine, Chest, Neck, Hips, ThighL, ShinL, Hips, ThighR, ShinR, Chest, ArmL, ForeL, Chest, ArmR, ForeR };

    // As it was grown: legs a little apart, arms away from the body. +z is ahead.
    constexpr float kLegOut = 9.0f, kArmOut = 48.0f;   // degrees
    constexpr float kThigh = 0.450f, kShin = 0.425f, kUpperArm = 0.275f, kForearm = 0.255f;
    const ZNVector3 kHip(0.088f, 0.950f, 0.0f), kShoulder(0.168f, 1.405f, -0.005f);

    float Mix(float a, float b, float t) { return a + (b - a) * t; }
    // The value for standing, walking and running.
    float ByPace(float pace, float stand, float walk, float run) { return pace < 1.0f ? Mix(stand, walk, pace) : Mix(walk, run, pace - 1.0f); }
    float Toward(float rate, float seconds) { return 1.0f - std::exp(-rate * seconds); }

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
        const auto ball = [&](int bone, ZNVector3 at, ZNVector3 radii) { shapes.push_back({ bone, true, at, radii, 0.0f, 0.0f }); };
        const auto rod = [&](int bone, ZNVector3 a, ZNVector3 b, float from, float to) { shapes.push_back({ bone, false, a, b, from, to }); };

        ball(Hips, ZNVector3(0.0f, 0.965f, 0.000f), ZNVector3(0.128f, 0.095f, 0.090f));
        ball(Spine, ZNVector3(0.0f, 1.100f, 0.004f), ZNVector3(0.100f, 0.130f, 0.078f));
        ball(Chest, ZNVector3(0.0f, 1.305f, -0.004f), ZNVector3(0.138f, 0.150f, 0.098f));
        rod(Neck, ZNVector3(0.0f, 1.430f, -0.014f), ZNVector3(0.0f, 1.580f, 0.004f), 0.052f, 0.047f);
        ball(Head, ZNVector3(0.0f, 1.680f, -0.004f), ZNVector3(0.079f, 0.098f, 0.096f));
        ball(Head, ZNVector3(0.0f, 1.628f, 0.026f), ZNVector3(0.056f, 0.070f, 0.070f));

        // One crest from the brow over the head, streaming out behind it.
        rod(Head, ZNVector3(0.0f, 1.752f, 0.062f), ZNVector3(0.0f, 1.796f, -0.030f), 0.016f, 0.024f);
        rod(Head, ZNVector3(0.0f, 1.796f, -0.030f), ZNVector3(0.0f, 1.778f, -0.130f), 0.024f, 0.021f);
        rod(Head, ZNVector3(0.0f, 1.778f, -0.130f), ZNVector3(0.0f, 1.728f, -0.225f), 0.021f, 0.008f);
        rod(Head, ZNVector3(0.0f, 1.735f, -0.080f), ZNVector3(0.0f, 1.660f, -0.170f), 0.022f, 0.008f);

        for (int side = 0; side < 2; ++side)
        {
            const float x = side == 0 ? -1.0f : 1.0f;
            const int   thigh = side == 0 ? ThighL : ThighR, arm = side == 0 ? ArmL : ArmR;
            const auto  at = [&](float ax, float y, float z) { return ZNVector3(ax * x, y, z); };

            ball(Hips, at(0.058f, 0.935f, -0.045f), ZNVector3(0.070f, 0.078f, 0.066f));
            ball(Chest, at(0.066f, 1.340f, 0.052f), ZNVector3(0.074f, 0.056f, 0.046f));     // chest
            ball(Chest, at(0.096f, 1.285f, -0.026f), ZNVector3(0.058f, 0.125f, 0.066f));    // back
            ball(Chest, at(0.070f, 1.375f, -0.068f), ZNVector3(0.066f, 0.072f, 0.036f));    // shoulder blade
            rod(Chest, at(0.0f, 1.485f, -0.022f), at(0.150f, 1.420f, -0.010f), 0.040f, 0.042f);

            const ZNVector3 hip = Grown(thigh), knee = Grown(thigh + 1), ankle = Grown(thigh + 2);
            const auto leg = [&](const ZNVector3& a, const ZNVector3& b, float part, float sideways, float ahead) { return a + (b - a) * part + ZNVector3(sideways * x, 0.0f, ahead); };
            rod(thigh, hip, leg(hip, knee, 0.42f, 0.004f, 0.014f), 0.082f, 0.077f);
            rod(thigh, leg(hip, knee, 0.42f, 0.004f, 0.014f), knee, 0.077f, 0.050f);
            rod(thigh + 1, knee + ZNVector3(0.0f, 0.0f, 0.006f), ankle, 0.049f, 0.034f);
            rod(thigh + 1, leg(knee, ankle, 0.14f, 0.006f, -0.014f), leg(knee, ankle, 0.52f, 0.004f, -0.016f), 0.046f, 0.040f);   // calf
            rod(thigh + 1, leg(knee, ankle, 0.52f, 0.0f, 0.0f), leg(knee, ankle, 0.90f, 0.0f, 0.0f), 0.050f, 0.050f);             // boot
            const ZNVector3 ground(ankle.x, 0.0f, 0.0f);
            rod(thigh + 2, ground + ZNVector3(0.0f, 0.052f, -0.030f), ground + ZNVector3(0.006f * x, 0.044f, 0.095f), 0.050f, 0.048f);
            rod(thigh + 2, ground + ZNVector3(0.006f * x, 0.044f, 0.095f), ground + ZNVector3(0.004f * x, 0.036f, 0.158f), 0.048f, 0.036f);

            const ZNVector3 shoulder = Grown(arm), elbow = Grown(arm + 1), wrist = Grown(arm + 2);
            const ZNVector3 down = (wrist - shoulder) * (1.0f / (wrist - shoulder).Length()), out(-down.y * x, down.x * x, 0.0f);
            ball(arm, shoulder + ZNVector3(0.004f * x, 0.004f, 0.0f), ZNVector3(0.058f, 0.060f, 0.060f));
            rod(arm, shoulder, elbow, 0.050f, 0.037f);
            rod(arm, shoulder + down * 0.11f + ZNVector3(0.0f, 0.0f, 0.012f), shoulder + down * 0.18f + ZNVector3(0.0f, 0.0f, 0.012f), 0.043f, 0.041f);
            rod(arm + 1, elbow, elbow + down * 0.085f, 0.037f, 0.041f);
            rod(arm + 1, elbow + down * 0.085f, wrist, 0.041f, 0.029f);
            rod(arm + 1, elbow + down * 0.140f, elbow + down * 0.225f, 0.045f, 0.041f);                // glove
            ball(arm + 2, wrist + down * 0.066f, ZNVector3(0.040f, 0.044f, 0.044f));                   // a loose fist
            rod(arm + 2, wrist + down * 0.080f + ZNVector3(0.0f, 0.0f, 0.026f), wrist + down * 0.080f + ZNVector3(0.0f, 0.0f, -0.026f), 0.030f, 0.026f);
            rod(arm + 2, wrist + down * 0.022f + ZNVector3(0.0f, 0.0f, 0.026f), wrist + down * 0.070f + ZNVector3(0.0f, 0.0f, 0.050f) - out * 0.012f, 0.017f, 0.014f);   // thumb
        }
        return shapes;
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
    Surface Wrap(const ZNVector3& low, const ZNVector3& high, const Inside& inside)
    {
        constexpr int kBlock = 4;
        const auto count = [](float length) { return (static_cast<int>(std::ceil(length / (kCell * kBlock))) + 1) * kBlock; };
        const int  nx = count(high.x - low.x), ny = count(high.y - low.y), nz = count(high.z - low.z);
        const auto index = [&](int x, int y, int z) { return (static_cast<size_t>(z) * ny + y) * nx + x; };
        const auto place = [&](float x, float y, float z) { return low + ZNVector3(x, y, z) * kCell; };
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
                    ZNVector3 at = place(static_cast<float>(x), static_cast<float>(y), static_cast<float>(z)) + sum * (kCell / crossings), normal;
                    for (int again = 0; again < 2; ++again)   // onto the surface itself
                    {
                        constexpr float e = 0.002f;
                        normal = ZNVector3(inside(at + ZNVector3(e, 0, 0)) - inside(at - ZNVector3(e, 0, 0)), inside(at + ZNVector3(0, e, 0)) - inside(at - ZNVector3(0, e, 0)),
                                           inside(at + ZNVector3(0, 0, e)) - inside(at - ZNVector3(0, 0, e)));
                        normal = normal * (1.0f / (std::max)(normal.Length(), 1e-9f));
                        if (again == 0)
                            at = at - normal * std::clamp(inside(at), -0.5f * kCell, 0.5f * kCell);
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

    // ---- The suit ----------------------------------------------------------------------------------------

    // Above 0 in the second color: gloves, boots, crest, an arrow over chest and back, and a stripe down each leg.
    float Trim(const ZNVector3& p)
    {
        const float x = std::fabs(p.x);
        const ZNVector3 shoulder(kShoulder.x, kShoulder.y, kShoulder.z), way = Along(ZNVector3(), 1.0f, kArmOut, 1.0f);
        const float along = ZNVector3::Dot(ZNVector3(x, p.y, p.z) - shoulder, way);
        const float glove = (std::min)(along - (kUpperArm + 0.120f + 0.9f * std::fabs(p.z)), x - 0.32f);
        const float boot = 0.300f + (p.z > 0.0f ? 1.1f : 0.2f) * p.z - p.y;
        const float arrow = 0.030f - 0.05f * x - std::fabs(p.y - 1.235f - 0.95f * x);
        const float onBody = (std::min)(arrow, 0.20f - along);
        // A stripe down the outside of each leg.
        const float legX = kHip.x + (kHip.y - p.y) * std::tan(kLegOut / kDegrees);
        const float stripe = (std::min)((std::min)(0.018f - std::fabs(p.z + 0.004f), x - legX), (std::min)(1.02f - p.y, p.y - 0.30f));
        const float crest = (std::min)(0.019f - x, p.y - 1.715f + 0.55f * (std::min)(0.0f, p.z + 0.04f));
        return (std::max)((std::max)((std::max)(glove, boot), crest), (std::max)(onBody, stripe));
    }

    // One band around the front of the head, higher at the ends.
    float Visor(const ZNVector3& p)
    {
        const float x = std::fabs(p.x);
        const float band = 0.017f + 0.10f * x - std::fabs(p.y - 1.668f - 0.20f * x);
        return (std::min)(band, p.z - 0.012f);
    }

    float Sole(const ZNVector3& p) { return 0.020f - p.y; }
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
        part.mesh->SetMaterial(look);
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
            all = all == FLT_MAX ? Distance(shape, p) : Melt(all, Distance(shape, p), shape.bone == Head ? 0.024f : 0.034f);
        return (std::max)(all, 0.002f - p.y);   // flat soles
    };
    Surface surface = Wrap(ZNVector3(-0.78f, -0.03f, -0.28f), ZNVector3(0.78f, 1.90f, 0.26f), body);

    std::vector<uint32> rest = surface.triangles;
    std::vector<std::pair<ZNMaterial*, std::vector<uint32>>> colored;
    colored.push_back({ looks.visor, CutOut(surface, rest, Visor) });
    colored.push_back({ looks.sole, CutOut(surface, rest, Sole) });
    colored.push_back({ looks.trim, CutOut(surface, rest, Trim) });
    colored.push_back({ looks.suit, std::move(rest) });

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
    };
    for (const auto& [look, triangles] : colored)
        addPart(skins, triangles, look, "Hero");

    // The scarf: folds around the neck, and two long ends.
    const auto folds = [](const ZNVector3& p) {
        const ZNVector3 q = p - ZNVector3(0.0f, 1.478f + 0.18f * -p.z, -0.004f);
        const float around = std::atan2(q.x, q.z), out = std::sqrt(q.x * q.x + q.z * q.z * 1.1f) - 0.077f;
        const float thick = 0.030f + 0.004f * std::sin(3.0f * around + 1.0f);
        const float upper = std::sqrt(out * out + (q.y - 0.020f) * (q.y - 0.020f)) - 0.8f * thick;
        const float lower = std::sqrt((out - 0.012f) * (out - 0.012f) + (q.y + 0.014f) * (q.y + 0.014f)) - thick;
        return Melt(upper, lower, 0.010f);
    };
    const Surface loop = Wrap(ZNVector3(-0.16f, 1.38f, -0.16f), ZNVector3(0.16f, 1.58f, 0.16f), folds);
    std::vector<Skin> loopSkin(loop.at.size());
    for (size_t i = 0; i < loopSkin.size(); ++i)
    {
        loopSkin[i].at = loop.at[i];
        loopSkin[i].normal = loop.normals[i];
        loopSkin[i].bones[0] = Chest;
        loopSkin[i].bones[1] = Neck;
        loopSkin[i].weights[0] = loopSkin[i].weights[1] = 0.5f;
    }
    addPart(loopSkin, loop.triangles, looks.scarf, "Scarf");

    std::vector<uint32> indices;   // both sides of each end, with a point across every link: three in a row
    for (uint32 face = 0; face < 2; ++face)
        for (uint32 i = 0; i + 1 < kLinks; ++i)
            for (uint32 k = 0; k < 2; ++k)
            {
                const uint32 a = face * 3 * kLinks + 3 * i + k, b = a + 1, c = a + 3, d = a + 4;
                if (face == 0) indices.insert(indices.end(), { a, c, b, b, c, d });
                else           indices.insert(indices.end(), { a, b, c, b, d, c });
            }
    for (Part& tail : tails)
    {
        tail.vertices.assign(6 * kLinks, Vertex(ZNVector3(), ZNVector4(1, 1, 1, 1), ZNVector2(0, 0), ZNVector3(0, 0, 1)));
        show(tail, looks.scarf, indices, "Scarf");
    }
    Pose();
    Bend();
}

void Hero::SetVisible(bool visible)
{
    for (Part& part : parts)
        part.object->SetVisible(visible);
    for (Part& tail : tails)
        tail.object->SetVisible(visible);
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

    const float wanted = speed < kWalk ? speed / kWalk : (std::min)(2.0f, 1.0f + (speed - kWalk) / (kRun - kWalk));
    pace += (wanted - pace) * Toward(9.0f, seconds);
    if (onGround && air > 0.5f && falling > 2.0f)
        landed = std::clamp(falling / 4.0f, 0.4f, 1.0f);
    if (!onGround)
        falling = -newVelocity.y;
    else if (air < 0.4f)
        falling = 0.0f;
    air += ((onGround ? 0.0f : 1.0f) - air) * Toward(onGround ? 22.0f : 14.0f, seconds);
    rising += ((newVelocity.y > 0.6f ? 1.0f : 0.0f) - rising) * Toward(9.0f, seconds);
    landed = (std::max)(0.0f, landed - seconds * (pace > 0.5f ? 4.0f : 1.9f));
    const float stride = ByPace(pace, 0.9f, 1.55f, 2.9f);   // m, with both feet
    phase = std::fmod(phase + 2.0f * kPi * speed / stride * seconds * (1.0f - 0.85f * air), 2.0f * kPi);
    clock += seconds;

    feet = newFeet;
    velocity = newVelocity;
    root->GetTransform().position = feet;
    root->GetTransform().rotation.y = heading * kDegrees;
    MoveScarf(seconds);
    held += seconds;
    if (perSecond <= 0.0f || held >= 1.0f / perSecond)
    {
        held = 0.0f;
        Pose();
        Bend();
        ShowScarf();
    }
}

// Every limb hangs straight down before it is turned.
void Hero::Pose()
{
    const float land = landed * landed * (3.0f - 2.0f * landed), ground = 1.0f - air;
    const float calm = (std::max)(0.0f, 1.0f - pace) * ground;   // standing
    const float breath = std::sin(1.9f * clock), sway = std::sin(phase), sway2 = std::cos(2.0f * phase);
    const auto  mixed = [&](float usual, float up, float down) { return Mix(usual, Mix(down, up, rising), air); };

    const float lean = Mix(mixed(ByPace(pace, -2.0f, 4.0f, 24.0f), 8.0f, 14.0f), 48.0f, land);
    const float hipYaw = mixed(ByPace(pace, -12.0f, 0.0f, 0.0f) + ByPace(pace, 0.0f, 8.0f, 13.0f) * sway, -22.0f, 14.0f);
    const float hipRoll = ByPace(pace, 3.5f, 3.0f, 3.0f) * (calm > 0.0f ? Mix(std::cos(phase), 1.0f, calm) : std::cos(phase)) * ground - 0.6f * leaning;

    Bone* b = bones;
    b[Hips].turn = Then(Yaw(hipYaw), Then(Roll(hipRoll), Pitch(-0.45f * lean)));
    b[Hips].at = ZNVector3();
    const auto on = [&](int bone, const Turn& turn) {
        const int parent = kParents[bone];
        b[bone].turn = Then(b[parent].turn, turn);
        b[bone].at = b[parent].at + Apply(b[parent].turn, Grown(bone) - Grown(parent));
    };
    const float twist = -hipYaw * 1.0f - mixed(ByPace(pace, 0.0f, 11.0f, 17.0f) * sway, -20.0f, 10.0f);
    on(Spine, Then(Yaw(0.4f * twist), Then(Roll(-0.7f * hipRoll), Pitch(-0.25f * lean + 1.0f * calm * breath))));
    on(Chest, Then(Yaw(0.6f * twist), Then(Roll(-0.7f * hipRoll), Pitch(-0.35f * lean + 4.0f * calm + 0.8f * breath + ByPace(pace, 0.0f, 1.0f, 2.5f) * sway2))));
    // The head stays level and looks ahead, standing it looks around a little.
    const float look = calm * 14.0f * std::sin(0.55f * clock) * std::sin(0.23f * clock + 1.0f);
    on(Neck, Pitch(0.0f));
    b[Neck].turn = Then(Yaw(0.5f * look), Then(Roll(-0.3f * leaning), Pitch(-0.45f * lean)));
    on(Head, Pitch(0.0f));
    b[Head].turn = Then(Yaw(look), Then(Roll(-0.2f * leaning), Pitch(mixed(-0.05f * lean, 14.0f, -16.0f) + 6.0f * land)));

    const float swing = ByPace(pace, 0.0f, 27.0f, 52.0f), lift = ByPace(pace, 0.0f, 52.0f, 104.0f);
    float lowest = FLT_MAX;
    for (int side = 0; side < 2; ++side)
    {
        const float x = side == 0 ? -1.0f : 1.0f, at = phase + (side == 0 ? 0.0f : kPi), s = std::sin(at);
        const int   thigh = side == 0 ? ThighL : ThighR, arm = side == 0 ? ArmL : ArmR;
        const bool  first = side == 0;

        // Angles against the upright.
        float hip = swing * s + ByPace(pace, first ? 9.0f : -4.0f, 3.0f, 14.0f);
        float knee = ByPace(pace, first ? 14.0f : 3.0f, 7.0f, 20.0f) + lift * (std::max)(0.0f, std::cos(at + 0.35f));
        float out = ByPace(pace, first ? 9.0f : 5.0f, 1.0f, 1.0f);
        hip = Mix(mixed(hip, first ? 82.0f : -22.0f, first ? 48.0f : 18.0f), first ? 88.0f : 12.0f, land);
        knee = Mix(mixed(knee, first ? 105.0f : 38.0f, first ? 62.0f : 58.0f), first ? 112.0f : 112.0f, land);
        out = Mix(mixed(out, 6.0f, 12.0f), first ? 16.0f : 22.0f, land);
        const float toes = 0.35f * hipYaw + x * (ByPace(pace, 14.0f, 5.0f, 2.0f) + 10.0f * land);
        const Turn  outwards = Then(Yaw(toes), Roll(x * out));
        b[thigh].turn = Then(outwards, Pitch(hip));
        b[thigh].at = b[Hips].at + Apply(b[Hips].turn, Grown(thigh) - Grown(Hips));
        b[thigh + 1].turn = Then(outwards, Pitch(hip - knee));
        b[thigh + 1].at = b[thigh].at + Apply(b[thigh].turn, ZNVector3(0.0f, -kThigh, 0.0f));
        const float shin = hip - knee;   // the foot is flat below an upright shin, and points down behind the body
        const float foot = Mix(std::clamp(0.72f * (shin + ByPace(pace, 0.0f, 10.0f, 16.0f)), -78.0f, 16.0f), first ? 24.0f + 0.6f * shin : shin - 30.0f, air);
        b[thigh + 2].turn = Then(Yaw(toes), Pitch(Mix(calm > 0.0f ? Mix(foot, 0.0f, calm) : foot, first ? 0.0f : -62.0f, land)));
        b[thigh + 2].at = b[thigh + 1].at + Apply(b[thigh + 1].turn, ZNVector3(0.0f, -kShin, 0.0f));
        const float ankle = Grown(FootL).y;
        for (const float z : { -0.07f, 0.13f, 0.185f })
            lowest = (std::min)(lowest, (b[thigh + 2].at + Apply(b[thigh + 2].turn, ZNVector3(0.0f, (z > 0.15f ? 0.012f : 0.002f) - ankle, z))).y);

        // Arms: loose while walking, driving while running, thrown up and out in the air, one fist down on landing.
        float forward = -ByPace(pace, 0.0f, 27.0f, 58.0f) * s + ByPace(pace, first ? 4.0f : -6.0f, -2.0f, 4.0f);
        float elbow = ByPace(pace, first ? 24.0f : 30.0f, 26.0f - 14.0f * s, 98.0f - 16.0f * s);
        float away = ByPace(pace, 17.0f, 11.0f, 14.0f) + 1.0f * breath * calm;
        forward = Mix(mixed(forward, first ? -48.0f : 150.0f, first ? 20.0f : 34.0f), first ? -62.0f : 58.0f, land);
        elbow = Mix(mixed(elbow, first ? 42.0f : 26.0f, first ? 34.0f : 48.0f), first ? 12.0f : 14.0f, land);
        away = Mix(mixed(away, first ? 34.0f : 12.0f, 74.0f), first ? 48.0f : 6.0f, land);
        const Turn upper = Then(Roll(x * away), Then(Pitch(forward), Yaw(-x * ByPace(pace, 18.0f, 16.0f, 22.0f))));
        b[arm].turn = Then(b[Chest].turn, upper);
        b[arm].at = b[Chest].at + Apply(b[Chest].turn, Grown(arm) - Grown(Chest));
        b[arm + 1].turn = Then(b[arm].turn, Pitch(elbow));
        b[arm + 1].at = b[arm].at + Apply(b[arm].turn, ZNVector3(0.0f, -kUpperArm, 0.0f));
        b[arm + 2].turn = Then(b[arm + 1].turn, Then(Pitch(10.0f), Roll(-x * 6.0f)));
        b[arm + 2].at = b[arm + 1].at + Apply(b[arm + 1].turn, ZNVector3(0.0f, -kForearm, 0.0f));
    }

    // As high as the feet let it. Running, both of them leave the ground for a moment.
    const float hop = ByPace(pace, 0.0f, 0.0f, 0.07f) * std::fabs(std::sin(phase + 0.5f)) * ground;
    const float height = Mix(hop - lowest, 0.95f, air);
    for (Bone& bone : bones)
        bone.at.y += height;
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

// ---- The scarf ------------------------------------------------------------------------------------------

// Each end is a chain of points that falls, is slowed by the air and does not go through the back.
void Hero::MoveScarf(float seconds)
{
    const ZNVector3 low = ToWorld(bones[Hips].at), high = ToWorld(bones[Neck].at);
    for (int t = 0; t < kTails; ++t)
    {
        const float     x = t == 0 ? -0.048f : 0.020f;
        const ZNVector3 knot = ToWorld(bones[Chest].at + Apply(bones[Chest].turn, ZNVector3(x, 1.470f, -0.092f) - Grown(Chest)));
        Link* link = links[t];
        if (!started || (link[0].at - knot).Length() > 1.0f)   // put somewhere else
            for (int i = 0; i < kLinks; ++i)
                link[i].at = link[i].before = knot + ZNVector3(0.0f, -kLink * i, 0.0f);

        const int steps = std::clamp(static_cast<int>(std::ceil(seconds * 120.0f)), 0, 12);
        const float dt = steps ? (std::min)(seconds / steps, 1.0f / 60.0f) : 0.0f;
        for (int step = 0; step < steps; ++step)
        {
            const float now = clock + step * dt;
            for (int i = 1; i < kLinks; ++i)
            {
                // The air stands still, apart from a light wind; behind someone who moves it is stirred up.
                const float wave = now * (5.0f + 1.6f * t) - 0.75f * i + 2.0f * t, stir = 0.5f + 0.9f * velocity.Length();
                const ZNVector3 wind = Apply(Yaw(heading * kDegrees), ZNVector3(0.34f * stir * std::sin(wave), 0.16f * stir * std::sin(1.3f * wave + 1.0f), -0.4f));
                const ZNVector3 speed = (link[i].at - link[i].before) * (1.0f / dt);
                const ZNVector3 push = (wind - speed) * 4.5f + ZNVector3(0.0f, -20.0f, 0.0f);
                link[i].before = link[i].at;
                link[i].at = link[i].at + (speed + push * dt) * dt;
            }
            link[0].at = link[0].before = knot;
            for (int again = 0; again < 6; ++again)
                for (int i = 1; i < kLinks; ++i)
                {
                    const ZNVector3 way = link[i].at - link[i - 1].at;
                    const float     off = 1.0f - kLink / (std::max)(way.Length(), 1e-5f);
                    if (i > 1)
                        link[i - 1].at = link[i - 1].at + way * (0.5f * off);
                    link[i].at = link[i].at - way * ((i > 1 ? 0.5f : 1.0f) * off);
                    const ZNVector3 body = high - low;
                    const float     part = std::clamp(ZNVector3::Dot(link[i].at - low, body) / ZNVector3::Dot(body, body), -0.6f, 0.95f);
                    const ZNVector3 from = link[i].at - (low + body * part);
                    const float     apart = (std::max)(from.Length(), 1e-4f);
                    if (apart < 0.135f)
                        link[i].at = link[i].at + from * ((0.135f - apart) / apart);
                    link[i].at.y = (std::max)(link[i].at.y, feet.y + 0.03f);
                }
        }
    }
    started = true;
}

void Hero::ShowScarf()
{
    for (int t = 0; t < kTails; ++t)
    {
        const Link* link = links[t];
        ZNVector3 across(1.0f, 0.0f, 0.0f);
        for (int i = 0; i < kLinks; ++i)
        {
            const ZNVector3 at = ToLocal(link[i].at);
            ZNVector3 along = ToLocal(link[(std::min)(i + 1, kLinks - 1)].at) - ToLocal(link[(std::max)(i - 1, 0)].at);
            along = along * (1.0f / (std::max)(along.Length(), 1e-5f));
            across = ZNVector3(1.0f, 0.22f * std::sin(0.7f * i + 3.0f * clock + 2.0f * t), 0.0f);
            across = across - along * ZNVector3::Dot(across, along);
            across = across * (1.0f / (std::max)(across.Length(), 1e-5f));
            const ZNVector3 up = ZNVector3::Cross(along, across);
            const float part = static_cast<float>(i) / (kLinks - 1);
            const float half = Mix(0.026f, 0.058f, (std::min)(1.0f, 2.0f * part)) * (t == 0 ? 1.0f : 0.86f);
            const float hollow = 0.022f * std::sin(0.9f * i + 1.7f * t) * (std::min)(1.0f, 3.0f * part);
            for (int k = 0; k < 3; ++k)
            {
                const float     side = static_cast<float>(k - 1);
                const ZNVector3 place = at + across * (side * half) + up * (k == 1 ? hollow : 0.0f) + along * (i == kLinks - 1 ? 0.05f * side : 0.0f);
                ZNVector3 normal = up - across * (side * hollow / half);
                normal = normal * (1.0f / normal.Length());
                for (int face = 0; face < 2; ++face)
                {
                    Vertex& out = tails[t].vertices[(face * kLinks + i) * 3 + k];
                    const float outwards = face == 0 ? 1.0f : -1.0f;
                    out.pos = place + normal * (0.004f * outwards);
                    out.normal = normal * outwards;
                }
            }
        }
        tails[t].mesh->UpdateVertices(tails[t].vertices);
    }
}
