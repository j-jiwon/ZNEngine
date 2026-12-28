#include "Mannequin.h"
#include <algorithm>
#include <cmath>

using namespace ZNFramework;

namespace
{
    constexpr float kPi = 3.14159265f, kDegrees = 57.2957795f;
    constexpr float kThigh = 0.42f, kShin = 0.40f, kAnkle = 0.065f, kHipDrop = 0.04f;   // m
    constexpr float kWalk = 1.6f, kRun = 4.0f;   // m/s

    float Mix(float a, float b, float t) { return a + (b - a) * t; }
    // The value for standing, walking and running.
    float ByPace(float pace, float stand, float walk, float run) { return pace < 1.0f ? Mix(stand, walk, pace) : Mix(walk, run, pace - 1.0f); }
}

void Mannequin::Build(ZNScene& scene, const Looks& looks)
{
    const auto joint = [&](ZNGameObject* parent, ZNVector3 at) {
        ZNGameObject* node = new ZNGameObject();
        node->SetName("Person");
        node->GetTransform().position = at;
        if (parent)
            parent->AddChild(node);
        scene.AddGameObject(node);
        return node;
    };
    const auto add = [&](ZNGameObject* parent, ZNMesh* mesh, ZNMaterial* look, ZNVector3 at, ZNVector3 scale) {
        meshes.emplace_back(mesh);
        mesh->SetMaterial(look);
        ZNGameObject* part = joint(parent, at);
        part->SetMesh(mesh);
        part->SetMaterial(look);
        part->GetTransform().scale = scale;
        parts.push_back(part);
        return part;
    };
    const auto ball = [&](ZNGameObject* parent, ZNMaterial* look, ZNVector3 at, ZNVector3 radii) {
        add(parent, ZNMeshFactory::CreateSphere(1.0f, 24, 32), look, at, radii);
    };
    const auto bone = [&](ZNGameObject* parent, ZNMaterial* look, float radius, float length) {   // hangs down from the joint
        add(parent, ZNMeshFactory::CreateCapsule(radius, 0.5f * length), look, ZNVector3(0.0f, -0.5f * length, 0.0f), ZNVector3(1.0f, 1.0f, 1.0f))
            ->GetTransform().rotation.z = 90.0f;   // capsules lie along x
    };

    root = joint(nullptr, ZNVector3());
    hips = joint(root, ZNVector3(0.0f, 0.92f, 0.0f));
    ball(hips, looks.trousers, ZNVector3(0.0f, -0.01f, 0.0f), ZNVector3(0.160f, 0.13f, 0.116f));
    spine = joint(hips, ZNVector3(0.0f, 0.05f, 0.0f));
    ball(spine, looks.jacket, ZNVector3(0.0f, 0.13f, 0.0f), ZNVector3(0.158f, 0.24f, 0.118f));
    ball(spine, looks.jacket, ZNVector3(0.0f, 0.27f, 0.0f), ZNVector3(0.176f, 0.255f, 0.126f));
    add(spine, ZNMeshFactory::CreateCapsule(0.066f, 0.135f), looks.jacket, ZNVector3(0.0f, 0.415f, 0.0f), ZNVector3(1.0f, 1.0f, 1.0f));   // from shoulder to shoulder
    ball(spine, looks.jacket, ZNVector3(0.0f, 0.49f, -0.03f), ZNVector3(0.095f, 0.06f, 0.09f));   // the hood
    head = joint(spine, ZNVector3(0.0f, 0.52f, 0.0f));
    add(head, ZNMeshFactory::CreateCapsule(0.048f, 0.05f), looks.skin, ZNVector3(0.0f, 0.03f, 0.0f), ZNVector3(1.0f, 1.0f, 1.0f))->GetTransform().rotation.z = 90.0f;
    ball(head, looks.skin, ZNVector3(0.0f, 0.17f, 0.012f), ZNVector3(0.082f, 0.112f, 0.096f));
    ball(head, looks.hair, ZNVector3(0.0f, 0.20f, -0.014f), ZNVector3(0.093f, 0.100f, 0.100f));

    for (int side = 0; side < 2; ++side)
    {
        const float x = side == 0 ? -1.0f : 1.0f;
        Limb& leg = legs[side];
        leg.top = joint(hips, ZNVector3(0.088f * x, -kHipDrop, 0.0f));
        bone(leg.top, looks.trousers, 0.075f, kThigh);
        leg.middle = joint(leg.top, ZNVector3(0.0f, -kThigh, 0.0f));
        bone(leg.middle, looks.trousers, 0.064f, kShin - 0.04f);
        leg.end = joint(leg.middle, ZNVector3(0.0f, -kShin, 0.0f));
        ball(leg.end, looks.shoes, ZNVector3(0.0f, -0.018f, 0.045f), ZNVector3(0.048f, 0.047f, 0.130f));

        Limb& arm = arms[side];
        arm.top = joint(spine, ZNVector3(0.205f * x, 0.42f, 0.0f));
        bone(arm.top, looks.jacket, 0.052f, 0.27f);
        arm.middle = joint(arm.top, ZNVector3(0.0f, -0.27f, 0.0f));
        bone(arm.middle, looks.jacket, 0.046f, 0.21f);
        arm.end = joint(arm.middle, ZNVector3(0.0f, -0.28f, 0.0f));
        ball(arm.end, looks.skin, ZNVector3(0.0f, 0.0f, 0.0f), ZNVector3(0.032f, 0.055f, 0.042f));
    }
    ApplyPose();
}

