#include "HouseScene.h"
#include "ZNSim/CircuitRule.h"
#include "ZNSim/HeatRule.h"
#include "ZNSim/PlumbingRule.h"
#include <imgui.h>
#include <algorithm>
#include <cmath>
#include <functional>
#include <map>
#include <set>
#include <unordered_map>
#include <unordered_set>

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
        { "Wires",       ZNVector4(0.16f, 0.16f, 0.18f, 1.0f), { "cable" } },
        { "Furniture",   ZNVector4(0, 0, 0, 0), { "cabinet", "counter", "cloth", "table" } },
    };

    // Of its shape, in the world: meshes have their origin anywhere.
    ZNVector3 MiddleOf(const ZNSim::Object& object)
    {
        if (!object.shape.triangles || object.shape.triangles->empty())
            return object.pose.position;
        ZNVector3 low = object.shape.triangles->front(), high = low;
        for (const ZNVector3& corner : *object.shape.triangles)
        {
            low = ZNVector3((std::min)(low.x, corner.x), (std::min)(low.y, corner.y), (std::min)(low.z, corner.z));
            high = ZNVector3((std::max)(high.x, corner.x), (std::max)(high.y, corner.y), (std::max)(high.z, corner.z));
        }
        return object.pose.position + object.pose.rotation.Rotate((low + high) * 0.5f);
    }

    // {part: family}. Families share no wires, so each is what hangs together with a source "power_1_a".
    std::unordered_map<std::string, std::string> FamiliesOf(const ZNSim::World& world)
    {
        std::unordered_map<std::string, std::string> ofPoint, ofPart;
        for (const ZNSim::CircuitPart& part : world.GetCircuit())
            if (part.type == ZNSim::CircuitPart::Type::Source)
                ofPoint[part.from] = ofPoint[part.to] = part.name.substr(6, part.name.rfind('_') - 6);
        for (bool more = true; more;)
        {
            more = false;
            for (const ZNSim::CircuitPart& part : world.GetCircuit())
            {
                if (ofPart.count(part.name))
                    continue;
                const auto from = ofPoint.find(part.from), to = ofPoint.find(part.to);
                if (from == ofPoint.end() && to == ofPoint.end())
                    continue;
                const std::string family = from == ofPoint.end() ? to->second : from->second;
                ofPoint[part.from] = ofPoint[part.to] = ofPart[part.name] = family;
                more = true;
            }
        }
        return ofPart;
    }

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
    SetDirectionalLight(light);
    SetShadowArea(ZNVector3(0.0f, 2.0f, 0.0f), 14.0f, 60.0f);
    SetComparison(ZNVector3(12.0f, 0.0f, 0.0f), ZNVector3(0.5f, 3.5f, -5.5f), "Left", "Right");

    SetEnvCubemapTexture(GetResourcePath() / L"Textures" / L"studio_grey.jpg");
    ApplyDaylight();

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
    AddLook("panel",     ZNVector4(0.85f, 0.38f, 0.03f, 1.0f), 0.45f);
    AddLook("device",    ZNVector4(0.70f, 0.69f, 0.66f, 1.0f), 0.50f);
    AddLook("cabinet",   ZNVector4(0.62f, 0.47f, 0.32f, 1.0f), 0.60f);
    AddLook("counter",   ZNVector4(0.30f, 0.29f, 0.28f, 1.0f), 0.35f);
    AddLook("cloth",     ZNVector4(0.28f, 0.36f, 0.48f, 1.0f), 0.95f);
    AddLook("table",     ZNVector4(0.34f, 0.22f, 0.13f, 1.0f), 0.50f);

    AddWireLook("cable", ZNVector4(0.16f, 0.16f, 0.18f, 1.0f), false);
    AddLampLook("lamp",      ZNVector4(0.86f, 0.84f, 0.78f, 1.0f), ZNVector3(3.0f, 2.2f, 1.2f), 2.5f, 6.0f);
    AddLampLook("outlet",    kParts[6].color, ZNVector3(3.0f, 0.9f, 0.15f), 0.0f, 1.0f);
    AddLampLook("appliance", ZNVector4(0.80f, 0.80f, 0.82f, 1.0f), ZNVector3(0.9f, 0.55f, 0.15f), 0.0f, 1.0f);
    AddLampLook("machine",   ZNVector4(0.35f, 0.42f, 0.50f, 1.0f), ZNVector3(0.40f, 0.20f, 0.04f), 0.0f, 1.0f);

    HideBackFaces(true);   // walls, floors and roof touch each other; seen when the camera is inside a wall
    AddWarmthBeads({ "pipe_cold", "pipe_hot" });
    AddWaterBeads("pipe_drain", ZNVector4(0.50f, 0.50f, 0.54f, 1.0f), ZNVector3(0.32f, 0.32f, 0.38f));
    AddFixtureWater(ZNVector4(0.16f, 0.50f, 0.80f, 0.55f));
    MergeFixedMeshes(true);
    ShowHouse(house);
    ShowPart(std::size(kParts) - 1, false);   // furniture stands in front of the pipes
    LoadWorldFile();
    if (simulation)
        simulation->Play();   // nothing happens until something is clicked
}

