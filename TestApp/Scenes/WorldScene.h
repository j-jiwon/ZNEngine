#pragma once
#include <ZNFramework.h>
#include "ZNFramework/Scene/ZNWorldView.h"
#include "Sounds.h"
#include "ZNFramework/Simulation/Rules/HitRule.h"
#include "ZNFramework/Simulation/Rules/RecordRule.h"
#include "ZNFramework/Simulation/Simulation.h"
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <unordered_map>
#include <vector>

// A scene that shows a simulated world from Resources/Worlds. Derived scenes set up the camera, light
// and looks, and choose the rules; playing, stepping, resetting and reloading are handled here.
// P play/pause, N one step, R back to the start, C compare two worlds, V the next view, M sound.
// Two worlds can run side by side: same start, same controls, other conditions. Changing a condition
// starts both again, so what differs in the end comes from the conditions alone.
class WorldScene : public ZNFramework::ZNScene
{
public:
    explicit WorldScene(std::string worldFile);
    ~WorldScene() override;

    void Update(float deltaTime) override;
    void Leave() override;
    void RenderUI() override;
    void OnKeyboardEvent(const ZNFramework::KeyboardEvent& event) override;
    void OnMouseEvent(const ZNFramework::MouseEvent& event) override;
    bool CameraMovesFreely() const override { return shownView == View::Free; }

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
    // Where the scene can be seen from. V and the bar go through those a scene has; it starts with the first.
    enum class View
    {
        Free,     // the camera goes wherever the keys and the mouse take it
        Follow,   // looks at one object and moves along with it; the mouse turns around it. A person walks as in Walk
        Ride,     // sits on top of it and looks where it goes
        Walk,     // through the eyes of the world's person, who goes where the keys say
    };
    void SetViews(std::vector<View> views, std::string object = {}, float distance = 5.0f);
    void ShowView(View view);
    View GetView() const { return shownView; }
    void SetWalkingYaw(float degrees) { walkYaw = degrees; }   // which way the person looks at first
    virtual void OnView(View view) {}   // the view changed
    // Free and Walk become Fly and Land: whoever looks is the person. Fly lifts off from where they stand, Land
    // comes down where they are.
    void SetFlying(bool on) { flies = on; }
    virtual ZNFramework::ZNVector3 FindLanding(const ZNSim::World& world, const ZNFramework::ZNVector3& eye) { return eye; }   // for the feet
    bool IsLanding() const { return flies && shownView == View::Walk && flown < flight; }
    void RenderWalkHelp();              // the keys, and what the person is doing

    // What is heard when something with this look is hit, or hits. Full volume from `loud` m/s on.
    void AddSound(const char* look, Sounds::Kind kind, float loud);
    void PlaySound(Sounds::Kind kind, float volume, const ZNFramework::ZNVector3& where);
    void LoopSound(Sounds::Kind kind, float volume, const ZNFramework::ZNVector3& where, float seconds);   // every frame
    // Nobody is typing, and this key is down.
    static bool IsHeld(ZNFramework::KEY_TYPE key);

    // How the second world is shown: how far from the first, how the camera moves to see both, and
    // what to call the two.
    void SetComparison(ZNFramework::ZNVector3 offset, ZNFramework::ZNVector3 cameraMove, const char* first, const char* second);
    // The part of the scene that gets shadows; widened while two worlds are shown.
    void SetShadowArea(ZNFramework::ZNVector3 middle, float size, float farPlane);

    void SetComparable(bool on) { comparable = on; }   // off: this scene has no use for a second world

    void LoadWorldFile();
    // For what a scene adds itself. Kept until the scene is gone.
    ZNFramework::ZNMaterial* CreateMaterial(ZNFramework::ZNVector4 color, float roughness, ZNFramework::SurfacePattern pattern);
    void AddLook(const char* look, ZNFramework::ZNVector4 color, float roughness, float metallic = 0.0f,
                 ZNFramework::SurfacePattern pattern = ZNFramework::SurfacePattern::Plain);
    // Light that comes out of everything with this look, from AddLook(). Lights up nothing else; black is off.
    void SetShine(const char* look, ZNFramework::ZNVector3 color);
    void AddVolumeLook(const char* look, ZNFramework::ZNVector4 color);   // see-through, by alpha. For glass as well
    // For volumes with waves. Alpha is how much a metre of it hides; ripples: 0 is as smooth as slime.
    void AddWaterLook(const char* look, ZNFramework::ZNVector4 color, float ripples = 1.0f);
    // What has this look is one LED that goes on when touched. `off` is its color without light.
    void AddLedLook(const char* look, ZNFramework::ZNVector4 off, const ZNFramework::TouchGlow& glow);
    // Sets rows of LEDs into the top of what has this look, which AddLook() gave it.
    void AddLeds(const char* look, ZNFramework::ZNVector4 off, const ZNFramework::TouchGlow& glow);
    // A lamp: shines as brightly as the electricity it gets. `spill` lights up what is within `reach` m.
    // With `shadows`, what is in the way casts them.
    void AddLampLook(const char* look, ZNFramework::ZNVector4 off, ZNFramework::ZNVector3 color, float spill, float reach, bool shadows = false);
    void SetLamps(size_t count) { lamps = count; }   // that light up what is around at the same time, up to 16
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
    // A picture on every side of a box. With `glow` it shines by itself, like a screen.
    void AddPictureLook(const char* look, const std::filesystem::path& picture, float roughness, float glow = 0.0f);
    void AddBallLook(const char* look);   // striped, so that rolling shows

