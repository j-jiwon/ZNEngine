#pragma once
#include <ZNFramework.h>
#include "ZNFramework/Scene/ZNWorldView.h"
#include "ZNSim/Simulation.h"
#include <memory>
#include <string>
#include <vector>

// A scene that shows a simulated world from Resources/Worlds. Derived scenes set up the camera, light
// and looks, and choose the rules; playing, stepping, resetting and reloading are handled here.
// P play/pause, N one step, R back to the start.
class WorldScene : public ZNFramework::ZNScene
{
public:
    explicit WorldScene(std::string worldFile);
    ~WorldScene() override;

    void Update(float deltaTime) override;
    void RenderForward() override;
    void OnKeyboardEvent(const ZNFramework::KeyboardEvent& event) override;

protected:
    virtual void AddRules(ZNSim::Simulation& simulation) = 0;
    virtual void RenderPanelControls(ZNSim::Simulation& simulation) {}

    void LoadWorldFile();
    void AddLook(const char* look, ZNFramework::ZNVector4 color, float roughness, float metallic = 0.0f);
    void AddVolumeLook(const char* look, ZNFramework::ZNVector4 color);   // see-through, by alpha
    void AddWaterLook(const char* look, ZNFramework::ZNVector4 color);    // for volumes with waves
    void AddBallLook(const char* look);   // striped, so that rolling shows

    std::unique_ptr<ZNSim::Simulation> simulation;   // null when the world file could not be read

private:
    void TogglePlay();
    void RenderSimulationPanel();
    void RenderVolumeControls();

    std::string worldFile;
    std::string loadError;
    std::unique_ptr<ZNFramework::ZNShader>                shader;
    std::unique_ptr<ZNFramework::ZNShader>                volumeShader;
    std::unique_ptr<ZNFramework::ZNShader>                waterShader;
    std::vector<std::unique_ptr<ZNFramework::ZNMaterial>> materials;
    ZNFramework::ZNWorldView                              view;
};
