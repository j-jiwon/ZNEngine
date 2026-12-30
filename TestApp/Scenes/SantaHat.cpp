#include "SantaHat.h"
#include <algorithm>
#include <cmath>

using namespace ZNFramework;

namespace
{
    constexpr float kTurn = 6.2831853f;
    constexpr int   kAround = 40, kThick = 14, kUp = 22, kBall = 18;   // points of the shapes
    constexpr float kHead = 0.105f, kHigh = 0.17f, kHangs = 0.20f;     // m: its radius, the cone up to the fold, from there to the ball

    // Fur is short curls: bumps that differ everywhere, 0..1.
    float Curls(float a, float b)
    {
        const float one = std::sin(a * 9.0f + 2.1f * std::sin(b * 3.0f)) * std::sin(b * 5.0f + 1.7f * std::sin(a * 7.0f));
        const float two = std::sin(a * 23.0f + 3.0f * std::sin(b * 4.0f)) * std::sin(b * 11.0f + 2.0f * std::sin(a * 13.0f));
        return 0.5f + 0.3f * one + 0.2f * two;
    }

    // A sheet of rows x columns points, closed in both directions when asked for.
    void Sheet(std::vector<uint32_t>& indices, int rows, int columns, bool closed)
    {
        for (int row = 0; row + (closed ? 0 : 1) < rows; ++row)
            for (int column = 0; column < columns; ++column)
            {
                const uint32_t a = row * columns + column, b = row * columns + (column + 1) % columns;
                const uint32_t c = (row + 1) % rows * columns + column, d = (row + 1) % rows * columns + (column + 1) % columns;
                indices.insert(indices.end(), { a, b, c, b, d, c });
            }
    }

    void SmoothNormals(std::vector<Vertex>& vertices, const std::vector<uint32_t>& indices, const std::vector<ZNVector3>& outside)
    {
        for (Vertex& vertex : vertices)
            vertex.normal = ZNVector3();
        for (size_t i = 0; i < indices.size(); i += 3)
        {
            Vertex &a = vertices[indices[i]], &b = vertices[indices[i + 1]], &c = vertices[indices[i + 2]];
            const ZNVector3 normal = ZNVector3::Cross(b.pos - a.pos, c.pos - a.pos);
            a.normal += normal;
            b.normal += normal;
            c.normal += normal;
        }
        for (size_t i = 0; i < vertices.size(); ++i)
        {
            ZNVector3& normal = vertices[i].normal;
            normal = normal.Length() > 1e-12f ? normal.Normalize() : outside[i];
            if (ZNVector3::Dot(normal, outside[i]) < 0.0f)
                normal = normal * -1.0f;
        }
    }
}

void SantaHat::Build(ZNScene& scene, ZNMaterial* felt, ZNMaterial* fur)
{
    Sheet(cone.indices, kUp, kAround, false);
    cone.vertices.resize(kUp * kAround);
    Sheet(rim.indices, kAround * 2, kThick, true);
    rim.vertices.resize(kAround * 2 * kThick);
    Sheet(ball.indices, kBall, kBall * 2, false);
    ball.vertices.resize(kBall * kBall * 2);
    for (Part* part : { &cone, &rim, &ball })
    {
        part->mesh.reset(Platform::CreateMesh());
        part->mesh->Init(part->vertices, part->indices);
        part->object = new ZNGameObject();
        part->object->SetName("Hat");
        part->object->SetMesh(part->mesh.get());
        part->object->SetMaterial(part == &cone ? felt : fur);
        part->object->SetOnlyInMirrors(true);
        part->object->SetBlocksLamps(false);   // it moves all the time, and the snow would look for its shadow
        part->object->SetCastShadow(false);    // nor does anybody see where it comes from
        scene.AddGameObject(part->object);
    }
}

void SantaHat::Update(const ZNCamera& eye, float seconds)
{
    // The head turns with the view, but looks up and down only about half as far.
    const float yaw = eye.GetYaw(), pitch = 0.5f * eye.GetPitch();
    const ZNVector3 ahead(std::sin(yaw) * std::cos(pitch), std::sin(pitch), std::cos(yaw) * std::cos(pitch));
    const ZNVector3 right(std::cos(yaw), 0.0f, -std::sin(yaw));
    const ZNVector3 up = ZNVector3::Cross(ahead, right).Normalize();
    // Worn a little to the back.
    const ZNVector3 axis = (up - ahead * 0.22f).Normalize();
    const Frame head = { eye.GetPosition() - ahead * 0.09f + up * 0.075f, right, axis, ZNVector3::Cross(right, axis).Normalize() };

    // The ball swings from the fold of the cone, and lies on the hat rather than in it.
    const ZNVector3 fold = head.at + head.up * kHigh - head.ahead * 0.02f;
    if (!started || (tip - fold).Length() > 1.0f)
        tip = tipBefore = fold + head.ahead * 0.05f + head.right * 0.15f - head.up * 0.08f;
    started = true;
    constexpr float kStep = 1.0f / 240.0f;
    for (float left = (std::min)(seconds, 0.05f); left > 1e-5f; left -= kStep)
    {
        const float step = (std::min)(left, kStep);
        const ZNVector3 moved = (tip - tipBefore) * std::exp(-3.5f * step);
        tipBefore = tip;
        tip += moved + (ZNVector3(0.0f, -9.81f, 0.0f) + head.right * 2.5f + head.ahead * 1.2f) * (step * step);
        ZNVector3 off = tip - fold;
        if (off.Length() > kHangs)
            tip = fold + off * (kHangs / off.Length());
        const ZNVector3 fromHead = tip - head.at;
        const float high = ZNVector3::Dot(fromHead, head.up);
        const ZNVector3 beside = fromHead - head.up * high;
        const float away = kHead + 0.055f - 0.45f * std::clamp(high, 0.0f, kHigh);
        if (high < kHigh && beside.Length() < away)
            tip = head.at + head.up * high + beside * (away / (std::max)(beside.Length(), 1e-4f));
    }
    Shape(head);
}

