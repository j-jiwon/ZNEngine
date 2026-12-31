#include "ParkedCar.h"
#include "Wrap.h"
#include <algorithm>
#include <cmath>
#include <utility>

using namespace ZNFramework;

namespace
{
    // Metres. x to its side, y up, z ahead.
    constexpr float kCell = 0.016f;                               // how fine the body is
    constexpr float kAxle = 1.17f, kTrack = 0.68f, kWheel = 0.305f, kArch = 0.355f;
    constexpr float kLampX = 0.565f, kLampY = 0.705f, kLampZ = 1.905f;
    constexpr float kTailY = 0.70f, kTailZ = -1.90f;
    constexpr float kBelt = 0.80f, kRoof = 1.40f;                 // where the glass house starts and ends
    constexpr float kTurn = 6.2831853f;

    float Smooth(float t) { t = std::clamp(t, 0.0f, 1.0f); return t * t * (3.0f - 2.0f * t); }
    float Melt(float a, float b, float over)
    {
        const float h = (std::max)(over - std::fabs(a - b), 0.0f) / over;
        return (std::min)(a, b) - 0.25f * h * h * over;
    }
    float Within(float a, float b, float over) { return -Melt(-a, -b, over); }

    // Two distances at a right angle to each other, with a round edge.
    float Rounded(float a, float b, float round)
    {
        a += round;
        b += round;
        return std::hypot((std::max)(a, 0.0f), (std::max)(b, 0.0f)) + (std::min)((std::max)(a, b), 0.0f) - round;
    }
    float Rod(const ZNVector3& p, const ZNVector3& a, const ZNVector3& b, float radius)
    {
        const ZNVector3 along = b - a;
        const float t = std::clamp(ZNVector3::Dot(p - a, along) / along.LengthSq(), 0.0f, 1.0f);
        return (p - a - along * t).Length() - radius;
    }

    float HouseHalf(float y) { return 0.675f - 0.23f * (y - kBelt) - 0.10f * (y - kBelt) * (y - kBelt); }
    float HouseFront(float y) { return 0.66f - 0.72f * (y - kBelt); }
    float HouseBack(float y) { return -1.24f + 0.62f * (y - kBelt) + 0.25f * (y - kBelt) * (y - kBelt); }

    // Above 0 inside of a window: side, front and back.
    float Windows(const ZNVector3& p)
    {
        const float x = std::fabs(p.x), y = p.y, half = HouseHalf(y), front = HouseFront(y), back = HouseBack(y);
        const float high = (std::min)(y - 0.905f, 1.275f - y);
        if (high < -0.05f)
            return -1.0f;
        float side = -1.0f;
        if (x > half - 0.05f)
        {
            const float door = Within(-(std::min)(front - 0.115f - p.z, p.z + 0.31f), -high, 0.06f);
            const float rear = Within(-(std::min)(-0.38f - p.z, p.z - back - 0.13f), -high, 0.09f);
            side = -(std::min)(door, rear);
        }
        const float across = Within(x - half + 0.085f, -(std::min)(y - 0.90f, 1.29f - y), 0.09f);
        const float screen = p.z > front - 0.10f || p.z < back + 0.10f ? -across : -1.0f;
        return (std::max)(side, screen);
    }

