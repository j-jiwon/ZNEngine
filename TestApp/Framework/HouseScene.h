#pragma once
#include "WorldScene.h"

// A two-storey house for two families, with its water pipes and electric devices: the Duplex Apartment
// (Docs/THIRD_PARTY_LICENSES.md), made into Resources/Worlds/duplex.json by Tools/import_duplex.py.
// X: walls see-through or solid. The panel hides storeys, furniture and each kind of pipe.
class HouseScene : public WorldScene
{
public:
    HouseScene();

    void Initialize() override;
    void OnKeyboardEvent(const ZNFramework::KeyboardEvent& event) override;

private:
    void AddRules(ZNSim::Simulation& simulation) override {}   // nothing flows yet
    bool RenderPanelControls(ZNSim::Simulation& simulation) override;
    void ShowHouse(Showing showing);
    void ShowPart(size_t index, bool shown);

    Showing house = Showing::SeeThrough;
    std::vector<bool> storeysShown, partsShown;
};