void Mannequin::SetVisible(bool visible)
{
    for (ZNGameObject* part : parts)
        part->SetVisible(visible);
}

void Mannequin::Update(const ZNVector3& feet, const ZNVector3& velocity, bool onGround, float seconds, float perSecond)
{
    const float speed = std::sqrt(velocity.x * velocity.x + velocity.z * velocity.z);
    if (speed > 0.2f)
        heading += std::remainder(std::atan2(velocity.x, velocity.z) - heading, 2.0f * kPi) * (1.0f - std::exp(-10.0f * seconds));

    const float wanted = speed < kWalk ? speed / kWalk : (std::min)(2.0f, 1.0f + (speed - kWalk) / (kRun - kWalk));
    pace += (wanted - pace) * (1.0f - std::exp(-9.0f * seconds));
    air += ((onGround ? 0.0f : 1.0f) - air) * (1.0f - std::exp(-12.0f * seconds));
    const float stride = ByPace(pace, 0.9f, 1.45f, 2.5f);   // m, with both feet
    phase = std::fmod(phase + 2.0f * kPi * speed / stride * seconds * (1.0f - 0.8f * air), 2.0f * kPi);
    breath = std::fmod(breath + 1.6f * seconds, 2.0f * kPi);

    root->GetTransform().position = feet;
    root->GetTransform().rotation.y = heading * kDegrees;
    held += seconds;
    if (perSecond <= 0.0f || held >= 1.0f / perSecond)
    {
        held = 0.0f;
        ApplyPose();
    }
}

// Angles in degrees: more brings the lower end of a part forward.
void Mannequin::ApplyPose()
{
    const float swing = ByPace(pace, 0.0f, 24.0f, 46.0f), lift = ByPace(pace, 0.0f, 48.0f, 98.0f);
    float reach = 0.0f;
    for (int side = 0; side < 2; ++side)
    {
        const float at = phase + (side == 0 ? 0.0f : kPi);
        float hip = swing * std::sin(at) + ByPace(pace, 0.0f, 3.0f, 12.0f);
        float knee = ByPace(pace, 1.0f, 6.0f, 16.0f) + lift * (std::max)(0.0f, std::cos(at + 0.35f));
        hip = Mix(hip, side == 0 ? 55.0f : -12.0f, 0.8f * air);
        knee = Mix(knee, side == 0 ? 75.0f : 45.0f, 0.8f * air);
        const float shin = hip - knee;   // against the upright
        legs[side].top->GetTransform().rotation.x = hip;
        legs[side].middle->GetTransform().rotation.x = -knee;
        legs[side].end->GetTransform().rotation.x = std::clamp(-shin, -25.0f, 70.0f) * 0.75f;
        reach = (std::max)(reach, kThigh * std::cos(hip / kDegrees) + kShin * std::cos(shin / kDegrees));

        const float outwards = side == 0 ? 1.0f : -1.0f;
        arms[side].top->GetTransform().rotation = ZNVector3(-ByPace(pace, 0.0f, 22.0f, 48.0f) * std::sin(at) - ByPace(pace, 0.0f, 0.0f, 8.0f), 0.0f,
                                                            outwards * (ByPace(pace, 7.0f, 6.0f, 10.0f) + 25.0f * air));
        arms[side].middle->GetTransform().rotation.x = ByPace(pace, 8.0f, 18.0f, 88.0f);
    }
    // As high as the straighter leg lets it. Running, both feet leave the ground for a moment.
    const float hop = ByPace(pace, 0.0f, 0.0f, 0.06f) * std::fabs(std::sin(phase + 0.5f));
    hips->GetTransform().position.y = kAnkle + reach + kHipDrop + hop;
    hips->GetTransform().rotation.y = ByPace(pace, 0.0f, 5.0f, 9.0f) * std::sin(phase);
    const float lean = ByPace(pace, 0.0f, 3.0f, 14.0f);
    spine->GetTransform().rotation = ZNVector3(-lean + 0.6f * std::sin(breath), -ByPace(pace, 0.0f, 10.0f, 20.0f) * std::sin(phase), 0.0f);
    head->GetTransform().rotation = ZNVector3(0.8f * lean, ByPace(pace, 0.0f, 5.0f, 11.0f) * std::sin(phase), 0.0f);
}
