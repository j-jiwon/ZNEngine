#include "VolumeScene.h"
#include "ZNFramework/Simulation/Rules/PhysicsRule.h"
#include "ZNFramework/Simulation/Rules/VolumeRule.h"
#include "ZNFramework/Simulation/Rules/WaveRule.h"

using namespace ZNFramework;

VolumeScene::VolumeScene()
    : WorldScene("volumes.json")
{
}

void VolumeScene::Initialize()
{
    ZNCamera* cam = new ZNCamera();
    cam->SetPosition(ZNVector3(0.0f, 6.0f, -14.5f));
    cam->SetTarget(ZNVector3(0.0f, 3.2f, 0.0f));
    cam->SetMoveSpeed(4.0f);
    SetCamera(cam);

    ZNDirectionalLight* light = Platform::CreateDirectionalLight();
    light->SetDirection(ZNVector3(-0.4f, -0.8f, 0.5f));
    light->SetIntensity(3.4f);
    light->SetColor(ZNVector3(1.0f, 1.0f, 1.0f));
    light->SetAmbientIntensity(0.55f);
    SetDirectionalLight(light);
    SetShadowArea(ZNVector3(0.0f, 2.0f, 0.0f), 12.0f, 60.0f);
    SetComparison(ZNVector3(0.0f, -8.5f, 0.0f), ZNVector3(0.8f, -4.0f, -11.5f), "Upper", "Lower");

    SetEnvCubemapTexture(GetResourcePath() / L"Textures" / L"studio_grey.jpg");
    SetSkyboxTexture(GetResourcePath() / L"Textures" / L"studio_grey.jpg");

    AddLook("floor", ZNVector4(0.32f, 0.34f, 0.37f, 1.0f), 0.80f, 0.0f, SurfacePattern::Concrete);
    AddLook("crate", ZNVector4(0.62f, 0.42f, 0.22f, 1.0f), 0.70f, 0.0f, SurfacePattern::Wood);
    AddLook("iron", ZNVector4(0.35f, 0.36f, 0.38f, 1.0f), 0.40f, 1.0f, SurfacePattern::Brushed);
    AddBallLook("ball");
    AddVolumeLook("moon", ZNVector4(0.75f, 0.72f, 0.45f, 0.30f));
    AddVolumeLook("upside_down", ZNVector4(0.80f, 0.25f, 0.45f, 0.30f));
    AddWaterLook("water", ZNVector4(0.08f, 0.35f, 0.70f, 0.38f));
    AddWaterLook("slime", ZNVector4(0.20f, 0.60f, 0.12f, 0.50f), 0.0f);

    AddSound("ball", Sounds::Kind::Rubber, 8.0f);
    AddSound("crate", Sounds::Kind::Wood, 8.0f);
    AddSound("iron", Sounds::Kind::Metal, 8.0f);

    LoadWorldFile();
}

void VolumeScene::AddRules(ZNSim::Simulation& sim)
{
    sim.AddRule(std::make_unique<ZNSim::WaveRule>());
    sim.AddRule(std::make_unique<ZNSim::VolumeRule>());
    sim.AddRule(std::make_unique<ZNSim::PhysicsRule>());
}