    float Body(const ZNVector3& p)
    {
        const float x = std::fabs(p.x), y = p.y, z = p.z;
        // The lower body: round corners seen from above, lower towards both ends, and narrower at the bottom.
        const float narrow = 0.05f * Smooth((0.55f - y) / 0.35f) + 0.05f * Smooth((std::fabs(z) - 1.0f) / 0.9f);
        const float plan = Rounded(x - 0.775f + narrow, std::fabs(z) - 1.86f - 0.02f * (1.0f - x * x * 2.2f), 0.30f);
        const float top = 0.845f - 0.075f * Smooth((z - 0.7f) / 1.3f) - 0.055f * Smooth((-z - 1.1f) / 0.9f) - 0.05f * x * x;
        float all = Rounded(plan, (std::max)(y - top, 0.27f + 0.03f * Smooth((std::fabs(z) - 1.4f) / 0.5f) - y), 0.12f);
        // Fenders that end in the lamps.
        const ZNVector3 q(x, y, z);
        const float fender = Within(Rod(q, ZNVector3(0.555f, kLampY, 1.90f), ZNVector3(0.615f, 0.665f, 0.72f), 0.142f), z - 1.895f, 0.04f);
        const float haunch = Within(Rod(q, ZNVector3(0.60f, 0.690f, -0.80f), ZNVector3(0.585f, kTailY, -1.95f), 0.125f), -1.890f - z, 0.05f);
        all = Melt(all, fender, 0.09f);
        all = Melt(all, haunch, 0.12f);
        // A bulge along the hood.
        all = Melt(all, Rod(q, ZNVector3(0.0f, 0.735f, 1.62f), ZNVector3(0.0f, 0.785f, 0.5f), 0.075f), 0.16f);

        const float slant = std::sqrt(1.0f + 0.72f * 0.72f);
        float house = Within((z - HouseFront(y)) / slant, (HouseBack(y) - z) / 1.25f, 0.12f);
        house = Within(house, (x - HouseHalf(y)) / 1.04f, 0.16f);
        house = Within(house, y - kRoof + 0.10f * x * x + 0.045f * (z + 0.25f) * (z + 0.25f), 0.13f);
        house = (std::max)(house, 0.6f - y);
        all = Melt(all, house, 0.05f);

        // Arches with a lip, and wells for the wheels.
        const float wheel = std::hypot(std::fabs(z) - kAxle, y - 0.315f);
        const float lip = (std::max)(std::fabs(wheel - kArch) - 0.028f, (std::max)(x - 0.795f, 0.60f - x));
        all = Melt(all, (std::max)(lip, 0.27f - y), 0.04f);
        all = -Melt(-all, (std::max)(wheel - kArch, 0.46f - x), 0.012f);
        if (const float glass = Windows(p); glass > 0.0f)
            all += 0.010f * Smooth(glass / 0.012f);
        return all;
    }

    float Dark(const ZNVector3& p)   // wells, sills and the mouth
    {
        const float x = std::fabs(p.x);
        const float well = (std::min)(kArch + 0.006f - std::hypot(std::fabs(p.z) - kAxle, p.y - 0.315f), x - 0.44f);
        const float mouth = p.z > 1.6f ? 0.075f - Rounded(x - 0.33f + 0.075f, std::fabs(p.y - 0.60f) - 0.0f, 0.0f) : -1.0f;
        return (std::max)((std::max)(well, 0.325f - p.y), mouth);
    }

    struct Pile
    {
        std::vector<Vertex> vertices;
        std::vector<uint32> indices;

        void Add(const ZNVector3& at, const ZNVector3& normal) { vertices.push_back(Vertex(at, ZNVector4(1, 1, 1, 1), ZNVector2(at.x, at.z), normal)); }

        void Take(const Surface& surface, const std::vector<uint32>& triangles)
        {
            std::vector<uint32> moved(surface.at.size(), UINT32_MAX);
            for (const uint32 i : triangles)
            {
                if (moved[i] == UINT32_MAX)
                {
                    moved[i] = static_cast<uint32>(vertices.size());
                    Add(surface.at[i], surface.normals[i]);
                }
                indices.push_back(moved[i]);
            }
        }

