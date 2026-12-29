#pragma once
#include "ZNFramework.h"
#include "ZNFramework/Globe/GlobeView.h"
#include "ZNFramework/Globe/SpaceView.h"
#include "ZNFramework/Graphics/Effects/ZNPlanets.h"
#include <memory>

namespace ZNFramework { class ZNGlobe; class GroundPictures; class GroundHeights; }

// The Earth, from space down to the ground, with day and night at any time. Further out the view goes on to
// the Moon and the planets, where they are at that time.
// Drag turns it, the wheel goes closer, the right button turns and slants the view.
class EarthScene : public ZNFramework::ZNScene
{
public:
    EarthScene();
    ~EarthScene() override;

    void Initialize() override;
    void Update(float deltaTime) override;
    void DrawScenery(ZNFramework::ZNRenderCommands& commands, ZNFramework::ZNRenderTexture& target) const override;
    void RenderUI() override;
    void OnMouseEvent(const ZNFramework::MouseEvent& event) override;
    void OnKeyboardEvent(const ZNFramework::KeyboardEvent& event) override;
    bool CameraMovesFreely() const override { return false; }

private:
    void Open();
    void GoTo(ZNFramework::Body body);
    void GoTo(const ZNFramework::LongitudeLatitude& place, double distance);
    void LeaveEarth();
    void FindBalls();                // where everything is and how large, for this picture
    bool FindOnScreen(const ZNFramework::Double3& fromEye, float& x, float& y) const;   // 0 to 1
    void RenderPlace();
    void RenderGoals();
    void RenderNames();
    void RenderTime();
    void RenderSources();

    std::unique_ptr<ZNFramework::ZNGlobe>   globe;     // made when the scene is first shown
    std::unique_ptr<ZNFramework::GroundPictures> pictures;
    std::unique_ptr<ZNFramework::GroundHeights>  heights;
    ZNFramework::GlobeView view;
    ZNFramework::SpaceView space;    // instead of `view` while inSpace
    bool   inSpace = false;
    int    chosen = -1;              // Body to go to as soon as it is far enough from the ground
    struct { ZNFramework::LongitudeLatitude place; double distance = 0.0; } landing;   // on the way back. 0: none

    std::vector<ZNFramework::ZNPlanets::Ball> balls;   // from the eye, on the axes of the Earth
    ZNFramework::GlobeView eye;      // what is drawn
    double earthSize = 1.0;          // how much larger it is shown
    bool   niceSizes = true, showOrbits = true, showNames = true;
    double days = 0.0;               // see Earth.h
    int    pace = 1;                 // in kPaces
    bool   dayAndNight = true;
    bool   showClouds = true;
    bool   showPatches = false;
    double wavesFor = 0.0;           // for the waves
    bool   dragging = false, turning = false;
    int    lastX = 0, lastY = 0;
    int    pressedX = 0, pressedY = 0;
};
