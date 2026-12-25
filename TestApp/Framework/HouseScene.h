#pragma once
#include "WorldScene.h"

// A two-storey house for two families, with its water pipes and electric devices: the Duplex Apartment
// (Docs/THIRD_PARTY_LICENSES.md), made into Resources/Worlds/duplex.json by Tools/import_duplex.py.
// Water runs from the street through the pipes to open taps and down the drains; beads show it.
// A click on a tap turns it on: cold, both, hot, off. The basin below fills up; a click into it takes
// the plug out or puts it back. A click on a toilet flushes it.
// X: walls see-through or solid. The panel hides storeys, furniture and each kind of pipe.
class HouseScene : public WorldScene
{
public:
    HouseScene();

    void Initialize() override;
    void OnKeyboardEvent(const ZNFramework::KeyboardEvent& event) override;

private:
    float GetTopSpeed() const override { return 20.0f; }   // a bath takes minutes
    void AddRules(ZNSim::Simulation& simulation) override;
    bool OnClickRay(const ZNSim::World& world, const ZNFramework::ZNVector3& eye, const ZNFramework::ZNVector3& way) override;
    bool RenderPanelControls(ZNSim::Simulation& simulation) override;
    void ShowHouse(Showing showing);
    void ShowPart(size_t index, bool shown);
    bool RenderWater(ZNSim::Simulation& simulation);

    // Something with taps, or a toilet. Indices into World::GetPlumbing(), -1 where there is none.
    struct Fixture
    {
        std::string name;
        int  main = -1;   // that its water comes from: one per family
        int  cold = -1, hot = -1, cistern = -1, basin = -1;
        ZNFramework::ZNVector3 position;   // where the water comes out
    };
    static std::vector<Fixture> FixturesOf(const ZNSim::World& world);

    Showing house = Showing::SeeThrough;
    std::vector<bool> storeysShown, partsShown;
};
