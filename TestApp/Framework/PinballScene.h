#pragma once
#include "WorldScene.h"

// A playable pinball board, loaded from Resources/Worlds/pinball.json. It lies flat and gravity is
// tilted instead. Built at ten times real size with ten times the gravity, which keeps the real pace.
// Seen from above, following the ball, or riding on it (V).
// Z and / flippers (or left and right arrow), hold and release Space to launch.
class PinballScene : public WorldScene
{
public:
    PinballScene();

    void Initialize() override;
    void Update(float deltaTime) override;

private:
    void AddRules(ZNSim::Simulation& simulation) override;
    bool RenderPanelControls(ZNSim::Simulation& simulation) override;
    void Press(const char* control, bool on);
};
