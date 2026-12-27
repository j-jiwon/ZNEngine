#include "PinballScene.h"
#include "TestApp/UI/UILayout.h"
#include "ZNFramework/Simulation/Rules/DriveRule.h"
#include "ZNFramework/Simulation/Rules/KickRule.h"
#include "ZNFramework/Simulation/Rules/PhysicsRule.h"
#include "ZNFramework/Simulation/Rules/PortalRule.h"
#include "ZNFramework/Simulation/Rules/ReturnFallenRule.h"
#include "ZNFramework/Simulation/Rules/TouchRule.h"
#include "ZNFramework/Simulation/Rules/VolumeRule.h"
#include "ZNFramework/Simulation/Rules/WaveRule.h"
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
    light->SetIntensity(1.15f);
    light->SetColor(ZNVector3(1.0f, 1.0f, 1.0f));
    light->SetAmbientIntensity(0.28f);
    SetDirectionalLight(light);
    SetShadowArea(ZNVector3(0.0f, 0.0f, 0.0f), 6.0f, 40.0f);
    SetComparison(ZNVector3(5.6f, 0.0f, 0.0f), ZNVector3(5.6f, 4.5f, -3.0f), "Left", "Right");

    SetEnvCubemapTexture(GetResourcePath() / L"Textures" / L"studio_grey.jpg");
    SetSkyboxTexture(GetResourcePath() / L"Textures" / L"night_free_Bg.jpg", 2048);   // the size MirrorBallScene uses, so that they share it
    SetBloom(1.2f, 0.45f);

    // Matte plastic, so that only the lights shine.
    AddLook("floor", ZNVector4(0.030f, 0.035f, 0.110f, 1.0f), 0.75f);
    AddLook("wall", ZNVector4(0.20f, 0.03f, 0.09f, 1.0f), 0.85f);
    AddLook("guide", ZNVector4(0.22f, 0.24f, 0.36f, 1.0f), 0.85f);
    AddLook("flipper", ZNVector4(0.95f, 0.60f, 0.08f, 1.0f), 0.60f);
    AddLook("plunger", ZNVector4(0.60f, 0.60f, 0.65f, 1.0f), 0.50f);
    AddLook("bumper", ZNVector4(0.45f, 0.47f, 0.55f, 1.0f), 0.80f);
    AddLook("kicker", ZNVector4(0.45f, 0.10f, 0.02f, 1.0f), 0.80f);
    AddLook("ramp", ZNVector4(0.16f, 0.08f, 0.36f, 1.0f), 0.80f);
    AddLook("gate", ZNVector4(0.08f, 0.30f, 0.10f, 1.0f), 0.80f);
    AddWaterLook("water", ZNVector4(0.03f, 0.30f, 0.55f, 0.96f));
    AddVolumeLook("light", ZNVector4(0.10f, 0.60f, 0.20f, 0.12f));
    AddVolumeLook("heavy", ZNVector4(0.80f, 0.25f, 0.05f, 0.12f));

    // Color, seconds on, always on, reach, light around, swell.
    const ZNVector3 yellow(4.0f, 2.3f, 0.10f), red(4.5f, 0.12f, 0.06f), green(0.12f, 3.6f, 0.25f), blue(0.08f, 0.9f, 5.0f),
                    pink(4.5f, 0.12f, 2.2f), cyan(0.06f, 3.0f, 3.8f), orange(4.8f, 1.0f, 0.04f);
    AddLeds("bumper", ZNVector4(0.02f, 0.16f, 0.20f, 1.0f), { cyan, 0.18f, 0.05f, 0.0f, 9.0f, 0.12f });
    AddLeds("kicker", ZNVector4(0.22f, 0.06f, 0.01f, 1.0f), { orange, 0.16f, 0.06f, 0.0f, 8.0f });
    AddLeds("wall",   ZNVector4(0.10f, 0.01f, 0.02f, 1.0f), { red, 0.22f, 0.03f, 0.7f, 3.0f });
    AddLeds("guide",  ZNVector4(0.03f, 0.05f, 0.14f, 1.0f), { blue, 0.22f, 0.03f, 0.7f, 3.0f });
    AddLeds("gate",   ZNVector4(0.01f, 0.12f, 0.02f, 1.0f), { green, 0.35f, 0.06f, 0.0f, 4.0f });
    AddLedLook("wormhole",    ZNVector4(0.25f, 0.01f, 0.12f, 1.0f), { pink, 0.60f, 0.12f, 0.0f, 6.0f });
    AddLedLook("lamp_yellow", ZNVector4(0.20f, 0.12f, 0.01f, 1.0f), { yellow, 0.90f, 0.03f, 0.0f, 4.0f });
    AddLedLook("lamp_red",    ZNVector4(0.20f, 0.02f, 0.01f, 1.0f), { red, 0.90f, 0.03f, 0.0f, 4.0f });
    AddLedLook("lamp_green",  ZNVector4(0.02f, 0.16f, 0.03f, 1.0f), { green, 0.90f, 0.03f, 0.0f, 4.0f });
    AddLedLook("lamp_blue",   ZNVector4(0.01f, 0.06f, 0.22f, 1.0f), { blue, 0.90f, 0.03f, 0.0f, 4.0f });
    AddLedLook("lamp_pink",   ZNVector4(0.20f, 0.01f, 0.10f, 1.0f), { pink, 0.90f, 0.03f, 0.0f, 4.0f });
    AddBallLook("ball");

    // By what is hit, not by the ball. The numbers are speeds at ten times the size.
    AddSound("floor", Sounds::Kind::Wood, 20.0f);
    AddSound("wall", Sounds::Kind::Knock, 12.0f);
    AddSound("ramp", Sounds::Kind::Knock, 14.0f);
    AddSound("guide", Sounds::Kind::Metal, 14.0f);
    AddSound("gate", Sounds::Kind::Metal, 14.0f);
    AddSound("flipper", Sounds::Kind::Knock, 10.0f);
    AddSound("plunger", Sounds::Kind::Knock, 10.0f);
    AddSound("bumper", Sounds::Kind::Bumper, 8.0f);
    AddSound("kicker", Sounds::Kind::Bumper, 8.0f);
    AddSound("wormhole", Sounds::Kind::Warp, 8.0f);
    for (const char* lamp : { "lamp_yellow", "lamp_red", "lamp_green", "lamp_blue", "lamp_pink" })
        AddSound(lamp, Sounds::Kind::Bell, 100.0f);

    SetViews({ View::Free, View::Follow, View::Ride }, "ball", 4.5f);
    LoadWorldFile();
    if (simulation)
        simulation->Play();   // the ball only waits on the plunger, so there is nothing to miss
}

