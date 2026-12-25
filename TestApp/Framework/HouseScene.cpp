#include "HouseScene.h"
#include "ZNSim/PlumbingRule.h"
#include <imgui.h>
#include <algorithm>
#include <cmath>
#include <unordered_map>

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
        { "Baths, taps, boilers", ZNVector4(0, 0, 0, 0), { "ceramic", "chrome", "steel", "machine", "shower" } },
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
    AddVolumeLook("shower",  ZNVector4(0.80f, 0.86f, 0.90f, 0.12f));   // else nobody sees the water in it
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
    AddWaterBeads("pipe_cold",  ZNVector4(0.10f, 0.50f, 0.90f, 1.0f), ZNVector3(0.05f, 0.75f, 2.4f));
    AddWaterBeads("pipe_hot",   ZNVector4(0.90f, 0.30f, 0.10f, 1.0f), ZNVector3(2.4f, 0.45f, 0.05f));
    AddWaterBeads("pipe_drain", ZNVector4(0.45f, 0.60f, 0.30f, 1.0f), ZNVector3(0.45f, 0.75f, 0.10f));
    AddFixtureWater(ZNVector4(0.16f, 0.50f, 0.80f, 0.55f));
    ShowHouse(house);
    ShowPart(std::size(kParts) - 1, false);   // furniture stands in front of the pipes
    LoadWorldFile();
    if (simulation)
        simulation->Play();   // nothing happens until a tap is opened
}

void HouseScene::AddRules(ZNSim::Simulation& sim)
{
    sim.AddRule(std::make_unique<ZNSim::PlumbingRule>());
}

// By family, and from the top down.
std::vector<HouseScene::Fixture> HouseScene::FixturesOf(const ZNSim::World& world)
{
    using Type = ZNSim::PipePart::Type;
    const std::vector<ZNSim::PipePart>& parts = world.GetPlumbing();
    std::unordered_map<std::string, int> mainOf;   // by point
    for (size_t i = 0; i < parts.size(); ++i)
        if (parts[i].type == Type::Main)
            mainOf[parts[i].to] = static_cast<int>(i);
    for (bool more = true; more;)
    {
        more = false;
        for (const ZNSim::PipePart& part : parts)
        {
            if (part.type != Type::Pipe || part.drain)
                continue;
            const auto from = mainOf.find(part.from), to = mainOf.find(part.to);
            if ((from == mainOf.end()) == (to == mainOf.end()))
                continue;
            const int own = from == mainOf.end() ? to->second : from->second;
            mainOf[part.from] = mainOf[part.to] = own;
            more = true;
        }
    }

    std::unordered_map<std::string, int> basinAt;
    for (size_t i = 0; i < parts.size(); ++i)
        if (parts[i].type == Type::Basin)
            basinAt[parts[i].from] = static_cast<int>(i);
    std::vector<Fixture> fixtures;
    for (size_t i = 0; i < parts.size(); ++i)
    {
        const ZNSim::PipePart& part = parts[i];
        if (part.type != Type::Tap && part.type != Type::Cistern)
            continue;
        const auto basin = basinAt.find(part.to);
        const std::string& name = basin == basinAt.end() ? part.to : parts[basin->second].to;
        auto own = std::find_if(fixtures.begin(), fixtures.end(), [&](const Fixture& f) { return f.name == name; });
        if (own == fixtures.end())
        {
            fixtures.push_back({ name, mainOf[part.from] });
            own = fixtures.end() - 1;
            own->basin = basin == basinAt.end() ? -1 : basin->second;
        }
        own->position = part.position;
        (part.type == Type::Cistern ? own->cistern : part.name.ends_with("_hot") ? own->hot : own->cold) = static_cast<int>(i);
    }
    const auto storey = [](const Fixture& f) { return f.position.y > 2.8f ? 0 : 1; };
    std::sort(fixtures.begin(), fixtures.end(), [&](const Fixture& a, const Fixture& b) {
        return std::make_tuple(a.main, storey(a), a.name) < std::make_tuple(b.main, storey(b), b.name);
    });
    return fixtures;
}

