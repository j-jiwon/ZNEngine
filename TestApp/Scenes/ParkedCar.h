#pragma once
#include <ZNFramework.h>
#include <memory>
#include <vector>

// A small round car of the sixties, of no particular make. Shapes without a model, as with Hero.
class ParkedCar
{
public:
    struct Looks { ZNFramework::ZNMaterial *paint, *roof, *glass, *chrome, *dark, *rubber, *headlight, *tailLight; };

    // Adds the parts to the scene, which then owns them. The materials stay with the caller. `at` is on the ground
    // below its middle, and it looks towards +x.
    void Build(ZNFramework::ZNScene& scene, const Looks& looks, const ZNFramework::ZNVector3& at);
    ZNFramework::ZNVector3 GetHeadlight(int side) const;   // 0 or 1, just before the glass

private:
    ZNFramework::ZNVector3 place;
    std::vector<std::unique_ptr<ZNFramework::ZNMesh>> meshes;
};
