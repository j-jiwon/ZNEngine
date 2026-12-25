#include "HouseScene.h"
#include <imgui.h>

using namespace ZNFramework;

namespace
{
    // The house itself: in the way when the pipes are what matters.
    constexpr const char* kHouseLooks[] = { "brick", "wall", "floor", "ceiling", "roof", "concrete", "beam", "stairs", "door", "window" };

    struct Storey { const char* name; const char* group; };
    constexpr Storey kStoreys[] = { { "Roof", "roof" }, { "Upper floor", "level_2" }, { "Lower floor", "level_1" }, { "Foundation", "ground" } };

    struct Part
    {
        const char* name;
        ZNVector4   color;   // of the first look, as a legend. Without one: alpha 0
        std::vector<const char*> looks;
    };
    const Part kParts[] = {
        { "Cold water",  ZNVector4(0.05f, 0.30f, 0.90f, 1.0f), { "pipe_cold" } },
        { "Hot water",   ZNVector4(0.85f, 0.10f, 0.06f, 1.0f), { "pipe_hot" } },
        { "Heating",     ZNVector4(0.90f, 0.42f, 0.04f, 1.0f), { "pipe_heating" } },
        { "Drain",       ZNVector4(0.24f, 0.20f, 0.17f, 1.0f), { "pipe_drain" } },
        { "Rain",        ZNVector4(0.10f, 0.52f, 0.50f, 1.0f), { "pipe_rain" } },
        { "Baths, taps, boilers", ZNVector4(0, 0, 0, 0), { "ceramic", "chrome", "steel", "machine" } },
        { "Electric",    ZNVector4(0.95f, 0.72f, 0.05f, 1.0f), { "outlet", "switch", "panel", "lamp", "device", "appliance" } },
        { "Furniture",   ZNVector4(0, 0, 0, 0), { "cabinet", "counter", "cloth", "table" } },
    };
}

HouseScene::HouseScene()
    : WorldScene("duplex.json"), storeysShown(std::size(kStoreys), true), partsShown(std::size(kParts), true)
{
}

void HouseScene::Initialize()
{
    ZNCamera* cam = new ZNCamera();
    cam->SetPosition(ZNVector3(-10.5f, 7.0f, -10.0f));
    cam->SetTarget(ZNVector3(0.0f, 2.2f, 0.0f));
    cam->SetMoveSpeed(5.0f);
    SetCamera(cam);

    ZNDirectionalLight* light = Platform::CreateDirectionalLight();
    light->SetDirection(ZNVector3(0.55f, -0.8f, 0.35f));
    light->SetIntensity(2.2f);
    light->SetColor(ZNVector3(1.0f, 0.97f, 0.92f));
    light->SetAmbientIntensity(1.0f);
    SetDirectionalLight(light);
    SetShadowArea(ZNVector3(0.0f, 2.0f, 0.0f), 14.0f, 60.0f);
    SetComparison(ZNVector3(12.0f, 0.0f, 0.0f), ZNVector3(0.5f, 3.5f, -5.5f), "Left", "Right");

    SetEnvCubemapTexture(GetResourcePath() / L"Textures" / L"studio_grey.jpg");
    SetSkyboxTexture(GetResourcePath() / L"Textures" / L"studio_grey.jpg");

    AddLook("brick",    ZNVector4(0.55f, 0.30f, 0.22f, 1.0f), 0.90f);
    AddLook("wall",     ZNVector4(0.78f, 0.75f, 0.69f, 1.0f), 0.90f);
    AddLook("floor",    ZNVector4(0.45f, 0.32f, 0.21f, 1.0f), 0.65f);
    AddLook("ceiling",  ZNVector4(0.80f, 0.79f, 0.76f, 1.0f), 0.95f);
    AddLook("roof",     ZNVector4(0.22f, 0.22f, 0.24f, 1.0f), 0.90f);
    AddLook("concrete", ZNVector4(0.45f, 0.45f, 0.44f, 1.0f), 0.90f);
    AddLook("beam",     ZNVector4(0.35f, 0.37f, 0.40f, 1.0f), 0.45f, 1.0f);
    AddLook("stairs",   ZNVector4(0.55f, 0.38f, 0.23f, 1.0f), 0.60f);
    AddLook("door",     ZNVector4(0.40f, 0.24f, 0.13f, 1.0f), 0.55f);
    AddLook("window",   ZNVector4(0.62f, 0.48f, 0.32f, 1.0f), 0.55f);
    AddVolumeLook("glass", ZNVector4(0.45f, 0.68f, 0.78f, 0.16f));

    for (const Part& part : kParts)
        for (const char* look : part.looks)
            if (part.color.w > 0.0f)
                AddLook(look, part.color, 0.40f);
    AddLook("ceramic",   ZNVector4(0.88f, 0.88f, 0.86f, 1.0f), 0.20f);
    AddLook("chrome",    ZNVector4(0.75f, 0.76f, 0.78f, 1.0f), 0.18f, 1.0f);
    AddLook("steel",     ZNVector4(0.62f, 0.63f, 0.65f, 1.0f), 0.30f, 1.0f);
    AddLook("machine",   ZNVector4(0.35f, 0.42f, 0.50f, 1.0f), 0.45f);
    AddLook("panel",     ZNVector4(0.85f, 0.38f, 0.03f, 1.0f), 0.45f);
    AddLook("appliance", ZNVector4(0.80f, 0.80f, 0.82f, 1.0f), 0.35f);
    AddLook("device",    ZNVector4(0.70f, 0.69f, 0.66f, 1.0f), 0.50f);
    AddLook("cabinet",   ZNVector4(0.62f, 0.47f, 0.32f, 1.0f), 0.60f);
    AddLook("counter",   ZNVector4(0.30f, 0.29f, 0.28f, 1.0f), 0.35f);
    AddLook("cloth",     ZNVector4(0.28f, 0.36f, 0.48f, 1.0f), 0.95f);
    AddLook("table",     ZNVector4(0.34f, 0.22f, 0.13f, 1.0f), 0.50f);

    HideBackFaces(true);   // walls, floors and roof touch each other; seen when the camera is inside a wall
    ShowHouse(house);
    ShowPart(std::size(kParts) - 1, false);   // furniture stands in front of the pipes
    LoadWorldFile();
}