void SantaHat::Shape(const Frame& head)
{
    Band(rim, head, kHead, kHead * 1.12f, 0.030f);
    rim.mesh->UpdateVertices(rim.vertices);
    Ball(ball, tip, 0.036f);
    ball.mesh->UpdateVertices(ball.vertices);

    // Along a bent line from the head over the fold to the ball, thinner and thinner.
    const ZNVector3 fold = head.at + head.up * (1.55f * kHigh) - head.ahead * 0.02f;
    std::vector<ZNVector3> outside(cone.vertices.size());
    ZNVector3 side = head.right;
    for (int row = 0; row < kUp; ++row)
    {
        const float t = static_cast<float>(row) / (kUp - 1), s = 1.0f - t;
        const ZNVector3 at = head.at * (s * s) + fold * (2.0f * s * t) + tip * (t * t);
        const ZNVector3 along = ((fold - head.at) * s + (tip - fold) * t).Normalize();
        side = (side - along * ZNVector3::Dot(side, along)).Normalize();
        const ZNVector3 other = ZNVector3::Cross(side, along);
        const float radius = kHead * (1.0f - 0.86f * std::pow(t, 0.85f));
        for (int i = 0; i < kAround; ++i)
        {
            const float angle = kTurn * i / kAround;
            const ZNVector3 out = side * std::cos(angle) + other * std::sin(angle);
            // Folds in the felt, deepest where it bends.
            const float folds = 0.05f * std::sin(3.0f * angle + 9.0f * t) + 0.04f * std::sin(13.0f * t + 2.0f * std::cos(angle));
            const float bend = 4.0f * t * s;
            outside[row * kAround + i] = out;
            cone.vertices[row * kAround + i] = Vertex(at + out * (radius * (1.0f + folds * (0.4f + bend))), ZNVector4(1.0f, 1.0f, 1.0f, 1.0f),
                                                      ZNVector2(static_cast<float>(i) / kAround, t));
        }
    }
    SmoothNormals(cone.vertices, cone.indices, outside);
    cone.mesh->UpdateVertices(cone.vertices);
}

void SantaHat::Band(Part& part, const Frame& place, float across, float along, float thick)
{
    std::vector<ZNVector3> outside(part.vertices.size());
    for (int row = 0; row < kAround * 2; ++row)
    {
        const float angle = kTurn * row / (kAround * 2);
        const ZNVector3 out = place.right * std::sin(angle) + place.ahead * std::cos(angle);
        const ZNVector3 middle = place.at + place.right * (across * std::sin(angle)) + place.ahead * (along * std::cos(angle));
        for (int i = 0; i < kThick; ++i)
        {
            const float around = kTurn * i / kThick;
            const ZNVector3 way = out * std::cos(around) + place.up * (1.15f * std::sin(around));
            outside[row * kThick + i] = way;
            part.vertices[row * kThick + i] = Vertex(middle + way * (thick * (0.85f + 0.32f * Curls(angle, around))), ZNVector4(1.0f, 1.0f, 1.0f, 1.0f),
                                                     ZNVector2(angle / kTurn, around / kTurn));
        }
    }
    SmoothNormals(part.vertices, part.indices, outside);
}

void SantaHat::Ball(Part& part, const ZNVector3& at, float radius)
{
    std::vector<ZNVector3> outside(part.vertices.size());
    for (int row = 0; row < kBall; ++row)
        for (int i = 0; i < kBall * 2; ++i)
        {
            const float down = 0.5f * kTurn * row / (kBall - 1), around = kTurn * i / (kBall * 2);
            const ZNVector3 way(std::sin(down) * std::cos(around), std::cos(down), std::sin(down) * std::sin(around));
            outside[row * kBall * 2 + i] = way;
            const float curls = 1.0f + 0.28f * std::sin(down) * (Curls(around, 2.0f * down) - 0.5f);
            part.vertices[row * kBall * 2 + i] = Vertex(at + way * (radius * curls), ZNVector4(1.0f, 1.0f, 1.0f, 1.0f), ZNVector2(around / kTurn, 2.0f * down / kTurn));
        }
    SmoothNormals(part.vertices, part.indices, outside);
}
