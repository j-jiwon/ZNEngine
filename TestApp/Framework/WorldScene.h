#pragma once
#include <ZNFramework.h>
#include "ZNFramework/Scene/ZNWorldView.h"
#include "ZNSim/RecordRule.h"
#include "ZNSim/Simulation.h"
#include <memory>
#include <set>
#include <string>
#include <unordered_map>
#include <vector>

// A scene that shows a simulated world from Resources/Worlds. Derived scenes set up the camera, light
// and looks, and choose the rules; playing, stepping, resetting and reloading are handled here.
// P play/pause, N one step, R back to the start, C compare two worlds.
// Two worlds can run side by side: same start, same controls, other conditions. Changing a condition
// starts both again, so what differs in the end comes from the conditions alone.
class WorldScene : public ZNFramework::ZNScene
{
public:
    explicit WorldScene(std::string worldFile);
    ~WorldScene() override;

    void Update(float deltaTime) override;
    void RenderForward() override;
    void OnKeyboardEvent(const ZNFramework::KeyboardEvent& event) override;
    void OnMouseEvent(const ZNFramework::MouseEvent& event) override;

protected:
    virtual void AddRules(ZNSim::Simulation& simulation) = 0;
    // Conditions of one world. Writes changes to the world and to its initial placement, and reports them.
    virtual bool RenderPanelControls(ZNSim::Simulation& simulation) { return false; }

    // More buttons in the bar, each after a SameLine().
    virtual void RenderBarExtras() {}

    // The electricity: conditions as well, and what flows.
    virtual bool RenderCircuit(ZNSim::Simulation& simulation);
    // A small square in the color of a wire that carries this much of what it was made for.
    static void RenderWireColor(float load);
    static void RenderLoad(float load);   // the same as a bar, full at what it was made for

    // This object was clicked, in one of the worlds. Dragging turns the camera and is not a click.
    virtual void OnClick(const ZNSim::World& world, const ZNSim::Object& object) {}

    // Asked first, for things OnClick() cannot find: the click went from `eye` along `way`, in the
    // world's own frame. True if it hit something.
    virtual bool OnClickRay(const ZNSim::World& world, const ZNFramework::ZNVector3& eye, const ZNFramework::ZNVector3& way) { return false; }

    // How many times faster than real time it may go.
    virtual float GetTopSpeed() const { return 2.0f; }

    // A switch that rules read, in both worlds.
    void SetControl(const std::string& control, bool on);
    // How the second world is shown: how far from the first, how the camera moves to see both, and
    // what to call the two.
    void SetComparison(ZNFramework::ZNVector3 offset, ZNFramework::ZNVector3 cameraMove, const char* first, const char* second);
    // The part of the scene that gets shadows; widened while two worlds are shown.
    void SetShadowArea(ZNFramework::ZNVector3 middle, float size, float farPlane);

    void LoadWorldFile();
    void AddLook(const char* look, ZNFramework::ZNVector4 color, float roughness, float metallic = 0.0f);
    void AddVolumeLook(const char* look, ZNFramework::ZNVector4 color);   // see-through, by alpha. For glass as well
    void AddWaterLook(const char* look, ZNFramework::ZNVector4 color);    // for volumes with waves
    // What has this look is one LED that goes on when touched. `off` is its color without light.
    void AddLedLook(const char* look, ZNFramework::ZNVector4 off, const ZNFramework::TouchGlow& glow);
    // Sets rows of LEDs into the top of what has this look, which AddLook() gave it.
    void AddLeds(const char* look, ZNFramework::ZNVector4 off, const ZNFramework::TouchGlow& glow);
    // A lamp: shines as brightly as the electricity it gets. `spill` lights up what is within `reach` m.
    void AddLampLook(const char* look, ZNFramework::ZNVector4 off, ZNFramework::ZNVector3 color, float spill, float reach);
    // A wire: its color tells how much current it carries, compared to what it was made for.
    void AddWireLook(const char* look, ZNFramework::ZNVector4 off, bool shadow = true);
    // The water in pipes with this look: see ZNWorldView::SetBeads.
    void AddWaterBeads(const char* look, ZNFramework::ZNVector4 color, ZNFramework::ZNVector3 shine);
    // The same, colored by how warm the water is: blue, green, yellow, red.
    void AddWarmthBeads(std::initializer_list<const char*> looks);
    static ZNFramework::ZNVector3 WarmthColor(float degrees);
    static void RenderDegrees(float degrees);   // in that color, in the panel
    // The water at taps, basins, showers and toilets: see ZNWorldView::SetFixtureWater.
    void AddFixtureWater(ZNFramework::ZNVector4 color);
    void AddBallLook(const char* look);   // striped, so that rolling shows

