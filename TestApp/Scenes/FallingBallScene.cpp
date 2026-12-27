#include "FallingBallScene.h"
#include "TestApp/UI/UILayout.h"
#include "ZNFramework/Simulation/Rules/PhysicsRule.h"
#include <imgui.h>

using namespace ZNFramework;

FallingBallScene::FallingBallScene()
    : WorldScene("falling_ball.json")
{
}

void FallingBallScene::Initialize()
{
    ZNCamera* cam = new ZNCamera();
    cam->SetPosition(ZNVector3(0.5f, 5.0f, -15.0f));
    cam->SetRotation(0.0f, 0.0f);
    cam->SetMoveSpeed(4.0f);
    SetCamera(cam);

    ZNDirectionalLight* light = Platform::CreateDirectionalLight();
    light->SetDirection(ZNVector3(-0.5f, -0.6f, 0.6f));
    light->SetIntensity(3.4f);
    light->SetColor(ZNVector3(1.0f, 1.0f, 1.0f));
    light->SetAmbientIntensity(0.55f);
    SetDirectionalLight(light);
    SetShadowArea(ZNVector3(0.0f, 5.0f, 0.0f), 15.0f, 60.0f);
    SetComparison(ZNVector3(14.0f, 0.0f, 0.0f), ZNVector3(12.0f, 0.0f, -20.0f), "Left", "Right");

    SetEnvCubemapTexture(GetResourcePath() / L"Textures" / L"studio_grey.jpg");
    SetSkyboxTexture(GetResourcePath() / L"Textures" / L"studio_grey.jpg");

    AddLook("floor", ZNVector4(0.32f, 0.34f, 0.37f, 1.0f), 0.80f, 0.0f, SurfacePattern::Concrete);
    AddLook("ramp", ZNVector4(0.20f, 0.42f, 0.55f, 1.0f), 0.60f);
    AddLook("crate", ZNVector4(0.62f, 0.42f, 0.22f, 1.0f), 0.70f, 0.0f, SurfacePattern::Wood);
    AddLook("pole", ZNVector4(0.25f, 0.27f, 0.30f, 1.0f), 0.60f, 0.0f, SurfacePattern::Brushed);
    AddLook("mark", ZNVector4(0.95f, 0.70f, 0.10f, 1.0f), 0.50f);
    AddBallLook("ball");

    AddSound("ball", Sounds::Kind::Rubber, 10.0f);
    AddSound("crate", Sounds::Kind::Wood, 10.0f);

    SetViews({ View::Free, View::Follow }, "ball", 7.0f);
    LoadWorldFile();
}

void FallingBallScene::AddRules(ZNSim::Simulation& sim)
{
    sim.AddRule(std::make_unique<ZNSim::PhysicsRule>());
}

bool FallingBallScene::RenderPanelControls(ZNSim::Simulation& sim)
{
    // Written to both: the running world changes now, and Reset() keeps the new condition.
    float gravity = sim.GetWorld().GetEnvironment().gravity.y;
    const bool changed = UILayout::Slider("Gravity", &gravity, -25.0f, 5.0f, "%.2f m/s\xC2\xB2");
    if (changed)
    {
        sim.GetWorld().GetEnvironment().gravity.y = gravity;
        sim.GetInitial().environment.gravity.y = gravity;
    }

    if (const ZNSim::Object* ball = sim.GetWorld().Find("ball"))
    {
        UILayout::Value("Height", "%.3f m", ball->pose.position.y);
        UILayout::Value("Speed", "%.3f m/s", ball->velocity.Length());
    }
    return changed;
}
