#include "PinballScene.h"
#include "ZNSim/DriveRule.h"
#include "ZNSim/KickRule.h"
#include "ZNSim/PhysicsRule.h"
#include "ZNSim/PortalRule.h"
#include "ZNSim/ReturnFallenRule.h"
#include <imgui.h>
#include <imgui_internal.h>
#include <cmath>

using namespace ZNFramework;

PinballScene::PinballScene()
    : WorldScene("pinball.json")
{
}

void PinballScene::Initialize()
{
    ZNCamera* cam = new ZNCamera();
    // A little to the left, so that the debug panels do not cover the board.
    cam->SetPosition(ZNVector3(-0.8f, 9.6f, -6.4f));
    cam->SetTarget(ZNVector3(-0.8f, 0.0f, -0.35f));
    cam->SetMoveSpeed(4.0f);
    SetCamera(cam);

    ZNDirectionalLight* light = Platform::CreateDirectionalLight();
    light->SetDirection(ZNVector3(-0.35f, -0.85f, 0.4f));
    light->SetIntensity(2.0f);
    light->SetColor(ZNVector3(1.0f, 1.0f, 1.0f));
    light->SetAmbientIntensity(1.0f);
    light->SetShadowFocusPoint(ZNVector3(0.0f, 0.0f, 0.0f));
    light->SetShadowBounds(6.0f, 0.1f, 40.0f);
    SetDirectionalLight(light);

    SetEnvCubemapTexture(GetResourcePath() / L"Textures" / L"studio_grey.jpg");
    SetSkyboxTexture(GetResourcePath() / L"Textures" / L"studio_grey.jpg");

    AddLook("floor", ZNVector4(0.05f, 0.08f, 0.20f, 1.0f), 0.55f);
    AddLook("wall", ZNVector4(0.55f, 0.10f, 0.10f, 1.0f), 0.45f);
    AddLook("guide", ZNVector4(0.80f, 0.80f, 0.84f, 1.0f), 0.40f);
    AddLook("flipper", ZNVector4(0.95f, 0.72f, 0.20f, 1.0f), 0.35f);
    AddLook("plunger", ZNVector4(0.60f, 0.60f, 0.65f, 1.0f), 0.30f);
    AddLook("bumper", ZNVector4(0.10f, 0.65f, 0.60f, 1.0f), 0.35f);
    AddLook("kicker", ZNVector4(0.95f, 0.35f, 0.10f, 1.0f), 0.40f);
    AddLook("ramp", ZNVector4(0.45f, 0.30f, 0.75f, 1.0f), 0.45f);
    AddLook("wormhole", ZNVector4(0.95f, 0.10f, 0.55f, 1.0f), 0.40f);
    AddLook("gate", ZNVector4(0.30f, 0.80f, 0.30f, 1.0f), 0.40f);
    AddBallLook("ball");

    LoadWorldFile();
    if (simulation)
        simulation->Play();   // the ball only waits on the plunger, so there is nothing to miss
}

void PinballScene::AddRules(ZNSim::Simulation& sim)
{
    sim.AddRule(std::make_unique<ZNSim::DriveRule>());
    sim.AddRule(std::make_unique<ZNSim::PhysicsRule>());
    sim.AddRule(std::make_unique<ZNSim::KickRule>());
    sim.AddRule(std::make_unique<ZNSim::PortalRule>());
    sim.AddRule(std::make_unique<ZNSim::ReturnFallenRule>(-2.0f));
}

void PinballScene::Update(float deltaTime)
{
    const ZNWindow* window = ZNWindowContext::GetInstance().GetWindow();
    if (simulation && window)
    {
        const bool typing = ImGui::GetIO().WantTextInput;
        const auto held = [&](KEY_TYPE key) { return !typing && window->IsKeyDown(static_cast<int>(key)); };
        const bool left   = held(KEY_TYPE::KEY_Z) || held(KEY_TYPE::KEY_LEFT);
        const bool right  = held(KEY_TYPE::KEY_SLASH) || held(KEY_TYPE::KEY_RIGHT);
        const bool launch = held(KEY_TYPE::KEY_SPACE);

        // A focused panel would take the arrows and Space too, and press its own buttons.
        if (left || right || launch)
            ImGui::SetWindowFocus(nullptr);

        simulation->GetWorld().SetControl("left_flipper", left);
        simulation->GetWorld().SetControl("right_flipper", right);
        simulation->GetWorld().SetControl("plunger", launch);
    }
    WorldScene::Update(deltaTime);
}

void PinballScene::RenderPanelControls(ZNSim::Simulation& sim)
{
    // Gravity is shown as strength and tilt. Real size would be 9.81 m/s2; see the class comment.
    ZNVector3 g = sim.GetWorld().GetEnvironment().gravity;
    float strength = g.Length();
    float tilt = ConvertRadiansToDegrees(std::atan2(-g.z, -g.y));
    bool changed = ImGui::SliderFloat("Gravity", &strength, 1.0f, 200.0f, "%.1f m/s2");
    changed |= ImGui::SliderFloat("Tilt", &tilt, 0.0f, 20.0f, "%.1f deg");
    if (changed)
    {
        const float radians = ConvertDegreesToRadians(tilt);
        g = ZNVector3(g.x, -strength * std::cos(radians), -strength * std::sin(radians));
        sim.GetWorld().GetEnvironment().gravity = g;
        sim.GetInitial().environment.gravity = g;
    }

    ImGui::Separator();
    if (const ZNSim::Object* ball = sim.GetWorld().Find("ball"))
        ImGui::Text("Ball    %.1f m/s", ball->velocity.Length());
    ImGui::TextUnformatted("Z, /    flippers (or arrows)");
    ImGui::TextUnformatted("Space   hold and release to launch");
}