    enum class Showing { Solid, SeeThrough, Hidden };
    // How everything with this look, from AddLook(), is shown; and whether a group is shown at all.
    // Seen from the next frame on.
    void SetShowing(const char* look, Showing showing);
    void SetGroupShown(const std::string& group, bool shown);
    // For worlds with many fixed meshes: see ZNWorldView::SetMerging. Counts from the next load on.
    void MergeFixedMeshes(bool on) { view.SetMerging(on); }
    // How much each see-through wall hides of what is behind it: 0 nothing, 1 everything.
    void SetSeeThroughOpacity(float opacity);
    float GetSeeThroughOpacity() const { return seeThroughOpacity; }
    // Lights do not reach what is see-through, volumes included: 1 by day, less by night.
    void SetSeeThroughLight(float light);

    std::unique_ptr<ZNSim::Simulation> simulation;   // null when the world file could not be read

private:
    ZNFramework::ZNMaterial* CreateShiningMaterial(ZNFramework::ZNVector4 off);
    ZNFramework::ZNMaterial* CreateLedMaterial(ZNFramework::ZNVector4 off);
    void RebuildViews();
    void TogglePlay();
    void Start(ZNSim::WorldDesc desc, const ZNSim::WorldDesc* second);
    void SetComparing(bool on);
    void ResetAll();
    std::vector<std::string> SwitchesOn() const;
    void RestartKeepingControls();
    void StepAll();
    void RenderTopBar();
    void RenderScenePanel();
    bool RenderConditions(ZNSim::Simulation& world);
    void RenderComparison();

    std::string worldFile;
    std::string loadError;
    std::unique_ptr<ZNFramework::ZNShader>                shader;
    std::unique_ptr<ZNFramework::ZNShader>                volumeShader;
    std::unique_ptr<ZNFramework::ZNShader>                waterShader;
    std::vector<std::unique_ptr<ZNFramework::ZNMaterial>> materials;
    ZNFramework::ZNMaterial*                              ledTexture = nullptr;   // in materials; the others borrow it
    ZNFramework::ZNWorldView                              view;
    struct LookMaterials
    {
        ZNFramework::ZNMaterial* solid = nullptr;
        ZNFramework::ZNMaterial* seeThrough = nullptr;   // made when it is needed
        ZNFramework::ZNMaterial* volume = nullptr;       // from AddVolumeLook(): never solid
    };
    std::unordered_map<std::string, LookMaterials> lookMaterials;
    std::set<std::string> hiddenLooks, hiddenGroups;
    float seeThroughOpacity = 0.08f;   // low: several walls are behind each other
    float seeThroughLight = 1.0f;

    // Both kept in step with `simulation`; null unless two worlds are compared.
    std::unique_ptr<ZNSim::Simulation>        second;
    std::unique_ptr<ZNFramework::ZNWorldView> secondView;
    const ZNSim::RecordRule*                  records[2] = {};   // owned by the simulations
    ZNFramework::ZNVector3 offset = ZNFramework::ZNVector3(10.0f, 0.0f, 0.0f), cameraMove;
    ZNFramework::ZNVector3 shadowMiddle;
    float                  shadowSize = 10.0f, shadowFar = 60.0f;
    const char*            names[2] = { "First", "Second" };
    int  pressedX = -1, pressedY = -1;   // where the left button went down
    int  followed = 0;           // index into the tracks
    int  quantity = 0;           // what the graph shows
    int  shownWorld = 0;         // whose conditions the panel shows
    // Asked for in the panel, done before the next frame: what it draws must not be deleted meanwhile.
    bool wantsReload = false, wantsCompare = false, wantsRebuild = false;
};