    enum class Showing { Solid, SeeThrough, Hidden };
    // How everything with this look, from AddLook(), is shown; and whether a group is shown at all.
    // Seen from the next frame on.
    void SetShowing(const char* look, Showing showing);
    void SetGroupShown(const std::string& group, bool shown);
    // For worlds with many fixed meshes: see ZNWorldView::SetMerging. Counts from the next load on.
    void MergeFixedMeshes(bool on) { view.SetMerging(on); }
    // Like a floor plan, and colors for its rooms: see ZNWorldView::SetCut and SetRoomLooks. From the next frame on.
    // Before LoadWorldFile(): only the next Update() shows the objects.
    void ShowObjectsLater() { wantsRebuild = true; }
    void SetCut(std::optional<ZNFramework::ZNWorldView::Cut> cut) { view.SetCut(std::move(cut)); wantsRebuild = true; }
    void SetRoomLooks(std::function<std::string(const ZNSim::Room&)> lookOf) { view.SetRoomLooks(std::move(lookOf)); wantsRebuild = true; }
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
    void UpdateView(float deltaTime);
    void ShowWater();
    bool IsWalking() const;
    void Walk();
    void PlayHits();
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
    std::unordered_map<std::string, ZNFramework::ZNVector4> waterColors;   // by look, for the view under water
    std::set<std::string> hiddenLooks, hiddenGroups;
    float seeThroughOpacity = 0.08f;   // low: several walls are behind each other
    float seeThroughLight = 1.0f;
    size_t lamps = 8;

    // Both kept in step with `simulation`; null unless two worlds are compared.
    std::unique_ptr<ZNSim::Simulation>        second;
    std::unique_ptr<ZNFramework::ZNWorldView> secondView;
    const ZNSim::RecordRule*                  records[2] = {};   // owned by the simulations
    ZNFramework::ZNVector3 offset = ZNFramework::ZNVector3(10.0f, 0.0f, 0.0f), cameraMove;
    ZNFramework::ZNVector3 shadowMiddle;
    float                  shadowSize = 10.0f, shadowFar = 60.0f;
    const char*            names[2] = { "First", "Second" };
    ZNSim::HitRule*        hits[2] = {};        // owned by the simulations; null in scenes without sounds
    std::shared_ptr<Sounds> sounds;
    bool Hear(Sounds::Kind kind, const ZNFramework::ZNVector3& where, float& volume, float& pan) const;
    struct HitSound { Sounds::Kind kind; float loud; };
    std::unordered_map<std::string, HitSound> hitSounds;   // by look

    std::vector<View> views = { View::Free };
    View        shownView = View::Free;
    std::string viewed;                  // the object that Follow and Ride are about
    float       viewDistance = 5.0f;     // of Follow
    ZNFramework::ZNVector3 freePosition; // where the free camera was, in degrees which way
    float       freePitch = 0.0f, freeYaw = 0.0f;
    ZNFramework::ZNVector3 seenFrom;     // Follow: the object, Walk: the eyes. Evened out a little
    float       walkPitch = -5.0f, walkYaw = 0.0f;   // degrees, kept while in another view
    float       heading = 0.0f;          // Ride, radians
    bool        viewStarts = false;      // jump there instead of moving
    bool        flies = false;
    ZNFramework::ZNVector3 flightFrom;   // Land: where the camera was
    float       flight = 0.0f, flown = 0.0f, fieldBefore = 45.0f;   // s it takes, s since it began, degrees
    float       wet = 0.0f;              // the person, one frame ago

    int  pressedX = -1, pressedY = -1;   // where the left button went down
    bool comparable = true;
    int  followed = 0;           // index into the tracks
    int  quantity = 0;           // what the graph shows
    int  shownWorld = 0;         // whose conditions the panel shows
    // Asked for in the panel, done before the next frame: what it draws must not be deleted meanwhile.
    bool wantsReload = false, wantsCompare = false, wantsRebuild = false;
};