void PinballScene::AddRules(ZNSim::Simulation& sim)
{
    sim.AddRule(std::make_unique<ZNSim::DriveRule>());
    sim.AddRule(std::make_unique<ZNSim::WaveRule>());
    sim.AddRule(std::make_unique<ZNSim::VolumeRule>());
    sim.AddRule(std::make_unique<ZNSim::PhysicsRule>());
    sim.AddRule(std::make_unique<ZNSim::TouchRule>());
    sim.AddRule(std::make_unique<ZNSim::KickRule>());
    sim.AddRule(std::make_unique<ZNSim::PortalRule>());
    sim.AddRule(std::make_unique<ZNSim::ReturnFallenRule>(-2.0f));
}

void PinballScene::Update(float deltaTime)
{
    if (simulation)
    {
        const bool left   = IsHeld(KEY_TYPE::KEY_Z) || IsHeld(KEY_TYPE::KEY_LEFT);
        const bool right  = IsHeld(KEY_TYPE::KEY_SLASH) || IsHeld(KEY_TYPE::KEY_RIGHT);
        const bool launch = IsHeld(KEY_TYPE::KEY_SPACE);

        // A focused panel would take the arrows and Space too, and press its own buttons.
        if (left || right || launch)
            ImGui::SetWindowFocus(nullptr);

        Press("left_flipper", left);
        Press("right_flipper", right);
        Press("plunger", launch);
    }
    WorldScene::Update(deltaTime);
}

// Flippers and the plunger are heard whether they hit anything or not: up, and the spring that is let go.
void PinballScene::Press(const char* control, bool on)
{
    const ZNSim::World& world = simulation->GetWorld();
    const ZNSim::Object* part = world.Find(control);
    if (part && on != world.IsControlOn(control) && on != (part->look == "plunger"))
        PlaySound(Sounds::Kind::Flipper, 0.6f, part->pose.position);
    SetControl(control, on);
}

bool PinballScene::RenderPanelControls(ZNSim::Simulation& sim)
{
    // Gravity is shown as strength and tilt. Real size would be 9.81 m/s2; see the class comment.
    ZNVector3 g = sim.GetWorld().GetEnvironment().gravity;
    float strength = g.Length();
    float tilt = ConvertRadiansToDegrees(std::atan2(-g.z, -g.y));
    bool changed = UILayout::Slider("Gravity", &strength, 1.0f, 200.0f, "%.1f m/s\xC2\xB2");
    changed |= UILayout::Slider("Tilt", &tilt, 0.0f, 20.0f, "%.1f\xC2\xB0");
    if (changed)
    {
        const float radians = ConvertDegreesToRadians(tilt);
        g = ZNVector3(g.x, -strength * std::cos(radians), -strength * std::sin(radians));
        sim.GetWorld().GetEnvironment().gravity = g;
        sim.GetInitial().environment.gravity = g;
    }

    if (const ZNSim::Object* ball = sim.GetWorld().Find("ball"))
        UILayout::Value("Ball", "%.1f m/s", ball->velocity.Length());
    UILayout::Value("Z, /", "flippers (or arrows)");
    UILayout::Value("Space", "hold and release to launch");
    return changed;
}
