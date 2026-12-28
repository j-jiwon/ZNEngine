#pragma once
#include "Mannequin.h"
#include "WorldScene.h"
#include "ZNFramework/Graphics/StyleDoors.h"

// Empty ground with a row of doors: Resources/Worlds/doors.json. Whoever goes through one is in the other
// style, as it is or drawn like a comic, and what is halfway through is half of each.
class StyleDoorScene : public WorldScene
{
public:
    StyleDoorScene();

    void Initialize() override;
    void Update(float deltaTime) override;

private:
    void AddRules(ZNSim::Simulation& simulation) override;
    bool RenderPanelControls(ZNSim::Simulation& simulation) override;
    void FindDoors();
    void KeepBehind(const ZNFramework::ZNVector3& person);

    Mannequin               figure;
    ZNFramework::StyleDoors style;
    bool                    personDrawn = false;
    int                     entered = -1;       // door the person went through and the camera did not yet
    ZNFramework::ZNVector3  person, eye;        // one frame ago
    double                  time = 0.0;         // of the world, one frame ago
    bool                    twelve = true;      // drawn, it moves 12 times a second
};