// The fixture closest to the line, and of those behind each other the nearest. Walls are no obstacle unless they are solid; then only what is near counts.
bool HouseScene::OnClickRay(const ZNSim::World& world, const ZNVector3& eye, const ZNVector3& way)
{
    const float reach = house == Showing::Solid ? 4.0f : 100.0f;
    const Fixture* hit = nullptr;
    bool  intoBasin = false;
    float best = 0.0f;
    const std::vector<Fixture> fixtures = FixturesOf(world);
    const auto offer = [&](const Fixture& fixture, const ZNVector3& place, float wide, bool basin) {
        const ZNVector3 to = place - eye;
        const float along = to.x * way.x + to.y * way.y + to.z * way.z;
        const float beside = (to - way * along).Length();
        const float score = along + 10.0f * beside;
        if (along > 0.0f && along < reach && beside < wide + 0.01f * along && (!hit || score < best))
        {
            hit = &fixture;
            intoBasin = basin;
            best = score;
        }
    };
    for (const Fixture& fixture : fixtures)
    {
        offer(fixture, fixture.position, 0.12f, false);
        if (fixture.basin >= 0)
        {
            const ZNSim::PipePart& basin = world.GetPlumbing()[fixture.basin];
            offer(fixture, basin.position + ZNVector3(0.0f, 0.5f * basin.rings.back().height, 0.0f), 0.8f * basin.rings.back().RadiusAt(0.0f), true);
        }
    }
    if (!hit)
        return false;
    const auto control = [&](int part) { return world.GetPlumbing()[part].control; };
    if (hit->cistern >= 0)
        SetControl(control(hit->cistern), true);
    else if (intoBasin)
        SetControl(control(hit->basin), !world.IsControlOn(control(hit->basin)));
    else if (hit->cold >= 0 && hit->hot >= 0)
    {
        const bool cold = world.IsControlOn(control(hit->cold)), hot = world.IsControlOn(control(hit->hot));
        SetControl(control(hit->cold), !hot);
        SetControl(control(hit->hot), cold);
    }
    return true;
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

// How much every family gets, and what is open. Taps are the same in both worlds, the pressure is not.
bool HouseScene::RenderWater(ZNSim::Simulation& sim)
{
    ZNSim::World& world = sim.GetWorld();
    std::vector<ZNSim::PipePart>& parts = world.GetPlumbing();
    const std::vector<ZNSim::PipeFlow>& flows = world.GetPipeFlows();
    bool changed = false;
    int  family = -1;
    bool unfolded = false, open = false;   // the list of taps, and the table in it
    const auto tap = [&](const char* id, int part) {
        ImGui::TableNextColumn();
        if (part < 0)
            return;
        bool on = world.IsControlOn(parts[part].control);
        if (ImGui::Checkbox(id, &on))
            SetControl(parts[part].control, on);
    };
    const auto close = [&] {
        if (open)
            ImGui::EndTable();
        if (unfolded)
            ImGui::TreePop();
        if (family >= 0)
            ImGui::PopID();
        unfolded = open = false;
    };
    for (const Fixture& fixture : FixturesOf(world))
    {
        if (fixture.main != family)
        {
            close();
            family = fixture.main;
            ImGui::PushID(family);
            ZNSim::PipePart& main = parts[family];
            ImGui::Text("%s   %.2f l/s   %.1f l so far", main.name.c_str(), flows[family].liters, flows[family].total);
            if (ImGui::SliderFloat("Pressure", &main.bar, 0.1f, 6.0f, "%.1f bar", ImGuiSliderFlags_AlwaysClamp))
            {
                sim.GetInitial().plumbing[family] = main;
                changed = true;
            }
            unfolded = ImGui::TreeNode("Taps");
            if (unfolded)
            {
                open = ImGui::BeginTable("taps", 7, ImGuiTableFlags_SizingFixedFit);
                for (const char* title : { "", "Cold", "Hot", "Drain", "cm", "l/s", "bar" })
                    if (open)
                        ImGui::TableSetupColumn(title);
                if (open)
                    ImGui::TableHeadersRow();
            }
        }
        if (!open)
            continue;
        ImGui::PushID(fixture.name.c_str());
        ImGui::TableNextColumn();
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(fixture.name.c_str());
        if (fixture.cistern >= 0)
        {
            ImGui::TableNextColumn();
            if (ImGui::SmallButton("Flush"))
                SetControl(parts[fixture.cistern].control, true);
            ImGui::TableNextColumn();
            ImGui::Text("%.0f %%", 100.0f * flows[fixture.cistern].level);
        }
        else
        {
            tap("##cold", fixture.cold);
            tap("##hot", fixture.hot);
        }
        tap("##drain", fixture.cistern >= 0 ? -1 : fixture.basin);
        ImGui::TableNextColumn();
        if (fixture.basin >= 0)
            ImGui::Text("%.1f", 100.0f * flows[fixture.basin].depth);
        float liters = 0.0f, bar = 0.0f;
        for (const int part : { fixture.cold, fixture.hot, fixture.cistern })
            if (part >= 0)
            {
                liters += flows[part].liters;
                bar = flows[part].bar;
            }
        ImGui::TableNextColumn();
        ImGui::Text("%.3f", liters);
        ImGui::TableNextColumn();
        ImGui::Text("%.2f", bar);
        ImGui::PopID();
    }
    close();
    if (ImGui::Button("Close all taps"))
        for (const ZNSim::PipePart& part : parts)
            if (part.type == ZNSim::PipePart::Type::Tap)
                SetControl(part.control, false);
    return changed;
}

bool HouseScene::RenderPanelControls(ZNSim::Simulation& sim)
{
    ImGui::TextUnformatted("Click a tap, a basin (plug) or a toilet:");
    const bool changed = RenderWater(sim);

    // What is shown, not a condition: the same for both worlds.
    ImGui::Separator();
    ImGui::TextUnformatted("Walls and floors (X)");
    int showing = static_cast<int>(house);
    bool other = ImGui::RadioButton("Solid", &showing, static_cast<int>(Showing::Solid));
    ImGui::SameLine();
    other |= ImGui::RadioButton("See-through", &showing, static_cast<int>(Showing::SeeThrough));
    ImGui::SameLine();
    other |= ImGui::RadioButton("Hidden", &showing, static_cast<int>(Showing::Hidden));
    if (other)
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
    return changed;
}