        // A round bar along points, `tall` times as high as it is thick.
        void Bar(const std::vector<ZNVector3>& path, float radius, bool closed = false, float tall = 1.0f)
        {
            constexpr int kSides = 10;
            const int n = static_cast<int>(path.size()), rings = closed ? n : n + 2;   // the ends go to a point
            const uint32 first = static_cast<uint32>(vertices.size());
            for (int ring = 0; ring < rings; ++ring)
            {
                const int i = closed ? ring : std::clamp(ring - 1, 0, n - 1);
                const ZNVector3 along = (path[closed ? (i + 1) % n : (std::min)(i + 1, n - 1)] - path[closed ? (i + n - 1) % n : (std::max)(i - 1, 0)]).Normalize();
                const ZNVector3 side = ZNVector3::Cross(std::fabs(along.y) > 0.95f ? ZNVector3(1, 0, 0) : ZNVector3(0, 1, 0), along).Normalize();
                const ZNVector3 up = ZNVector3::Cross(along, side);
                const bool end = !closed && (ring == 0 || ring == rings - 1);
                for (int k = 0; k < kSides; ++k)
                {
                    const float angle = kTurn * k / kSides;
                    const ZNVector3 out = side * std::cos(angle) + up * std::sin(angle);
                    const ZNVector3 off = side * (radius * std::cos(angle)) + up * (radius * tall * std::sin(angle));
                    const ZNVector3 cap = along * (ring == 0 ? -1.0f : 1.0f);
                    Add(path[i] + (end ? cap * (0.6f * radius) + off * 0.05f : off), end ? cap : out);
                }
            }
            for (int ring = 0; ring + (closed ? 0 : 1) < rings; ++ring)
                for (int k = 0; k < kSides; ++k)
                {
                    const uint32 a = first + ring * kSides + k, b = first + ring * kSides + (k + 1) % kSides;
                    const uint32 c = first + (ring + 1) % rings * kSides + k, d = first + (ring + 1) % rings * kSides + (k + 1) % kSides;
                    Face(a, b, d);
                    Face(a, d, c);
                }
        }

        // Round around an axis: (away from it, along it), from one end to the other.
        void Turned(const ZNVector3& at, const ZNVector3& axis, const std::vector<ZNVector2>& profile, int around = 40)
        {
            const ZNVector3 side = ZNVector3::Cross(axis, ZNVector3(0, 1, 0)).Normalize(), up = ZNVector3::Cross(side, axis);
            const int n = static_cast<int>(profile.size());
            for (int i = 0; i + 1 < n; ++i)   // every step has its own points, smooth where it bends only a little
            {
                const auto steep = [&](int k) {
                    k = std::clamp(k, 0, n - 2);
                    const ZNVector2 d(profile[k + 1].x - profile[k].x, profile[k + 1].y - profile[k].y);
                    const float length = (std::max)(std::hypot(d.x, d.y), 1e-6f);
                    return ZNVector2(d.y / length, -d.x / length);
                };
                const ZNVector2 own = steep(i);
                const uint32 first = static_cast<uint32>(vertices.size());
                for (int end = 0; end < 2; ++end)
                {
                    const ZNVector2 other = steep(end ? i + 1 : i - 1);
                    const bool smooth = own.x * other.x + own.y * other.y > 0.6f;
                    const float nx = smooth ? own.x + other.x : own.x, ny = smooth ? own.y + other.y : own.y;
                    for (int k = 0; k < around; ++k)
                    {
                        const float angle = kTurn * k / around;
                        const ZNVector3 out = side * std::cos(angle) + up * std::sin(angle);
                        Add(at + out * profile[i + end].x + axis * profile[i + end].y, (out * nx + axis * ny).Normalize());
                    }
                }
                for (int k = 0; k < around; ++k)
                {
                    const uint32 a = first + k, b = first + (k + 1) % around;
                    Face(a, b, b + around);
                    Face(a, b + around, a + around);
                }
            }
        }

    private:
        // Its front is where the normals point.
        void Face(uint32 a, uint32 b, uint32 c)
        {
            const ZNVector3 normal = ZNVector3::Cross(vertices[b].pos - vertices[a].pos, vertices[c].pos - vertices[a].pos);
            const bool turned = ZNVector3::Dot(normal, vertices[a].normal + vertices[b].normal + vertices[c].normal) < 0.0f;
            indices.insert(indices.end(), { a, turned ? c : b, turned ? b : c });
        }
    };