void HouseScene::AddRules(ZNSim::Simulation& sim)
{
    sim.AddRule(std::make_unique<ZNSim::PlumbingRule>());
    sim.AddRule(std::make_unique<ZNSim::CircuitRule>());
    sim.AddRule(std::make_unique<ZNSim::HeatRule>());
    FindFixtures(sim.GetWorld());
    FindFamilies(sim.GetWorld());
}

void HouseScene::FindFamilies(const ZNSim::World& world)
{
    using Type = ZNSim::CircuitPart::Type;
    const std::vector<ZNSim::CircuitPart>& parts = world.GetCircuit();
    const auto familyOf = FamiliesOf(world);
    std::unordered_map<std::string, int> loads;
    for (size_t i = 0; i < parts.size(); ++i)
        if (parts[i].type == Type::Load)
            loads[parts[i].name] = static_cast<int>(i);

    std::map<std::string, Family> found;
    for (size_t n = 0; n < parts.size(); ++n)
    {
        const ZNSim::CircuitPart& part = parts[n];
        const int i = static_cast<int>(n);
        const auto name = familyOf.find(part.name);
        if (name == familyOf.end())
            continue;
        Family& own = found[name->second];
        own.name = name->second;
        if (part.type == Type::Source)
            own.sources.push_back(i);
        else if (part.type == Type::Load && part.name.starts_with("outlet_"))
            own.plugged.push_back(i);
        else if (part.type == Type::Switch && loads.count(part.control))
            own.switches.push_back({ i, loads[part.control] });
        else if (part.type == Type::Breaker)
        {
            own.breakers.push_back(i);
            if (part.name.starts_with("breaker_"))
                own.ordinary.push_back(i);
        }
    }
    families.clear();
    for (auto& [name, family] : found)
        families.push_back(std::move(family));
}

void HouseScene::Update(float deltaTime)
{
    if (wantsDaylight)
    {
        ApplyDaylight();
        ApplySkybox();
    }
    wantsDaylight = false;
    WorldScene::Update(deltaTime);
}

// By day it shows where everything is, by night which lamps are on.
void HouseScene::ApplyDaylight()
{
    ZNDirectionalLight* light = GetDirectionalLight();
    light->SetIntensity(night ? 0.12f : 2.2f);
    light->SetColor(night ? ZNVector3(0.55f, 0.70f, 1.0f) : ZNVector3(1.0f, 0.97f, 0.92f));
    light->SetAmbientIntensity(night ? 0.12f : 1.0f);
    SetSeeThroughLight(night ? 0.15f : 1.0f);
    if (night)
        SetSkyboxTexture(GetResourcePath() / L"Textures" / L"night_free_Bg.jpg", 2048);   // sizes that other scenes use, to share them
    else
        SetSkyboxTexture(GetResourcePath() / L"Textures" / L"studio_grey.jpg");
}

// By family, and from the top down.
void HouseScene::FindFixtures(const ZNSim::World& world)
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
            if ((part.type != Type::Pipe && part.type != Type::Heater) || part.drain)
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
    boilers.clear();
    automatic.clear();
    for (size_t i = 0; i < parts.size(); ++i)
        if (parts[i].type == Type::Heater)
        {
            boilers[mainOf[parts[i].from]] = static_cast<int>(i);
            for (const std::string& name : parts[i].runs)
                automatic[name] = name == parts[i].name ? parts[i].control : name + "_breaker_off";
        }
    fixtures.clear();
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
}

