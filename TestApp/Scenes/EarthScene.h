#pragma once
#include "ZNFramework.h"
#include "ZNFramework/Globe/Climate.h"
#include "ZNFramework/Globe/GlobeView.h"
#include "ZNFramework/Globe/SpaceView.h"
#include "ZNFramework/Globe/WeatherAhead.h"
#include "ZNFramework/Globe/WindLines.h"
#include "ZNFramework/Graphics/Effects/ZNPlanets.h"
#include <future>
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
    void RenderView();
    void RenderNames();
    void RenderTime();
    void RenderClimate();
    void RenderWarmth();             // which color is which temperature
    void UpdateClimate();
    void UpdateWeather(float deltaTime);
    void RenderAir();                // the wind at this place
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
    int    tab = 0;                  // of the panel
    int    pace = 1;                 // in kPaces
    bool   dayAndNight = true;
    bool   nightClose = false;   // also close to the ground, where little can be seen by night
    int    clouds = 2;               // 0: none, 1: those of a picture, 2: calculated ones
    bool   showWind = false;
    bool   showPatches = false;
    bool   showSeasons = true, showWarmth = false;
    double waiting = 0.0;            // days that go by in whole ones

    std::future<std::unique_ptr<ZNFramework::ClimateYear>> calculating;
    std::unique_ptr<ZNFramework::ClimateYear> climate;     // a second or two after the scene is first shown
    std::vector<ZNFramework::ClimateCell>     today;
    double todayDays = -1e9;

    // Its clock is not that of the date: a weather goes on from the one before, whatever day it is made to be.
    std::unique_ptr<ZNFramework::WeatherAhead> weather;    // after the climate, which it uses
    std::vector<std::vector<ZNFramework::AirCell>> newHours;   // for this picture
    uint64 hoursTaken = 0;
    std::vector<ZNFramework::AirCell> air;                 // of the hour that is shown
    ZNFramework::WindLines wind;
    double hourShare = 0.0;          // of that hour, over already
    float  weatherShown = 0.0f;      // 0: still the picture
    double wavesFor = 0.0;           // for the waves
    bool   dragging = false, turning = false;
    int    lastX = 0, lastY = 0;
    int    pressedX = 0, pressedY = 0;
};
