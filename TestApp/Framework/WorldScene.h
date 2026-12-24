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
    // What has this look is one LED that goes on when touched. `off` is its color without light.
    void AddLedLook(const char* look, ZNFramework::ZNVector4 off, const ZNFramework::TouchGlow& glow);
    // Sets rows of LEDs into the top of what has this look, which AddLook() gave it.
    void AddLeds(const char* look, ZNFramework::ZNVector4 off, const ZNFramework::TouchGlow& glow);
    void AddBallLook(const char* look);   // striped, so that rolling shows

    std::unique_ptr<ZNSim::Simulation> simulation;   // null when the world file could not be read

private:
    ZNFramework::ZNMaterial* CreateLedMaterial(ZNFramework::ZNVector4 off);
    void TogglePlay();
    void RenderSimulationPanel();
    void RenderVolumeControls();

    std::string worldFile;
    std::string loadError;
    std::unique_ptr<ZNFramework::ZNShader>                shader;
    std::unique_ptr<ZNFramework::ZNShader>                volumeShader;
    std::unique_ptr<ZNFramework::ZNShader>                waterShader;
    std::vector<std::unique_ptr<ZNFramework::ZNMaterial>> materials;
    ZNFramework::ZNMaterial*                              ledTexture = nullptr;   // in materials; the others borrow it
    ZNFramework::ZNWorldView                              view;
};