// The thing closest to the line, and of those behind each other the nearest. Walls are no obstacle unless they are solid; then only what is near counts.
bool HouseScene::OnClickRay(const ZNSim::World& world, const ZNVector3& eye, const ZNVector3& way)
{
    const float reach = house == Showing::Solid ? 4.0f : 100.0f;
    std::function<void()> act;   // what a click on the best one so far does
    float best = 0.0f;
    const auto offer = [&](const ZNVector3& place, float wide, std::function<void()> does) {
        const ZNVector3 to = place - eye;
        const float along = to.x * way.x + to.y * way.y + to.z * way.z;
        const float beside = (to - way * along).Length();
        const float score = along + 10.0f * beside;
        if (along > 0.0f && along < reach && beside < wide + 0.01f * along && (!act || score < best))
        {
            act = std::move(does);
            best = score;
        }
    };
    const auto toggle = [this, &world](const std::string& control) { return [this, &world, control] { SetControl(control, !world.IsControlOn(control)); }; };

    const std::vector<ZNSim::PipePart>& pipes = world.GetPlumbing();
    for (const Fixture& fixture : fixtures)
    {
        if (fixture.cistern >= 0)
            offer(fixture.position, 0.12f, [this, control = pipes[fixture.cistern].control] { SetControl(control, true); });
        else if (fixture.cold >= 0 && fixture.hot >= 0)
            offer(fixture.position, 0.12f, [this, &world, cold = pipes[fixture.cold].control, hot = pipes[fixture.hot].control] {
                const bool coldOn = world.IsControlOn(cold), hotOn = world.IsControlOn(hot);
                SetControl(cold, !hotOn);
                SetControl(hot, coldOn);
            });
        if (fixture.basin < 0)
            continue;
        const ZNSim::PipePart& basin = pipes[fixture.basin];
        const ZNVector3 middle = basin.position + ZNVector3(0.0f, 0.5f * basin.rings.back().height, 0.0f);
        const float wide = 0.8f * basin.rings.back().RadiusAt(0.0f);
        if (fixture.cistern >= 0)
            offer(middle, wide, [this, control = pipes[fixture.cistern].control] { SetControl(control, true); });
        else
            offer(middle, wide, toggle(basin.control));
    }

    // Everything on a switch: its control has the name of what it switches.
    std::unordered_set<std::string> switches, controls;
    for (const ZNSim::CircuitPart& part : world.GetCircuit())
        if (part.type == ZNSim::CircuitPart::Type::Switch)
        {
            switches.insert(part.name);
            controls.insert(part.control);
        }
    for (const ZNSim::Object& object : world.GetObjects())
    {
        if (object.look == "panel")
            offer(MiddleOf(object), 0.3f, [this, &world, family = object.name.substr(object.name.rfind('_') + 1)] { ClickPanel(world, family); });
        else if (automatic.count(object.name))
            offer(MiddleOf(object), 0.35f, toggle(automatic[object.name]));
        else if (controls.count(object.name))
            offer(MiddleOf(object), object.look == "outlet" ? 0.07f : object.look == "lamp" ? 0.22f : 0.35f, toggle(object.name));
        else if (switches.count(object.name))
            for (const ZNSim::CircuitPart& part : world.GetCircuit())
                if (part.name == object.name)
                    offer(MiddleOf(object), 0.07f, toggle(part.control));
    }
    if (act)
        act();
    return act != nullptr;
}

