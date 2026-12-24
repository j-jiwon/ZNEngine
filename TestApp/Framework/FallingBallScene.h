#pragma once
#include <ZNFramework.h>
#include "ZNFramework/Scene/ZNWorldView.h"
#include "ZNSim/Simulation.h"
#include <memory>
#include <string>
#include <vector>

// Checks the world, its clock and the physics: a ball dropped next to a 10 m scale and another one
// rolling down a ramp, loaded from Resources/Worlds/falling_ball.json.
// P play/pause, N one step, R back to the start.
class FallingBallScene : public ZNFramework::ZNScene
{
public:
    FallingBallScene();
    ~FallingBallScene() override;

    void Initialize() override;
    void Update(float deltaTime) override;
    void RenderForward() override;
    void OnKeyboardEvent(const ZNFramework::KeyboardEvent& event) override;

private:
    void LoadWorldFile();
    void TogglePlay();
    void RenderSimulationPanel();

    std::unique_ptr<ZNSim::Simulation> simulation;   // null when the world file could not be read
    std::string                        loadError;

    std::unique_ptr<ZNFramework::ZNShader>                shader;
    std::vector<std::unique_ptr<ZNFramework::ZNMaterial>> materials;
    ZNFramework::ZNWorldView                                view;
};
