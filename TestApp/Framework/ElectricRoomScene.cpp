#include "ElectricRoomScene.h"
#include "ZNSim/CircuitRule.h"
#include "ZNSim/DriveRule.h"
#include <imgui.h>

using namespace ZNFramework;

ElectricRoomScene::ElectricRoomScene()
    : WorldScene("electric_room.json")
{
}

void ElectricRoomScene::Initialize()
{
    ZNCamera* cam = new ZNCamera();
    cam->SetPosition(ZNVector3(0.0f, 1.5f, -2.6f));
    cam->SetTarget(ZNVector3(0.0f, 1.3f, 2.0f));
    cam->SetMoveSpeed(2.0f);
    SetCamera(cam);

    // Night: just enough to find the switch.
    ZNDirectionalLight* light = Platform::CreateDirectionalLight();
    light->SetDirection(ZNVector3(-0.3f, -0.5f, 0.8f));
    light->SetIntensity(0.10f);
    light->SetColor(ZNVector3(0.55f, 0.70f, 1.0f));
    light->SetAmbientIntensity(0.10f);
    SetDirectionalLight(light);
    SetShadowArea(ZNVector3(0.0f, 1.3f, 2.0f), 4.0f, 40.0f);
    SetComparison(ZNVector3(5.6f, 0.0f, 0.0f), ZNVector3(2.8f, 0.0f, -4.2f), "Left", "Right");

    SetEnvCubemapTexture(GetResourcePath() / L"Textures" / L"studio_grey.jpg");

    AddLook("wall",   ZNVector4(0.72f, 0.68f, 0.60f, 1.0f), 0.90f);
    AddLook("floor",  ZNVector4(0.36f, 0.22f, 0.13f, 1.0f), 0.60f);
    AddLook("wood",   ZNVector4(0.50f, 0.31f, 0.17f, 1.0f), 0.55f);
    AddLook("shade",  ZNVector4(0.08f, 0.20f, 0.18f, 1.0f), 0.40f);
    AddLook("plastic", ZNVector4(0.88f, 0.88f, 0.85f, 1.0f), 0.35f);
    AddLook("metal",  ZNVector4(0.45f, 0.47f, 0.50f, 1.0f), 0.40f, 1.0f);
    AddLook("cable",  ZNVector4(0.10f, 0.10f, 0.11f, 1.0f), 0.60f);
    AddLook("cloth",  ZNVector4(0.14f, 0.24f, 0.42f, 1.0f), 0.95f);
    AddLampLook("bulb", ZNVector4(0.80f, 0.78f, 0.72f, 1.0f), ZNVector3(3.0f, 2.2f, 1.3f), 3.0f, 7.0f);

    LoadWorldFile();
    if (simulation)
        simulation->Play();   // nothing happens until the switch is used
}

void ElectricRoomScene::AddRules(ZNSim::Simulation& sim)
{
    sim.AddRule(std::make_unique<ZNSim::DriveRule>());
    sim.AddRule(std::make_unique<ZNSim::CircuitRule>());
}

void ElectricRoomScene::Toggle(const std::string& control)
{
    if (simulation)
        SetControl(control, !simulation->GetWorld().IsControlOn(control));
}

void ElectricRoomScene::OnKeyboardEvent(const KeyboardEvent& event)
{
    if (event.state == KEY_STATE::DOWN && event.type == KEY_TYPE::KEY_L)
        Toggle("light");
    else
        WorldScene::OnKeyboardEvent(event);
}

// A part of the circuit that is a switch, or the piece on it that moves along.
void ElectricRoomScene::OnClick(const ZNSim::Object& object)
{
    if (object.drive)
        return Toggle(object.drive->control);
    for (const ZNSim::CircuitPart& part : simulation->GetWorld().GetCircuit())
        if (part.type == ZNSim::CircuitPart::Type::Switch && part.name == object.name)
            return Toggle(part.control);
}

bool ElectricRoomScene::RenderPanelControls(ZNSim::Simulation& sim)
{
    bool on = sim.GetWorld().IsControlOn("light");
    if (ImGui::Checkbox("Light (L, or click the switch)", &on))
        Toggle("light");
    return false;   // not a condition: both worlds are switched together
}
