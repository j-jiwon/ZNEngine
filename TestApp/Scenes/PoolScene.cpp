#include "PoolScene.h"
#include "TestApp/UI/UILayout.h"
#include "ZNFramework/Simulation/Rules/PhysicsRule.h"
#include "ZNFramework/Simulation/Rules/ReturnFallenRule.h"
#include "ZNFramework/Simulation/Rules/VolumeRule.h"
#include "ZNFramework/Simulation/Rules/WalkRule.h"
#include "ZNFramework/Simulation/Rules/WaveRule.h"

using namespace ZNFramework;

PoolScene::PoolScene()
    : WorldScene("pool.json")
{
}

void PoolScene::Initialize()
{
    ZNCamera* cam = new ZNCamera();
    cam->SetPosition(ZNVector3(-9.0f, 6.0f, -10.0f));
    cam->SetTarget(ZNVector3(0.5f, -0.8f, 0.0f));
    cam->SetMoveSpeed(4.0f);
    SetCamera(cam);

    ZNDirectionalLight* light = Platform::CreateDirectionalLight();
    light->SetDirection(ZNVector3(-0.55f, -0.5f, 0.35f));
    light->SetIntensity(3.4f);
    light->SetColor(ZNVector3(1.0f, 0.98f, 0.94f));
    light->SetAmbientIntensity(0.55f);
    SetDirectionalLight(light);
    SetShadowArea(ZNVector3(0.0f, -1.0f, 0.0f), 13.0f, 60.0f);
    SetComparison(ZNVector3(0.0f, 0.0f, 14.0f), ZNVector3(-3.0f, 3.0f, -3.0f), "Near", "Far");

    SetEnvCubemapTexture(GetResourcePath() / L"Textures" / L"qwantani_noon.jpg");
    SetSkyboxTexture(GetResourcePath() / L"Textures" / L"qwantani_noon.jpg");

    AddLook("deck",  ZNVector4(0.62f, 0.57f, 0.50f, 1.0f), 0.85f, 0.0f, SurfacePattern::Paving);
    AddLook("tile",  ZNVector4(0.45f, 0.72f, 0.78f, 1.0f), 0.45f, 0.0f, SurfacePattern::Tiles);
    AddLook("line",  ZNVector4(0.06f, 0.16f, 0.32f, 1.0f), 0.45f, 0.0f, SurfacePattern::Tiles);
    AddLook("board", ZNVector4(0.80f, 0.82f, 0.85f, 1.0f), 0.50f);
    AddLook("post",  ZNVector4(0.40f, 0.43f, 0.47f, 1.0f), 0.60f, 0.0f, SurfacePattern::Brushed);
    AddLook("wood",  ZNVector4(0.62f, 0.42f, 0.22f, 1.0f), 0.70f, 0.0f, SurfacePattern::Wood);
    AddLook("iron",  ZNVector4(0.35f, 0.36f, 0.38f, 1.0f), 0.40f, 1.0f, SurfacePattern::Brushed);
    AddBallLook("ball");
    AddWaterLook("water", ZNVector4(0.04f, 0.30f, 0.46f, 0.55f));

    AddSound("wood", Sounds::Kind::Wood, 4.0f);
    AddSound("ball", Sounds::Kind::Rubber, 5.0f);
    AddSound("iron", Sounds::Kind::Metal, 3.0f);

    SetWalkingYaw(75.0f);
    SetViews({ View::Walk, View::Free });
    LoadWorldFile();
    if (simulation)
        simulation->Play();
}

void PoolScene::AddRules(ZNSim::Simulation& sim)
{
    sim.AddRule(std::make_unique<ZNSim::WaveRule>());
    sim.AddRule(std::make_unique<ZNSim::VolumeRule>());
    sim.AddRule(std::make_unique<ZNSim::WalkRule>());
    sim.AddRule(std::make_unique<ZNSim::PhysicsRule>());
    sim.AddRule(std::make_unique<ZNSim::ReturnFallenRule>(-10.0f));
}

bool PoolScene::RenderPanelControls(ZNSim::Simulation& sim)
{
    float gravity = -sim.GetWorld().GetEnvironment().gravity.y;
    const bool changed = UILayout::Slider("Gravity", &gravity, 0.5f, 25.0f, "%.2f m/s\xC2\xB2");
    if (changed)
        sim.GetWorld().GetEnvironment().gravity.y = sim.GetInitial().environment.gravity.y = -gravity;
    RenderWalkHelp();
    return changed;
}
