#pragma once
#include "ZNFramework.h"
#include "ZNFramework/Globe/GlobeView.h"
#include <memory>

namespace ZNFramework { class ZNGlobe; class GroundPictures; class GroundHeights; }

// The Earth, from space down to the ground, with day and night at any time.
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
    void RenderPlace();
    void RenderTime();
    void RenderSources();

    std::unique_ptr<ZNFramework::ZNGlobe>   globe;     // made when the scene is first shown
    std::unique_ptr<ZNFramework::GroundPictures> pictures;
    std::unique_ptr<ZNFramework::GroundHeights>  heights;
    ZNFramework::GlobeView view;
    double days = 0.0;               // see Earth.h
    int    pace = 1;                 // in kPaces
    bool   dayAndNight = true;
    bool   showClouds = true;
    bool   showPatches = false;
    double wavesFor = 0.0;           // for the waves
    bool   dragging = false, turning = false;
    int    lastX = 0, lastY = 0;
};