// Puts back what let go. When nothing did, the main breaker goes off.
void HouseScene::ClickPanel(const ZNSim::World& world, const std::string& family)
{
    const std::string main = "main_breaker_" + family + "_off";
    bool any = false;
    for (const Family& own : families)
        if (own.name == family)
            for (const int i : own.breakers)
                if (const std::string control = world.GetCircuit()[i].control; world.IsControlOn(control))
                {
                    SetControl(control, false);
                    any = true;
                }
    if (!any)
        SetControl(main, true);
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
    else if (event.state == KEY_STATE::DOWN && event.type == KEY_TYPE::KEY_L)
    {
        night = !night;
        wantsDaylight = true;
    }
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
    for (const Fixture& fixture : fixtures)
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
            if (const auto found = boilers.find(family); found != boilers.end())
            {
                ZNSim::PipePart& boiler = parts[found->second];
                const ZNSim::PipeFlow& flow = flows[found->second];
                const auto slider = [&](const char* label, ZNSim::PipePart& part, int index, float ZNSim::PipePart::* value, float low, float high, float unit, const char* format) {
                    float now = part.*value / unit;
                    if (!ImGui::SliderFloat(label, &now, low, high, format, ImGuiSliderFlags_AlwaysClamp))
                        return;
                    part.*value = now * unit;
                    sim.GetInitial().plumbing[index] = part;
                    changed = true;
                };
                slider("Street", main, family, &ZNSim::PipePart::degrees, 2.0f, 30.0f, 1.0f, "%.0f C");
                bool on = !world.IsControlOn(boiler.control);
                if (ImGui::Checkbox(boiler.name.c_str(), &on))
                    SetControl(boiler.control, !on);
                ImGui::SameLine();
                RenderDegrees(flow.degrees);
                ImGui::SameLine();
                ImGui::Text("%.1f kW   %.2f kWh so far", flow.watts / 1000.0f, flow.joules / 3.6e6);
                slider("Hot water", boiler, found->second, &ZNSim::PipePart::degrees, 30.0f, 70.0f, 1.0f, "%.0f C");
                slider("Boiler", boiler, found->second, &ZNSim::PipePart::watts, 5.0f, 60.0f, 1000.0f, "%.0f kW");
            }
            unfolded = ImGui::TreeNode("Taps");
            if (unfolded)
            {
                open = ImGui::BeginTable("taps", 8, ImGuiTableFlags_SizingFixedFit);
                for (const char* title : { "", "Cold", "Hot", "Drain", "cm", "C", "l/s", "bar" })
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
        float liters = 0.0f, bar = 0.0f, warmth = 0.0f;
        for (const int part : { fixture.cold, fixture.hot, fixture.cistern })
            if (part >= 0)
            {
                liters += flows[part].liters;
                warmth += flows[part].liters * flows[part].degrees;
                bar = flows[part].bar;
            }
        ImGui::TableNextColumn();
        if (fixture.basin >= 0 && flows[fixture.basin].held > 0.05f)
            RenderDegrees(flows[fixture.basin].degrees);
        else if (liters > 0.0f)
            RenderDegrees(warmth / liters);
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

// What every family uses, its breakers, and everything that can be switched on.
bool HouseScene::RenderPower(ZNSim::Simulation& sim)
{
    using Type = ZNSim::CircuitPart::Type;
    ZNSim::World& world = sim.GetWorld();
    std::vector<ZNSim::CircuitPart>& parts = world.GetCircuit();
    const std::vector<ZNSim::CircuitFlow>& flows = world.GetFlows();
    bool changed = false;
    // One slider for the same value of several parts.
    const auto slider = [&](const char* label, float ZNSim::CircuitPart::* value, float low, float high, const char* format, const std::vector<int>& own) {
        if (own.empty())
            return;
        float now = parts[own.front()].*value;
        if (!ImGui::SliderFloat(label, &now, low, high, format, ImGuiSliderFlags_AlwaysClamp))
            return;
        for (const int i : own)
        {
            parts[i].*value = now;
            sim.GetInitial().circuit[i] = parts[i];
        }
        changed = true;
    };

    for (const Family& family : families)
    {
        float watts = 0.0f;
        for (const int i : family.sources)
            watts += std::fabs(parts[i].volts * flows[i].amps);
        ImGui::PushID(family.name.c_str());
        ImGui::Text("power_%s   %.0f W", family.name.c_str(), watts);
        slider("Volts", &ZNSim::CircuitPart::volts, 60.0f, 150.0f, "%.0f V", family.sources);
        slider("In outlets", &ZNSim::CircuitPart::watts, 50.0f, 3000.0f, "%.0f W each", family.plugged);
        slider("Breakers", &ZNSim::CircuitPart::amps, 10.0f, 60.0f, "%.0f A", family.ordinary);
        bool trips = !family.breakers.empty() && parts[family.breakers.front()].trips;
        if (ImGui::Checkbox("Breakers let go", &trips))
        {
            for (const int i : family.breakers)
            {
                parts[i].trips = trips;
                sim.GetInitial().circuit[i] = parts[i];
            }
            changed = true;
        }
        if (ImGui::TreeNode("Breakers##list"))
        {
            if (ImGui::BeginTable("breakers", 5, ImGuiTableFlags_SizingFixedFit))
            {
                std::set<std::string> seen;
                for (const int i : family.breakers)
                {
                    const ZNSim::CircuitPart& part = parts[i];
                    const bool second = !seen.insert(part.control).second;   // of a pair, for 240 V: they go together
                    if (second && !part.name.starts_with("main_"))
                        continue;
                    ImGui::PushID(part.name.c_str());
                    ImGui::TableNextColumn();
                    bool on = !world.IsControlOn(part.control);
                    if (ImGui::Checkbox("##on", &on))
                        SetControl(part.control, !on);
                    ImGui::TableNextColumn();
                    ImGui::AlignTextToFramePadding();
                    ImGui::TextUnformatted(part.name.c_str());
                    ImGui::TableNextColumn();
                    RenderWireColor(std::fabs(flows[i].amps) / part.amps);
                    ImGui::TableNextColumn();
                    ImGui::Text("%.1f A of %.0f", std::fabs(flows[i].amps), part.amps);
                    ImGui::TableNextColumn();
                    ImGui::Text("heat %.0f %%", 100.0f * flows[i].heat);
                    ImGui::PopID();
                }
                ImGui::EndTable();
            }
            ImGui::TreePop();
        }
        if (ImGui::TreeNode("Devices"))
        {
            if (ImGui::BeginTable("devices", 3, ImGuiTableFlags_SizingFixedFit))
            {
                for (const auto& [i, load] : family.switches)
                {
                    ImGui::PushID(i);
                    ImGui::TableNextColumn();
                    bool on = world.IsControlOn(parts[i].control);
                    ImGui::BeginDisabled(automatic.count(parts[i].control) != 0);   // the boiler does that by itself
                    if (ImGui::Checkbox("##on", &on))
                        SetControl(parts[i].control, on);
                    ImGui::EndDisabled();
                    ImGui::TableNextColumn();
                    ImGui::AlignTextToFramePadding();
                    ImGui::TextUnformatted(parts[i].control.c_str());
                    ImGui::TableNextColumn();
                    ImGui::Text("%.0f V   %.0f W", std::fabs(flows[load].volts), std::fabs(flows[load].volts * flows[load].amps));
                    ImGui::PopID();
                }
                ImGui::EndTable();
            }
            ImGui::TreePop();
        }
        ImGui::PopID();
    }

    if (ImGui::Button("All lights on"))
        for (const ZNSim::Object& object : world.GetObjects())
            if (object.look == "lamp")
                SetControl(object.name, true);
    ImGui::SameLine();
    if (ImGui::Button("Everything off"))
        for (const ZNSim::CircuitPart& part : parts)
            if (part.type == Type::Switch)
                SetControl(part.control, false);
    ImGui::SameLine();
    bool dark = night;
    if (ImGui::Checkbox("Night (L)", &dark))
    {
        night = dark;
        wantsDaylight = true;
    }
    return changed;
}

bool HouseScene::RenderPanelControls(ZNSim::Simulation& sim)
{
    bool changed = false;
    if (ImGui::CollapsingHeader("Water", ImGuiTreeNodeFlags_DefaultOpen))
    {
        ImGui::TextUnformatted("Click a tap, a basin (plug), a toilet or a boiler:");
        changed |= RenderWater(sim);
    }
    if (ImGui::CollapsingHeader("Electricity", ImGuiTreeNodeFlags_DefaultOpen))
    {
        ImGui::TextUnformatted("Click a lamp, switch, outlet or breaker panel:");
        changed |= RenderPower(sim);
    }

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
