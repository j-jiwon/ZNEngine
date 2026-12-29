#pragma once
#include "WorldScene.h"

// Rooms to walk around in: a world file, and next to it "<name>.looks.json" with what its looks are made
// of, the light and where to stand. Doors open by themselves for whoever comes close.
// Worlds in Resources/Worlds/Local are not part of the repository; each becomes a scene of its own.
class IndoorScene : public WorldScene
{
public:
    explicit IndoorScene(std::string worldFile);

    void Initialize() override;
    void Update(float deltaTime) override;
    void OnKeyboardEvent(const ZNFramework::KeyboardEvent& event) override;

    static std::vector<std::string> FindLocalWorlds();   // as the constructor wants them
    static std::string TitleOf(const std::string& worldFile);

private:
    void AddRules(ZNSim::Simulation& simulation) override;
    bool RenderPanelControls(ZNSim::Simulation& simulation) override;
    bool RenderCircuit(ZNSim::Simulation& simulation) override { return false; }   // only lamps: nothing to choose
    void OnView(View view) override;
    void ReadLooks();
    void OpenDoors();
    void ShowCeiling(bool shown);
    void ToggleLights();

    std::string worldFile;
    std::string looksError;
    bool        ceiling = true;
    float       ambient = 1.0f;   // with the lights on
    float       sunlight = 1.0f;
};
