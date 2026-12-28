#include "ElectricRoomScene.h"
#include "TestApp/UI/UILayout.h"
#include "ZNFramework/Simulation/Rules/CircuitRule.h"
#include "ZNFramework/Simulation/Rules/DriveRule.h"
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

    AddLook("wall",   ZNVector4(0.72f, 0.68f, 0.60f, 1.0f), 0.90f, 0.0f, SurfacePattern::Plaster);
    AddLook("floor",  ZNVector4(0.36f, 0.22f, 0.13f, 1.0f), 0.60f, 0.0f, SurfacePattern::Planks);
    AddLook("wood",   ZNVector4(0.50f, 0.31f, 0.17f, 1.0f), 0.55f, 0.0f, SurfacePattern::Wood);
    AddLook("shade",  ZNVector4(0.08f, 0.20f, 0.18f, 1.0f), 0.40f);
    AddLook("plastic", ZNVector4(0.88f, 0.88f, 0.85f, 1.0f), 0.35f);
    AddLook("metal",  ZNVector4(0.45f, 0.47f, 0.50f, 1.0f), 0.40f, 1.0f, SurfacePattern::Brushed);
    AddWireLook("cable", ZNVector4(0.10f, 0.10f, 0.11f, 1.0f));
    AddLook("cloth",  ZNVector4(0.14f, 0.24f, 0.42f, 1.0f), 0.95f, 0.0f, SurfacePattern::Fabric);
    AddLampLook("bulb", ZNVector4(0.80f, 0.78f, 0.72f, 1.0f), ZNVector3(3.0f, 2.2f, 1.3f), 3.0f, 7.0f, true);
    AddLook("steel",  ZNVector4(0.70f, 0.71f, 0.72f, 1.0f), 0.30f, 1.0f, SurfacePattern::Brushed);
    AddLook("dark",   ZNVector4(0.07f, 0.07f, 0.08f, 1.0f), 0.50f);
    AddLook("lever",  ZNVector4(0.90f, 0.35f, 0.05f, 1.0f), 0.40f);
    AddLampLook("hot",      ZNVector4(0.16f, 0.12f, 0.11f, 1.0f), ZNVector3(3.2f, 0.75f, 0.15f), 1.6f, 2.5f);
    AddLampLook("pilot",    ZNVector4(0.10f, 0.14f, 0.20f, 1.0f), ZNVector3(0.25f, 1.0f, 3.2f), 0.35f, 0.8f);

    LoadWorldFile();
    if (simulation)
        simulation->Play();   // nothing happens until the switch is used
}

void ElectricRoomScene::AddRules(ZNSim::Simulation& sim)
{
    sim.AddRule(std::make_unique<ZNSim::DriveRule>());
    sim.AddRule(std::make_unique<ZNSim::CircuitRule>());
}

void ElectricRoomScene::OnKeyboardEvent(const KeyboardEvent& event)
{
    if (simulation && event.state == KEY_STATE::DOWN && event.type == KEY_TYPE::KEY_L)
        SetControl("light", !simulation->GetWorld().IsControlOn("light"));
    else
        WorldScene::OnKeyboardEvent(event);
}

// Which control an object works: the piece that moves with it, the switch or breaker of that name, or
// the switch of the device it belongs to ("kettle_handle" and "kettle" belong to the control "kettle").
void ElectricRoomScene::OnClick(const ZNSim::World& world, const ZNSim::Object& object)
{
    const auto toggle = [&](const std::string& control) { SetControl(control, !world.IsControlOn(control)); };
    if (object.drive)
        return toggle(object.drive->control);
    const std::string device = object.name.substr(0, object.name.find('_'));
    for (const ZNSim::CircuitPart& part : world.GetCircuit())
        if (!part.control.empty() && (part.name == object.name || part.control == device))
            return toggle(part.control);
}

// Everything that can be switched, by the name of its control.
bool ElectricRoomScene::RenderPanelControls(ZNSim::Simulation& sim)
{
    using Type = ZNSim::CircuitPart::Type;
    UILayout::Hint("Click things in the room, or here:");
    if (!ImGui::BeginTable("switches", 2, ImGuiTableFlags_SizingStretchSame))
        return false;
    for (const ZNSim::CircuitPart& part : sim.GetWorld().GetCircuit())
    {
        if (part.type != Type::Switch && part.type != Type::Breaker)
            continue;
        const bool breaker = part.type == Type::Breaker;   // its control being on means that it is off
        bool on = sim.GetWorld().IsControlOn(part.control) != breaker;
        ImGui::TableNextColumn();
        if (UILayout::Checkbox(UILayout::Readable(breaker ? part.name : part.control).c_str(), &on))
            SetControl(part.control, on != breaker);
    }
    ImGui::EndTable();
    return false;   // not a condition: both worlds are switched together
}
