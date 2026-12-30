#pragma once
#include <ZNFramework.h>
#include <memory>
#include <vector>

// A Santa hat on the head of somebody who cannot be seen. It is only there in mirrors, and its tip swings.
// Shapes without a model.
class SantaHat
{
public:
    // Adds the parts to the scene, which then owns them. The materials stay with the caller.
    void Build(ZNFramework::ZNScene& scene, ZNFramework::ZNMaterial* felt, ZNFramework::ZNMaterial* fur);
    void Update(const ZNFramework::ZNCamera& eye, float seconds);

private:
    struct Part
    {
        std::unique_ptr<ZNFramework::ZNMesh> mesh;
        ZNFramework::ZNGameObject*           object = nullptr;
        std::vector<ZNFramework::Vertex>     vertices;
        std::vector<uint32_t>                indices;
    };
    struct Frame { ZNFramework::ZNVector3 at, right, up, ahead; };

    void Shape(const Frame& head);                  // cone, rim and ball
    static void Band(Part& part, const Frame& place, float across, float along, float thick);   // of fur
    static void Ball(Part& part, const ZNFramework::ZNVector3& at, float radius);

    Part cone, rim, ball;
    ZNFramework::ZNVector3 tip, tipBefore;          // where the ball is and was
    bool started = false;
};
