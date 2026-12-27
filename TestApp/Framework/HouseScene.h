#pragma once
#include "WorldScene.h"

// A two-storey house for two families, with its water pipes and electric devices: the Duplex Apartment
// (Docs/THIRD_PARTY_LICENSES.md), made into Resources/Worlds/duplex.json by Tools/import_duplex.py.
// Water runs from the street through the pipes to open taps and down the drains; beads show it.
// A click on a tap turns it on: cold, both, hot, off. The basin below fills up; a click into it takes
// the plug out or puts it back. A click on a toilet flushes it.
// Electricity comes from the street to a breaker panel per family. Lights, their switches, outlets and
// machines go on and off with a click; an outlet then has a heater plugged in. The color of a wire
// shows its load. A click on a panel puts breakers back that let go, or switches the family off.
// V: walk through it, up the stairs as well. The doors are taken out meanwhile, as they cannot open.
// X: walls see-through or solid. L: night. The panel hides storeys, furniture and each kind of pipe.
class HouseScene : public WorldScene
{
public:
    HouseScene();

    void Initialize() override;
    void Update(float deltaTime) override;
    void OnKeyboardEvent(const ZNFramework::KeyboardEvent& event) override;

private:
    float GetTopSpeed() const override { return 20.0f; }   // a bath takes minutes
    void AddRules(ZNSim::Simulation& simulation) override;
    bool OnClickRay(const ZNSim::World& world, const ZNFramework::ZNVector3& eye, const ZNFramework::ZNVector3& way) override;
    bool RenderPanelControls(ZNSim::Simulation& simulation) override;
    bool RenderCircuit(ZNSim::Simulation& simulation) override { return false; }   // see RenderPower()
    void RenderBarExtras() override;
    void OnView(View view) override;
    void ShowHouse(Showing showing);
    void ShowPart(size_t index, bool shown);
    bool RenderWater(ZNSim::Simulation& simulation);
    bool RenderPower(ZNSim::Simulation& simulation);
    void RenderView();
    void ChooseFamily(const char* heading);
    void ClickPanel(const ZNSim::World& world, const std::string& family);
    void FindFamilies(const ZNSim::World& world);
    void ApplyDaylight();

    // Something with taps, or a toilet. Indices into World::GetPlumbing(), -1 where there is none.
    struct Fixture
    {
        std::string name, room, title;   // the last two are for people: "Bathroom 2", "Washbasin 1"
        int  main = -1;   // that its water comes from: one per family
        int  cold = -1, hot = -1, cistern = -1, basin = -1;
        ZNFramework::ZNVector3 position;   // where the water comes out
    };
    void FindFixtures(const ZNSim::World& world);

    // What one family's electricity is made of. Indices into World::GetCircuit().
    struct Family
    {
        std::string name;
        std::vector<int> sources, breakers;
        std::vector<int> ordinary;   // breakers of outlets and lights
        std::vector<int> plugged;    // loads that stand for what is put into an outlet
        struct Device
        {
            int control = -1, load = -1;   // the switch, and what it works
            std::string room, title;
        };
        std::vector<Device> devices;
        std::unordered_map<int, std::string> titles;   // of the breakers: the room that hangs on each, or the machine
    };
    // Found when a world is made: too slow for every frame, and the same for both worlds.
    std::vector<Fixture> fixtures;
    std::unordered_map<int, int> boilers;             // {main: heater}, indices into World::GetPlumbing()
    std::unordered_map<std::string, std::string> automatic;   // {what a boiler turns on: the control that a click on it changes}
    std::vector<Family>  families;

    int tab = 0, shownFamily = 0;   // in the panel
    Showing house = Showing::SeeThrough;
    std::vector<bool> storeysShown, partsShown;
    bool doors = true;
    struct { Showing house; bool furniture; } before = {};   // walking, to put back afterwards
    bool night = false, wantsDaylight = false;   // the light is changed before the next frame, not while one is drawn
};