    // Lines drawn on the body: points near it are moved onto it.
    std::vector<ZNVector3> OnBody(const std::vector<ZNVector3>& corners, bool closed = false, float above = 0.0f)
    {
        std::vector<ZNVector3> path;
        const size_t n = corners.size();
        for (size_t i = 0; i + (closed ? 0 : 1) < n; ++i)
        {
            const ZNVector3 a = corners[i], b = corners[(i + 1) % n];
            const int steps = (std::max)(1, static_cast<int>((b - a).Length() / 0.03f));
            for (int k = 0; k < steps; ++k)
                path.push_back(a + (b - a) * (static_cast<float>(k) / steps));
        }
        if (!closed)
            path.push_back(corners.back());
        for (ZNVector3& p : path)
            for (int again = 0; again < 5; ++again)
            {
                constexpr float e = 0.003f;
                const auto along = [&](const ZNVector3& way) { return Body(p + way * e) - Body(p - way * e); };
                const ZNVector3 normal = ZNVector3(along(ZNVector3(1, 0, 0)), along(ZNVector3(0, 1, 0)), along(ZNVector3(0, 0, 1)));
                p = p - normal * ((Body(p) - above) / (std::max)(normal.Length(), 1e-6f));
            }
        return path;
    }

    // Around a window: where Windows() is 0, found from a point in it.
    std::vector<ZNVector3> AroundWindow(const ZNVector3& middle, const ZNVector3& across)
    {
        std::vector<ZNVector3> corners;
        constexpr int kPoints = 72;
        for (int i = 0; i < kPoints; ++i)
        {
            const float angle = kTurn * i / kPoints;
            const ZNVector3 way = across * std::cos(angle) + ZNVector3(0, 1, 0) * std::sin(angle);
            const auto at = [&](float far) {
                ZNVector3 p = middle + way * far;
                // Onto the slanted side it belongs to.
                if (std::fabs(across.z) > 0.5f)
                    p.x = std::copysign(HouseHalf(p.y), middle.x);
                else
                    p.z = middle.z > 0.0f ? HouseFront(p.y) : HouseBack(p.y);
                return p;
            };
            float in = 0.0f, out = 1.0f;
            for (float far = 0.02f; far < 1.0f; far += 0.02f)
                if (Windows(at(far)) <= 0.0f) { out = far; break; } else in = far;
            for (int half = 0; half < 12; ++half)
                (Windows(at(0.5f * (in + out))) > 0.0f ? in : out) = 0.5f * (in + out);
            corners.push_back(at(out));
        }
        return corners;
    }
}

ZNVector3 ParkedCar::GetHeadlight(int side) const { return place + ZNVector3(kLampZ + 0.10f, kLampY + 0.02f, side ? -kLampX : kLampX); }

