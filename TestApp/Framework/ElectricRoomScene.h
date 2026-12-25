#pragma once
#include "WorldScene.h"

// A room with a lamp, a heater, a kettle and a toaster, wired to the mains behind one breaker. The
// current is calculated: with too much on at once, the breaker lets go and everything goes out.
// The wires show by their color how much goes through them.
// Loaded from Resources/Worlds/electric_room.json.
// A click on the light switch, a device or the breaker turns it on/off. L does the light as well.
class ElectricRoomScene : public WorldScene
{
public:
    ElectricRoomScene();

    void Initialize() override;
    void OnKeyboardEvent(const ZNFramework::KeyboardEvent& event) override;

private:
    void AddRules(ZNSim::Simulation& simulation) override;
    bool RenderPanelControls(ZNSim::Simulation& simulation) override;
    void OnClick(const ZNSim::World& world, const ZNSim::Object& object) override;
};
