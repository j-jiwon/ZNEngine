#pragma once
#include "CloudAbove.h"
#include "Hero.h"
#include "WorldScene.h"
#include "ZNFramework/Graphics/StyleDoors.h"

// Empty ground with a row of doors: Resources/Worlds/doors.json. Whoever goes through one is in the other
// style, by turns as it is, a comic and a sketch, and what is halfway through is half of each.
class StyleDoorScene : public WorldScene
{
public:
    StyleDoorScene();

    void Initialize() override;
    void Update(float deltaTime) override;

private:
    void AddRules(ZNSim::Simulation& simulation) override;
    void OnKeyboardEvent(const ZNFramework::KeyboardEvent& event) override;
    void RenderBarExtras() override;
    bool RenderPanelControls(ZNSim::Simulation& simulation) override;
    void FindDoors();
    void ShowWeather(const ZNSim::Object& object, const ZNFramework::ZNVector3& feet, float seconds);
    void KeepBehind(const ZNFramework::ZNVector3& person);

    Hero                    figure;
    CloudAbove              above;              // the weather of the person alone
    ZNFramework::ZNPointLight* glow = nullptr;  // of its sun or its lightning
    float                   untilRain = 0.0f;   // s, until the sound of rain goes on
    ZNFramework::StyleDoors style;
    ZNFramework::DrawingStyle personStyle = ZNFramework::DrawingStyle::Real;   // where the person is
    int                     entered = -1;       // door the person went through and the camera did not yet
    ZNFramework::ZNVector3  person, eye;        // one frame ago
    double                  time = 0.0;         // of the world, one frame ago
    bool                    marks = true;       // echoes, speed lines and sounds in the comic
    bool                    fewPoses = true;    // drawn, the person moves only several times a second
};
