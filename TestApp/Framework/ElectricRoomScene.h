#pragma once
#include "WorldScene.h"

// A room with a lamp and its switch, wired to the mains. The current is calculated, so other volts or
// another lamp change how bright it gets. Loaded from Resources/Worlds/electric_room.json.
// L or a click on the switch: light on/off.
class ElectricRoomScene : public WorldScene
{
public:
    ElectricRoomScene();

    void Initialize() override;
    void OnKeyboardEvent(const ZNFramework::KeyboardEvent& event) override;

private:
    void AddRules(ZNSim::Simulation& simulation) override;
    bool RenderPanelControls(ZNSim::Simulation& simulation) override;
    void OnClick(const ZNSim::Object& object) override;
    void Toggle(const std::string& control);
};
