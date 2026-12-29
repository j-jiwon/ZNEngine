#pragma once
#include "WorldScene.h"

// Any building made from its drawings by Tools/import_building.py, with its water pipes and electric
// devices. What is in it, its storeys, panels and size, comes from the world file: the Duplex Apartment,
// a house for two families, and a clinic (Docs/THIRD_PARTY_LICENSES.md).
// Water runs from the street through the pipes to open taps and down the drains; beads show it.
// A click on a tap turns it on: cold, both, hot, off. The basin below fills up; a click into it takes
// the plug out or puts it back. A click on a toilet flushes it.
// Electricity comes from the street to the breaker panels. Lights, their switches, outlets and
// machines go on and off with a click; an outlet then has something plugged in. The color of a wire
// shows its load. A click on a panel puts breakers back that let go, or switches off what hangs on it.
// An elevator is called with the buttons beside its doors and in its cab. Going up its pump needs a lot of
// electricity, going down only its valve a little; without any it stops where it is.
// V: walk through it, up the stairs as well. The doors are taken out meanwhile, as they cannot open.
// All of it can be shown, or one storey like a floor plan (F goes through them): cut through at the height of
// a hand, without ceilings, every room with its name and the color of its part of the building.
// X: walls see-through or solid. L: night. The panel hides storeys, furniture and each kind of pipe.
class BuildingScene : public WorldScene
{
public:
    explicit BuildingScene(std::string worldFile);

    void Initialize() override;
    void Update(float deltaTime) override;
    void OnKeyboardEvent(const ZNFramework::KeyboardEvent& event) override;
    void RenderUI() override;

private:
    float GetTopSpeed() const override { return 20.0f; }   // a bath takes minutes
    void AddRules(ZNSim::Simulation& simulation) override;
    bool OnClickRay(const ZNSim::World& world, const ZNFramework::ZNVector3& eye, const ZNFramework::ZNVector3& way) override;
    bool RenderPanelControls(ZNSim::Simulation& simulation) override;
    bool RenderCircuit(ZNSim::Simulation& simulation) override { return false; }   // see RenderPower()
    void RenderBarExtras() override;
    void OnView(View view) override;
    void Open();
    void ShowWalls(Showing showing);
    void ShowStorey(int index);         // -1: all of the building. Moves the camera there
    void ApplyStorey(int index);        // only what is shown
    void ColorRooms();
    void LookAtStorey(int before);
    bool IsShown(const std::string& group) const;
    void FindRooms();
    void RenderRooms();
    void ShowPart(size_t index, bool shown);
    bool RenderWater(ZNSim::Simulation& simulation);
    bool RenderPower(ZNSim::Simulation& simulation);
    void RenderElevators(ZNSim::Simulation& simulation, bool& changed);
    void RenderView();
    void RenderZones();
    void Choose(const char* heading, const std::vector<std::string>& names, int& shown);
    void ClickPanel(const ZNSim::World& world, const std::string& panel);
    void FindPanels(const ZNSim::World& world);
    void ApplyDaylight();

    // Something with taps, or a toilet. Indices into World::GetPlumbing(), -1 where there is none.
    struct Fixture
    {
        std::string name, room, title;   // the last two are for people: "Bathroom 2", "Washbasin 1"
        int  main = -1;   // that its water comes from
        int  cold = -1, hot = -1, cistern = -1, basin = -1;
        ZNFramework::ZNVector3 position;   // where the water comes out
    };
    void FindFixtures(const ZNSim::World& world);

    // A breaker panel and what hangs on it, without the panels behind it. Indices into World::GetCircuit().
    struct Panel
    {
        std::string name, title;
        std::vector<int> sources, breakers;
        std::vector<int> ordinary;   // breakers of outlets and lights
        std::vector<int> plugged;    // loads that stand for what is put into an outlet
        std::vector<int> loads;
        struct Device
        {
            int control = -1;           // the switch
            std::vector<int> loads;     // what it works
            std::string kind, room, title;
        };
        std::vector<Device> devices;
        std::unordered_map<int, std::string> titles;   // of the breakers: the rooms that hang on each, or the machine
    };
    // Found when a world is made: too slow for every frame, and the same for both worlds.
    std::vector<Fixture> fixtures;
    std::unordered_map<int, int> boilers;             // {main: heater}, indices into World::GetPlumbing()
    std::unordered_map<std::string, std::string> automatic;   // {what a boiler turns on: the control that a click on it changes}
    std::vector<int>     mains;                       // the same, of the pipes from the street
    std::vector<Panel>   panels;
    std::unordered_map<std::string, std::string> breakerOf;   // {what uses electricity: the control that turns its breaker off}
    std::unordered_map<std::string, std::string> controlOf;   // {object: the control that turns it on}

    int tab = 0, shownMain = 0, shownPanel = 0;   // in the panel
    Showing walls = Showing::SeeThrough;
    struct Storey { std::string name, group; bool shown = true; float floor = 0.0f; bool rooms = false; };
    std::vector<Storey> storeys;   // from the top
    int  shownStorey = -1;         // the one of the floor plan, or all
    int  planBefore = -1;          // walking, to put back afterwards
    // How each of the two is set, kept while the other is shown.
    struct Setting { Showing walls; std::vector<bool> parts; };
    Setting whole, plan;
    ZNFramework::ZNVector3 wholePosition;
    float wholePitch = 0.0f, wholeYaw = 0.0f, wholeSpeed = 5.0f;   // of the camera

    struct RoomShown
    {
        std::string name, number;   // "Waiting / activity area", "1DC1"
        std::string group;
        int         zone = 0;
        std::vector<ZNFramework::ZNVector3> outline;
        ZNFramework::ZNVector3 middle;   // of its widest part
        float       width = 0.0f, depth = 0.0f;   // of that, m
    };
    std::vector<RoomShown>   rooms;
    std::vector<std::string> zones;   // their names, in the order of the colors
    std::vector<bool> partsShown;
    bool opened = false;   // the file is read when the scene is shown for the first time
    bool doors = true;
    bool ceilings = true;    // seen from outside, without a roof, they look like floors
    struct { Showing walls; bool furniture; } before = {};   // walking, to put back afterwards
    bool night = false, wantsDaylight = false;   // the light is changed before the next frame, not while one is drawn
};
