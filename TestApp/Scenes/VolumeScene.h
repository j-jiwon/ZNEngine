#pragma once
#include "WorldScene.h"

// Checks volumes: the same ball dropped into ordinary air, moon gravity, upside-down gravity, water
// and slime, with crates that float or sink. Loaded from Resources/Worlds/volumes.json.
class VolumeScene : public WorldScene
{
public:
    VolumeScene();

    void Initialize() override;

private:
    void AddRules(ZNSim::Simulation& simulation) override;
};
