#pragma once
#include "SantaHat.h"
#include "WorldScene.h"
#include "ZNFramework/Graphics/Snowfall.h"

// A street corner at night, as a model on a wooden base: Resources/Worlds/street_corner.json, made by
// Tools/make_street_corner.py. Lit by a street lamp and the headlights of a parked car, whose light is
// blocked by what is in the way. It snows on it, and only on it.
class SnowScene : public WorldScene
{
public:
    SnowScene();

    void Initialize() override;
    void Update(float deltaTime) override;
    void OnKeyboardEvent(const ZNFramework::KeyboardEvent& event) override;

private:
    void AddRules(ZNSim::Simulation& simulation) override;
    void RenderBarExtras() override;
    bool RenderPanelControls(ZNSim::Simulation& simulation) override;

    ZNFramework::ZNVector3 FindLanding(const ZNSim::World& world, const ZNFramework::ZNVector3& eye) override;

    void ParkCar();
    void LeaveTracks(std::vector<ZNFramework::Footstep>& steps, float seconds);   // of the person, with the sound
    ZNFramework::ZNSpotLight* AddSpot(ZNFramework::ZNVector3 position, ZNFramework::ZNVector3 target, ZNFramework::ZNVector3 color,
                                      float inner, float outer, float range);
    void ShowLights();   // what is on, and how bright

    static constexpr float kFirstSnow = 0.06f;   // m, there at the start
    bool  lampOn = true, headlightsOn = true, windowsOn = true;
    float snowing = 1.0f, wind = 0.5f, gusts = 0.5f;   // how much of it, m/s, m/s
    float pilesUp = 6.0f, deep = kFirstSnow;           // cm a minute, m on open ground
    uint64_t lastStep = 0;                             // of the world
    float blowing = 0.0f;                              // s, for the gusts
    // The person's feet.
    ZNFramework::ZNVector3 feet;                       // m, where they were
    float walked = 0.0f, inAir = 0.0f;                 // m since the last step, s
    bool  leftNext = true, stands = false;
    SantaHat hat;                                      // all that is there of the person

    float lampPower = 1.0f, headlightPower = 1.0f, moonlight = 1.0f;

    // Owned by the scene.
    ZNFramework::ZNSpotLight* lamp = nullptr;
    std::vector<ZNFramework::ZNSpotLight*> headlights, windows;

    std::vector<std::unique_ptr<ZNFramework::ZNMesh>>     carMeshes;
    std::vector<std::unique_ptr<ZNFramework::ZNMaterial>> carMaterials;
    ZNFramework::ZNMaterial*                              carGlass[2] = {};   // headlights, tail lights; in carMaterials
    std::unique_ptr<ZNFramework::ZNShader>                carShader;
};