void ParkedCar::Build(ZNScene& scene, const Looks& looks, const ZNVector3& at)
{
    place = at;
    Surface body = Wrap(ZNVector3(-0.86f, 0.20f, -2.02f), ZNVector3(0.86f, 1.47f, 2.02f), kCell, Body);
    std::vector<uint32> rest = std::move(body.triangles);
    Pile paint, roof, glass, chrome, dark, rubber, headlight, tailLight;
    glass.Take(body, CutOut(body, rest, Windows));
    dark.Take(body, CutOut(body, rest, Dark));
    roof.Take(body, CutOut(body, rest, [](const ZNVector3& p) { return p.y - 1.305f; }));
    paint.Take(body, rest);

    const auto point = [](float x, float y, float z) { return ZNVector3(x, y, z); };
    const ZNVector3 ahead(0, 0, 1);
    for (const float s : { -1.0f, 1.0f })
    {
        // Seams of the door, the hood and the trunk.
        dark.Bar(OnBody({ point(0.80f * s, 0.855f, 0.55f), point(0.80f * s, 0.62f, 0.53f), point(0.80f * s, 0.355f, 0.47f), point(0.80f * s, 0.345f, -0.31f), point(0.80f * s, 0.60f, -0.345f), point(0.76f * s, 0.855f, -0.345f) }), 0.0045f);
        dark.Bar(OnBody({ point(0.0f, 0.90f, 0.79f), point(0.44f * s, 0.88f, 0.74f), point(0.45f * s, 0.86f, 1.20f), point(0.37f * s, 0.80f, 1.74f), point(0.0f, 0.76f, 1.83f) }), 0.0045f);
        dark.Bar(OnBody({ point(0.0f, 0.88f, -1.33f), point(0.44f * s, 0.86f, -1.32f), point(0.42f * s, 0.80f, -1.76f), point(0.38f * s, 0.55f, -1.92f), point(0.0f, 0.54f, -1.95f) }), 0.0045f);
        // Bright lines: along the side, around the windows, the roof's edge.
        chrome.Bar(OnBody({ point(0.80f * s, 0.605f, 0.77f), point(0.80f * s, 0.60f, 0.0f), point(0.80f * s, 0.595f, -0.77f) }, false, 0.002f), 0.0085f);
        chrome.Bar(AroundWindow(point(0.62f * s, 1.09f, 0.03f), ahead), 0.0085f, true);
        chrome.Bar(AroundWindow(point(0.62f * s, 1.09f, -0.66f), ahead), 0.0085f, true);
        chrome.Bar({ point(0.765f * s, 0.735f, -0.13f), point(0.800f * s, 0.742f, -0.15f), point(0.800f * s, 0.742f, -0.25f), point(0.765f * s, 0.735f, -0.27f) }, 0.009f);   // handle

        // Lamps: a bright ring around a dome of glass.
        const ZNVector3 lamp(kLampX * s, kLampY, kLampZ - 0.02f), tail(0.585f * s, kTailY, kTailZ + 0.02f);
        chrome.Turned(lamp, ahead, { { 0.134f, -0.02f }, { 0.136f, 0.010f }, { 0.128f, 0.028f }, { 0.112f, 0.030f }, { 0.104f, 0.012f } });
        headlight.Turned(lamp, ahead, { { 0.106f, 0.012f }, { 0.095f, 0.029f }, { 0.072f, 0.044f }, { 0.040f, 0.053f }, { 0.0f, 0.056f } });
        chrome.Turned(tail, ahead * -1.0f, { { 0.080f, -0.02f }, { 0.082f, 0.012f }, { 0.074f, 0.022f }, { 0.062f, 0.012f } }, 28);
        tailLight.Turned(tail, ahead * -1.0f, { { 0.064f, 0.012f }, { 0.052f, 0.032f }, { 0.028f, 0.044f }, { 0.0f, 0.048f } }, 28);

        // Bumpers stand a little off, with two upright horns.
        for (const float end : { -1.0f, 1.0f })
            chrome.Bar({ point(0.30f * s, 0.36f, 2.035f * end), point(0.30f * s, 0.42f, 2.045f * end), point(0.30f * s, 0.50f, 2.030f * end) }, 0.022f);
        // Mirror and wiper.
        chrome.Bar({ point(0.69f * s, 0.86f, 0.56f), point(0.76f * s, 0.93f, 0.57f) }, 0.008f);
        chrome.Turned(point(0.775f * s, 0.955f, 0.56f), ahead, { { 0.0f, -0.012f }, { 0.050f, -0.010f }, { 0.060f, 0.004f }, { 0.045f, 0.022f }, { 0.0f, 0.032f } }, 24);
        const float x = s < 0.0f ? -0.50f : 0.06f;
        dark.Bar({ point(x, 0.905f, 0.600f), point(x + 0.42f, 0.945f, 0.572f) }, 0.007f);

        // Wheels: tyre, a ring of steel in the color of the roof, and a cap.
        for (const float end : { -1.0f, 1.0f })
        {
            const ZNVector3 hub(kTrack * s, kWheel, kAxle * end), out(s, 0, 0);
            rubber.Turned(hub, out, { { 0.19f, -0.085f }, { 0.28f, -0.085f }, { 0.300f, -0.070f }, { kWheel, -0.045f }, { kWheel, 0.045f }, { 0.300f, 0.068f }, { 0.284f, 0.082f }, { 0.235f, 0.086f }, { 0.200f, 0.074f } }, 56);
            roof.Turned(hub, out, { { 0.202f, 0.076f }, { 0.192f, 0.080f }, { 0.180f, 0.050f }, { 0.150f, 0.030f }, { 0.128f, 0.046f }, { 0.0f, 0.046f } }, 56);
            chrome.Turned(hub, out, { { 0.122f, 0.044f }, { 0.118f, 0.060f }, { 0.090f, 0.078f }, { 0.046f, 0.088f }, { 0.040f, 0.096f }, { 0.0f, 0.100f } }, 40);
            dark.Turned(hub, out, { { 0.0f, -0.084f }, { 0.19f, -0.084f } }, 24);
        }
    }
    for (const float end : { -1.0f, 1.0f })
    {
        std::vector<ZNVector3> bumper;
        for (int i = -20; i <= 20; ++i)
        {
            const float t = i / 20.0f, angle = 1.35f * t;   // flat across the middle, around the corners at the ends
            bumper.push_back(point(0.80f * std::copysign(std::pow(std::fabs(std::sin(angle)) / std::sin(1.35f), 0.92f), t), 0.425f, end * (1.66f + 0.355f * std::pow(std::cos(angle), 0.35f))));
        }
        chrome.Bar(bumper, 0.030f, false, 1.5f);
        const float z = end > 0.0f ? 2.055f : -2.055f;   // plates without a number
        roof.Bar({ point(-0.17f, 0.425f, z), point(0.17f, 0.425f, z) }, 0.012f, false, 4.2f);
    }
    chrome.Bar(OnBody({ point(-0.375f, 0.60f, 1.9f), point(-0.31f, 0.675f, 1.9f), point(0.31f, 0.675f, 1.9f), point(0.375f, 0.60f, 1.9f), point(0.31f, 0.525f, 1.9f), point(-0.31f, 0.525f, 1.9f) }, true), 0.011f, true);
    for (int i = -2; i <= 2; ++i)
        chrome.Bar(OnBody({ point(-0.36f + 0.045f * std::abs(i), 0.60f + 0.026f * i, 1.9f), point(0.36f - 0.045f * std::abs(i), 0.60f + 0.026f * i, 1.9f) }), 0.0055f);
    chrome.Bar(AroundWindow(point(0.0f, 1.09f, 0.45f), ZNVector3(1, 0, 0)), 0.0085f, true);
    chrome.Bar(AroundWindow(point(0.0f, 1.09f, -1.05f), ZNVector3(1, 0, 0)), 0.0085f, true);

    const auto show = [&](Pile& pile, ZNMaterial* look, const char* name)
    {
        for (Vertex& vertex : pile.vertices)   // from ahead = z to ahead = x
        {
            vertex.pos = place + ZNVector3(vertex.pos.z, vertex.pos.y, -vertex.pos.x);
            vertex.normal = ZNVector3(vertex.normal.z, vertex.normal.y, -vertex.normal.x);
        }
        meshes.emplace_back(Platform::CreateMesh());
        meshes.back()->Init(pile.vertices, pile.indices);
        ZNGameObject* object = new ZNGameObject();
        object->SetName(name);
        object->SetMesh(meshes.back().get());
        object->SetMaterial(look);
        scene.AddGameObject(object);
    };
    show(paint, looks.paint, "Car_paint");
    show(roof, looks.roof, "Car_roof");
    show(glass, looks.glass, "Car_glass");
    show(chrome, looks.chrome, "Car_chrome");
    show(dark, looks.dark, "Car_dark");
    show(rubber, looks.rubber, "Car_tyres");
    show(headlight, looks.headlight, "Car_headlights");
    show(tailLight, looks.tailLight, "Car_tail_lights");
}
