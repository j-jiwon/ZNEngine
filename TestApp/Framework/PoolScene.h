#pragma once
#include "WorldScene.h"

// A swimming pool to walk around in, wade, swim and dive: Resources/Worlds/pool.json. Shallow with
// steps at one end, deep under a board at the other, and a few things that float.
class PoolScene : public WorldScene
{
public:
    PoolScene();

    void Initialize() override;

private:
    void AddRules(ZNSim::Simulation& simulation) override;
    bool RenderPanelControls(ZNSim::Simulation& simulation) override;
};
