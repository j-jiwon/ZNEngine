#pragma once
#include <functional>
#include <chrono>
#include <vector>
#include <string>
#include <imgui.h>

namespace ZNFramework {
    class ZNScene;
    class ZNCamera;
    class ZNSpotLight;
    class ZNPointLight;
    class ZNShader;
    class ZNGameObject;
    class ZNMaterial;
}

class SceneDebugUI
{
public:
    static SceneDebugUI& Get() { static SceneDebugUI s; return s; }

    enum class SelectionType { None, GameObject, SpotLight, PointLight, DirectionalLight, Custom };
    struct Selection {
        SelectionType type = SelectionType::None;
        void*         ptr  = nullptr;
    };

    // The bar along the top and the tools that are open: Objects, Statistics, Rendering, G-buffer.
    // Call after scene's RenderForward(), which draws the scene's own panel.
    void Render(ZNFramework::ZNScene* scene);

    // F2, and a button to get the UI back while it is hidden. Call unconditionally every frame.
    void RenderToggle();

    bool IsVisible()  const { return visible; }
    void Toggle()           { visible = !visible; }

    Selection&       GetSelection()       { return selection; }
    const Selection& GetSelection() const { return selection; }
    void             ClearSelection()     { selection = {}; }

    // Per-frame callbacks set by the active scene's RenderForward(). Gone when the scene changes.
    std::function<void()>      onTopBar;           // in the bar: playing, and what is used all the time
    std::function<void()>      onToolsExtras;      // more items in the Tools menu
    std::function<void()>      onOutlinerExtras;   // extra tree nodes in Objects
    std::function<void(void*)> onInspectorExtras;  // called when SelectionType::Custom selected
    std::function<void()>      onDebugExtras;      // scene-specific items in Rendering
    void ClearCallbacks() { onTopBar = onToolsExtras = onOutlinerExtras = onDebugExtras = nullptr; onInspectorExtras = nullptr; }

    // Debug-overlay state (readable for scenes that toggle them externally, e.g. F1 hotkey)
    bool showSpotIndicators = false;
    bool showCamIndicators  = false;

private:
    SceneDebugUI();
    ~SceneDebugUI();

    // ---- Shared debug overlay (spotlight + camera indicators) ----
    struct SpotEntry {
        ZNFramework::ZNSpotLight*  light          = nullptr;
        ZNFramework::ZNGameObject* marker         = nullptr;
        ZNFramework::ZNGameObject* cone           = nullptr;
        ZNFramework::ZNMaterial*   markerMat      = nullptr;
        ZNFramework::ZNMaterial*   coneMat        = nullptr;
        float                      initOuterAngle = 0.f;
    };
    struct CamEntry {
        ZNFramework::ZNCamera*     cam    = nullptr;
        std::string                name;
        ZNFramework::ZNGameObject* marker = nullptr;
        ZNFramework::ZNGameObject* lens   = nullptr;
        ZNFramework::ZNMaterial*   mat    = nullptr;
    };

    void EnsureDebugShaders();
    void ClearDebugEntries();  // frees indicator meshes/materials/objects (owned solely here)
    void OnSceneChanged(ZNFramework::ZNScene* scene);
    void UpdateDebugEntries();
    void RenderDebugEntries();
    void RenderTopBar();
    void RenderStatistics(ZNFramework::ZNScene* scene);
    void RenderRendering(ZNFramework::ZNScene* scene);
    void RenderObjects(ZNFramework::ZNScene* scene);   // and the values of the selected one
    void RenderLogPanel();  // ZNLog console (levels/channels filter, clear, copy, auto-scroll)

    ZNFramework::ZNShader* dbgSolidShader = nullptr;
    ZNFramework::ZNShader* dbgAlphaShader = nullptr;
    ZNFramework::ZNScene*  trackedScene   = nullptr;
    std::vector<SpotEntry> spotEntries;
    std::vector<CamEntry>  camEntries;

    // ---- UI state ----
    bool      visible       = true;
    bool      logAutoScroll = true;
    bool      showObjects = false, showStatistics = false, showRendering = false, showGBuffer = false;
    int       wantedScene = -1;   // chosen in the bar; changed when the frame's panels are done
    ImGuiTextFilter objectFilter;
    Selection selection;

    float     fpsAccum   = 0.0f;
    int       fpsFrames  = 0;
    float     fpsDisplay = 0.0f;
    float     cpuUsage   = 0.0f;

    using Clock = std::chrono::high_resolution_clock;
    Clock::time_point lastTime;

    unsigned long long prevIdle   = 0;
    unsigned long long prevKernel = 0;
    unsigned long long prevUser   = 0;
};
