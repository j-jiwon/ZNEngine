#pragma once
#include <ZNFramework.h>
#include <memory>
#include <vector>

// A jointed figure, 1.75 m tall, that walks and runs. Built from capsules and spheres, moved by a few
// sine curves: no model and no recorded animation.
class Mannequin
{
public:
    struct Looks { ZNFramework::ZNMaterial *skin, *hair, *jacket, *trousers, *shoes; };

    // Adds the parts to the scene, which then owns them. The materials stay with the caller.
    void Build(ZNFramework::ZNScene& scene, const Looks& looks);
    void SetVisible(bool visible);

    // Where the feet are and how it moves. `perSecond` > 0 holds each pose, as drawn films do.
    void Update(const ZNFramework::ZNVector3& feet, const ZNFramework::ZNVector3& velocity, bool onGround, float seconds, float perSecond = 0.0f);
    void SetHeading(float radians) { heading = radians; }   // 0 looks along +z, more turns towards +x

private:
    struct Limb { ZNFramework::ZNGameObject *top = nullptr, *middle = nullptr, *end = nullptr; };
    void ApplyPose();

    std::vector<std::unique_ptr<ZNFramework::ZNMesh>> meshes;
    std::vector<ZNFramework::ZNGameObject*>           parts;   // with a mesh
    ZNFramework::ZNGameObject *root = nullptr, *hips = nullptr, *spine = nullptr, *head = nullptr;
    Limb legs[2], arms[2];   // left, right

    float heading = 0.0f;
    float phase = 0.0f;      // of the steps, radians
    float pace = 0.0f;       // 0 stands, 1 walks, 2 runs
    float air = 0.0f;        // 1: off the ground
    float held = 0.0f;       // seconds since the pose changed
    float breath = 0.0f;
};
