#pragma once
#include "WorldScene.h"

// Checks the world, its clock and the physics: a ball dropped next to a 10 m scale and another one
// rolling down a ramp, loaded from Resources/Worlds/falling_ball.json.
class FallingBallScene : public WorldScene
{
public:
    FallingBallScene();

    void Initialize() override;

private:
    void AddRules(ZNSim::Simulation& simulation) override;
    bool RenderPanelControls(ZNSim::Simulation& simulation) override;
};