void HouseScene::ShowHouse(Showing showing)
{
    house = showing;
    for (const char* look : kHouseLooks)
        SetShowing(look, showing);
}

void HouseScene::ShowPart(size_t index, bool shown)
{
    partsShown[index] = shown;
    for (const char* look : kParts[index].looks)
        SetShowing(look, shown ? Showing::Solid : Showing::Hidden);
}

void HouseScene::OnKeyboardEvent(const KeyboardEvent& event)
{
    if (event.state == KEY_STATE::DOWN && event.type == KEY_TYPE::KEY_X)
        ShowHouse(house == Showing::Solid ? Showing::SeeThrough : Showing::Solid);
    else
        WorldScene::OnKeyboardEvent(event);
}

// What is shown, not a condition: the same for both worlds.
bool HouseScene::RenderPanelControls(ZNSim::Simulation&)
{
    ImGui::TextUnformatted("Walls and floors (X)");
    int showing = static_cast<int>(house);
    bool changed = ImGui::RadioButton("Solid", &showing, static_cast<int>(Showing::Solid));
    ImGui::SameLine();
    changed |= ImGui::RadioButton("See-through", &showing, static_cast<int>(Showing::SeeThrough));
    ImGui::SameLine();
    changed |= ImGui::RadioButton("Hidden", &showing, static_cast<int>(Showing::Hidden));
    if (changed)
        ShowHouse(static_cast<Showing>(showing));
    if (house == Showing::SeeThrough)
    {
        float percent = GetSeeThroughOpacity() * 100.0f;
        if (ImGui::SliderFloat("Opacity", &percent, 0.5f, 60.0f, "%.1f %%", ImGuiSliderFlags_Logarithmic | ImGuiSliderFlags_AlwaysClamp))
            SetSeeThroughOpacity(percent / 100.0f);
    }

    ImGui::Separator();
    for (size_t i = 0; i < std::size(kStoreys); ++i)
    {
        bool shown = storeysShown[i];
        if (ImGui::Checkbox(kStoreys[i].name, &shown))
        {
            storeysShown[i] = shown;
            SetGroupShown(kStoreys[i].group, shown);
        }
    }
    ImGui::Separator();
    for (size_t i = 0; i < std::size(kParts); ++i)
    {
        const Part& part = kParts[i];
        ImGui::PushID(part.name);
        const float size = ImGui::GetFrameHeight();
        if (part.color.w > 0.0f)
            ImGui::ColorButton("##color", ImVec4(part.color.x, part.color.y, part.color.z, 1.0f), ImGuiColorEditFlags_NoTooltip | ImGuiColorEditFlags_NoDragDrop, ImVec2(size, size));
        else
            ImGui::Dummy(ImVec2(size, size));
        ImGui::SameLine();
        bool shown = partsShown[i];
        if (ImGui::Checkbox(part.name, &shown))
            ShowPart(i, shown);
        ImGui::PopID();
    }
    return false;
}
