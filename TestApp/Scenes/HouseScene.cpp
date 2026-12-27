#include "HouseScene.h"
#include "TestApp/UI/UILayout.h"
#include "ZNFramework/Simulation/Rules/CircuitRule.h"
#include "ZNFramework/Simulation/Rules/HeatRule.h"
#include "ZNFramework/Simulation/Rules/PhysicsRule.h"
#include "ZNFramework/Simulation/Rules/PlumbingRule.h"
#include "ZNFramework/Simulation/Rules/ReturnFallenRule.h"
#include "ZNFramework/Simulation/Rules/WalkRule.h"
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

    std::unordered_map<std::string, std::string> RoomsOf(const ZNSim::World& world)
    {
        std::unordered_map<std::string, std::string> rooms;
        for (const ZNSim::Object& object : world.GetObjects())
            if (!object.room.empty())
                rooms[object.name] = object.room;
        return rooms;
    }

    // "Outlet 1", "Outlet 2"... in every room. No number where there is only one. `nameOf` gives the name in the file.
    template <typename T, typename NameOf> void NumberByRoom(std::vector<T*> things, NameOf nameOf)
    {
        std::map<std::pair<std::string, std::string>, int> count, given;
        for (T* thing : things)
            ++count[{ thing->room, UILayout::Readable(nameOf(*thing), false) }];
        for (T* thing : things)
        {
            thing->title = UILayout::Readable(nameOf(*thing), false);
            const std::pair key(thing->room, thing->title);
            if (count[key] > 1)
                thing->title += " " + std::to_string(++given[key]);
        }
    }

    // The name of a room above what is in it, across a row of a table.
    void RoomHeading(const std::string& room, std::string& before, int column = 0)
    {
        if (room == before)
            return;
        before = room;
        ImGui::TableNextRow();
        ImGui::TableSetColumnIndex(column);
        ImGui::TextDisabled("%s", room.c_str());
        ImGui::TableNextRow();
    }

    // A table with a label and one column per family. Rows are filled by Row().
    bool BeginFamilies(size_t count)
    {
        if (!ImGui::BeginTable("families", 1 + static_cast<int>(count)))
            return false;
        ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthFixed, 104.0f);
        for (size_t i = 0; i < count; ++i)
            ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableNextColumn();
        for (size_t i = 0; i < count; ++i)
        {
            ImGui::TableNextColumn();
            ImGui::Text("Home %d", static_cast<int>(i) + 1);
        }
        return true;
    }
    void Row(const char* label, size_t count, const std::function<void(size_t)>& cell)
    {
        ImGui::PushID(label);
        ImGui::TableNextColumn();
        ImGui::AlignTextToFramePadding();
        ImGui::TextDisabled("%s", label);
        for (size_t i = 0; i < count; ++i)
        {
            ImGui::PushID(static_cast<int>(i));
            ImGui::TableNextColumn();
            ImGui::AlignTextToFramePadding();
            ImGui::SetNextItemWidth(-1.0f);
            cell(i);
            ImGui::PopID();
        }
        ImGui::PopID();
    }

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

    AddLook("brick",    ZNVector4(0.55f, 0.30f, 0.22f, 1.0f), 0.90f, 0.0f, SurfacePattern::Bricks);
    AddLook("wall",     ZNVector4(0.78f, 0.75f, 0.69f, 1.0f), 0.90f, 0.0f, SurfacePattern::Plaster);
    AddLook("floor",    ZNVector4(0.45f, 0.32f, 0.21f, 1.0f), 0.65f, 0.0f, SurfacePattern::Planks);
    AddLook("ceiling",  ZNVector4(0.80f, 0.79f, 0.76f, 1.0f), 0.95f, 0.0f, SurfacePattern::Plaster);
    AddLook("roof",     ZNVector4(0.22f, 0.22f, 0.24f, 1.0f), 0.90f, 0.0f, SurfacePattern::Shingles);
    AddLook("concrete", ZNVector4(0.45f, 0.45f, 0.44f, 1.0f), 0.90f, 0.0f, SurfacePattern::Concrete);
    AddLook("beam",     ZNVector4(0.35f, 0.37f, 0.40f, 1.0f), 0.45f, 1.0f, SurfacePattern::Brushed);
    AddLook("stairs",   ZNVector4(0.55f, 0.38f, 0.23f, 1.0f), 0.60f, 0.0f, SurfacePattern::Wood);
    AddLook("door",     ZNVector4(0.40f, 0.24f, 0.13f, 1.0f), 0.55f, 0.0f, SurfacePattern::Wood);
    AddLook("window",   ZNVector4(0.62f, 0.48f, 0.32f, 1.0f), 0.55f, 0.0f, SurfacePattern::Wood);
    AddVolumeLook("glass", ZNVector4(0.45f, 0.68f, 0.78f, 0.16f));

    for (const Part& part : kParts)
        for (const char* look : part.looks)
            if (part.color.w > 0.0f)
                AddLook(look, part.color, 0.40f);
    AddLook("ceramic",   ZNVector4(0.88f, 0.88f, 0.86f, 1.0f), 0.20f);
    AddVolumeLook("shower",  ZNVector4(0.80f, 0.86f, 0.90f, 0.12f));   // else nobody sees the water in it
    AddLook("chrome",    ZNVector4(0.75f, 0.76f, 0.78f, 1.0f), 0.18f, 1.0f);
    AddLook("steel",     ZNVector4(0.62f, 0.63f, 0.65f, 1.0f), 0.30f, 1.0f, SurfacePattern::Brushed);
    AddLook("panel",     ZNVector4(0.85f, 0.38f, 0.03f, 1.0f), 0.45f);
    AddLook("device",    ZNVector4(0.70f, 0.69f, 0.66f, 1.0f), 0.50f);
    AddLook("cabinet",   ZNVector4(0.62f, 0.47f, 0.32f, 1.0f), 0.60f, 0.0f, SurfacePattern::Wood);
    AddLook("counter",   ZNVector4(0.30f, 0.29f, 0.28f, 1.0f), 0.35f, 0.0f, SurfacePattern::Concrete);
    AddLook("cloth",     ZNVector4(0.28f, 0.36f, 0.48f, 1.0f), 0.95f, 0.0f, SurfacePattern::Fabric);
    AddLook("table",     ZNVector4(0.34f, 0.22f, 0.13f, 1.0f), 0.50f, 0.0f, SurfacePattern::Wood);

    AddWireLook("cable", ZNVector4(0.16f, 0.16f, 0.18f, 1.0f), false);
    AddLampLook("lamp",      ZNVector4(0.86f, 0.84f, 0.78f, 1.0f), ZNVector3(3.0f, 2.2f, 1.2f), 6.0f, 9.0f, true);
    SetLamps(16);   // there are 14
    AddLampLook("outlet",    kParts[6].color, ZNVector3(3.0f, 0.9f, 0.15f), 0.0f, 1.0f);
    AddLampLook("appliance", ZNVector4(0.80f, 0.80f, 0.82f, 1.0f), ZNVector3(0.9f, 0.55f, 0.15f), 0.0f, 1.0f);
    AddLampLook("machine",   ZNVector4(0.35f, 0.42f, 0.50f, 1.0f), ZNVector3(0.40f, 0.20f, 0.04f), 0.0f, 1.0f);

    HideBackFaces(true);   // walls, floors and roof touch each other; seen when the camera is inside a wall
    AddWarmthBeads({ "pipe_cold", "pipe_hot" });
    AddWaterBeads("pipe_drain", ZNVector4(0.50f, 0.50f, 0.54f, 1.0f), ZNVector3(0.32f, 0.32f, 0.38f));
    AddFixtureWater(ZNVector4(0.16f, 0.50f, 0.80f, 0.9995f));   // else a few centimetres would show no color
    MergeFixedMeshes(true);
    ShowHouse(house);
    ShowPart(std::size(kParts) - 1, false);   // furniture stands in front of the pipes
    SetViews({ View::Free, View::Walk });
    SetWalkingYaw(180.0f);   // from the window into the room
    LoadWorldFile();
    if (simulation)
        simulation->Play();   // nothing happens until something is clicked
}

void HouseScene::AddRules(ZNSim::Simulation& sim)
{
    sim.AddRule(std::make_unique<ZNSim::PlumbingRule>());
    sim.AddRule(std::make_unique<ZNSim::CircuitRule>());
    sim.AddRule(std::make_unique<ZNSim::HeatRule>());
    sim.AddRule(std::make_unique<ZNSim::WalkRule>());
    sim.AddRule(std::make_unique<ZNSim::PhysicsRule>());
    sim.AddRule(std::make_unique<ZNSim::ReturnFallenRule>(-3.0f));   // there is no ground around the house
    FindFixtures(sim.GetWorld());
    FindFamilies(sim.GetWorld());
}

void HouseScene::FindFamilies(const ZNSim::World& world)
{
    using Type = ZNSim::CircuitPart::Type;
    const std::vector<ZNSim::CircuitPart>& parts = world.GetCircuit();
    const auto familyOf = FamiliesOf(world);
    const auto rooms = RoomsOf(world);
    const auto roomOf = [&](const std::string& name) {
        const auto found = rooms.find(name);
        return found == rooms.end() ? std::string("Elsewhere") : found->second;
    };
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
            own.devices.push_back({ i, loads[part.control], roomOf(part.control) });
        else if (part.type == Type::Breaker)
        {
            own.breakers.push_back(i);
            if (part.name.starts_with("breaker_"))
                own.ordinary.push_back(i);
        }
    }
    // What hangs on a breaker: on along the wires and switches until something uses it up.
    std::unordered_map<std::string, std::vector<int>> from;
    for (size_t i = 0; i < parts.size(); ++i)
        from[parts[i].from].push_back(static_cast<int>(i));
    const auto titleOf = [&](const ZNSim::CircuitPart& breaker) {
        if (breaker.name.starts_with("main_breaker_"))
            return std::string(breaker.name.ends_with("_a") ? "Main, line 1" : "Main, line 2");
        std::set<std::string> served, seen;
        std::string machine;
        std::vector<std::string> open = { breaker.to };
        while (!open.empty())
        {
            const std::string point = open.back();
            open.pop_back();
            if (!seen.insert(point).second)
                continue;
            for (const int i : from[point])
                if (parts[i].type == Type::Load)
                {
                    machine = parts[i].name;
                    served.insert(roomOf(machine));
                }
                else
                    open.push_back(parts[i].to);
        }
        if (!breaker.name.starts_with("breaker_"))   // its own
            return UILayout::Readable(machine, false);
        std::string title;
        for (const std::string& room : served)
            title += (title.empty() ? "" : ", ") + room;
        return title;
    };
    families.clear();
    for (auto& [name, family] : found)
    {
        for (const int i : family.breakers)
            family.titles[i] = titleOf(parts[i]);
        std::stable_sort(family.devices.begin(), family.devices.end(), [&](const Family::Device& a, const Family::Device& b) {
            const auto kind = [&](const Family::Device& device) { return UILayout::Readable(parts[device.control].control, false); };
            return std::make_pair(a.room, kind(a)) < std::make_pair(b.room, kind(b));
        });
        std::vector<Family::Device*> devices;
        for (Family::Device& device : family.devices)
            devices.push_back(&device);
        NumberByRoom(devices, [&](const Family::Device& device) { return parts[device.control].control; });
        families.push_back(std::move(family));
    }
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
    light->SetIntensity(night ? 0.12f : 3.6f);
    light->SetColor(night ? ZNVector3(0.55f, 0.70f, 1.0f) : ZNVector3(1.0f, 0.97f, 0.92f));
    light->SetAmbientIntensity(night ? 0.12f : 0.85f);
    SetSeeThroughLight(night ? 0.15f : 1.0f);
    if (night)
        SetSkyboxTexture(GetResourcePath() / L"Textures" / L"night_free_Bg.jpg", 2048);   // sizes that other scenes use, to share them
    else
        SetSkyboxTexture(GetResourcePath() / L"Textures" / L"studio_grey.jpg");
}

// By family and room.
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
            fixtures.push_back({ .name = name, .main = mainOf[part.from] });
            own = fixtures.end() - 1;
            own->basin = basin == basinAt.end() ? -1 : basin->second;
        }
        own->position = part.position;
        (part.type == Type::Cistern ? own->cistern : part.name.ends_with("_hot") ? own->hot : own->cold) = static_cast<int>(i);
    }
    const auto rooms = RoomsOf(world);
    for (Fixture& fixture : fixtures)
        if (const auto room = rooms.find(fixture.name); room != rooms.end())
            fixture.room = room->second;
    std::sort(fixtures.begin(), fixtures.end(), [&](const Fixture& a, const Fixture& b) {
        return std::tie(a.main, a.room, a.name) < std::tie(b.main, b.room, b.name);
    });
    for (size_t begin = 0; begin < fixtures.size();)   // every family for itself
    {
        std::vector<Fixture*> own;
        for (const int main = fixtures[begin].main; begin < fixtures.size() && fixtures[begin].main == main; ++begin)
            own.push_back(&fixtures[begin]);
        NumberByRoom(own, [](const Fixture& f) { return f.name; });
    }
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
    if (!doors)
        SetShowing("door", Showing::Hidden);
}

// Nobody should walk into furniture they cannot see, or wonder which doors are open.
void HouseScene::OnView(View view)
{
    const bool walks = view == View::Walk;
    const size_t furniture = std::size(kParts) - 1;
    doors = !walks;
    if (walks)
    {
        before = { house, partsShown[furniture] };
        tab = 2;   // tells the keys
    }
    ShowHouse(walks ? Showing::Solid : before.house);
    ShowPart(furniture, walks || before.furniture);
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

void HouseScene::RenderBarExtras()
{
    ImGui::SameLine();
    if (UILayout::Toggle("Night", night))
    {
        night = !night;
        wantsDaylight = true;
    }
    ImGui::SetItemTooltip("L");
}

// Whose taps or breakers are listed.
void HouseScene::ChooseFamily(const char* heading)
{
    constexpr float kWidth = 170.0f;
    UILayout::Section(heading);
    ImGui::SameLine(ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x - kWidth);
    UILayout::Choose("family", { "Home 1", "Home 2" }, shownFamily, kWidth);
}

// How much every family gets, and what is open. Taps are the same in both worlds, the pressure is not.
bool HouseScene::RenderWater(ZNSim::Simulation& sim)
{
    ZNSim::World& world = sim.GetWorld();
    std::vector<ZNSim::PipePart>& parts = world.GetPlumbing();
    const std::vector<ZNSim::PipeFlow>& flows = world.GetPipeFlows();
    bool changed = false;
    std::vector<int> mains;   // sorted, as the fixtures are
    for (const Fixture& fixture : fixtures)
        if (mains.empty() || mains.back() != fixture.main)
            mains.push_back(fixture.main);

    const auto slider = [&](int index, float ZNSim::PipePart::* value, float low, float high, float unit, const char* format) {
        float now = parts[index].*value / unit;
        if (!UILayout::Bar("##value", &now, low, high, format, ImGuiSliderFlags_AlwaysClamp))
            return;
        parts[index].*value = now * unit;
        sim.GetInitial().plumbing[index] = parts[index];
        changed = true;
    };
    const auto row = [&](const char* label, const std::function<void(int)>& cell) { Row(label, mains.size(), [&](size_t i) { cell(mains[i]); }); };
    // The same for the boiler that belongs to it.
    const auto boilerRow = [&](const char* label, const std::function<void(int)>& cell) {
        row(label, [&](int main) {
            if (const auto found = boilers.find(main); found != boilers.end())
                cell(found->second);
        });
    };
    if (BeginFamilies(mains.size()))
    {
        row("Now", [&](int i) { ImGui::Text("%.2f l/s", flows[i].liters); });
        row("Used", [&](int i) { ImGui::Text("%.1f l", flows[i].total); });
        row("Pressure", [&](int i) { slider(i, &ZNSim::PipePart::bar, 0.1f, 6.0f, 1.0f, "%.1f bar"); });
        row("Street water", [&](int i) { slider(i, &ZNSim::PipePart::degrees, 2.0f, 30.0f, 1.0f, "%.0f \xC2\xB0""C"); });
        boilerRow("Boiler", [&](int i) {
            bool on = !world.IsControlOn(parts[i].control);
            if (ImGui::Checkbox("##on", &on))
                SetControl(parts[i].control, !on);
            ImGui::SameLine();
            RenderDegrees(flows[i].degrees);
        });
        boilerRow("Heating with", [&](int i) { ImGui::Text("%.1f kW", flows[i].watts / 1000.0f); });
        boilerRow("Heat used", [&](int i) { ImGui::Text("%.2f kWh", flows[i].joules / 3.6e6); });
        boilerRow("Heats to", [&](int i) { slider(i, &ZNSim::PipePart::degrees, 30.0f, 70.0f, 1.0f, "%.0f \xC2\xB0""C"); });
        boilerRow("Max. power", [&](int i) { slider(i, &ZNSim::PipePart::watts, 5.0f, 60.0f, 1000.0f, "%.0f kW"); });
        ImGui::EndTable();
    }

    ChooseFamily("Taps");
    const auto tap = [&](const char* id, int part) {
        ImGui::TableNextColumn();
        if (part < 0)
            return;
        bool on = world.IsControlOn(parts[part].control);
        if (ImGui::Checkbox(id, &on))
            SetControl(parts[part].control, on);
    };
    if (ImGui::BeginTable("taps", 7, ImGuiTableFlags_SizingFixedFit))
    {
        ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthStretch);
        for (const char* title : { "Cold", "Hot", "Drain", "cm", "\xC2\xB0""C", "l/s" })
            ImGui::TableSetupColumn(title, ImGuiTableColumnFlags_WidthFixed, title[0] == 'l' || title[0] == 'c' || title[0] == '\xC2' ? 38.0f : 0.0f);
        ImGui::TableNextRow();
        for (int i = 0; i < 7; ++i)
        {
            ImGui::TableNextColumn();
            ImGui::TextDisabled("%s", ImGui::TableGetColumnName(i));
        }
        std::string room;
        for (const Fixture& fixture : fixtures)
        {
            if (shownFamily >= static_cast<int>(mains.size()) || fixture.main != mains[shownFamily])
                continue;
            RoomHeading(fixture.room, room);
            ImGui::PushID(fixture.name.c_str());
            ImGui::TableNextColumn();
            ImGui::AlignTextToFramePadding();
            ImGui::TextUnformatted(fixture.title.c_str());
            ImGui::SetItemTooltip("%s", fixture.name.c_str());   // as in the list of objects
            if (fixture.cistern >= 0)
            {
                ImGui::TableNextColumn();
                if (ImGui::SmallButton("Flush"))
                    SetControl(parts[fixture.cistern].control, true);
                ImGui::TableNextColumn();
                ImGui::Text("%.0f%%", 100.0f * flows[fixture.cistern].level);
                ImGui::SetItemTooltip("How full its tank is");
                ImGui::TableNextColumn();
            }
            else
            {
                tap("##cold", fixture.cold);
                tap("##hot", fixture.hot);
                tap("##drain", fixture.basin);
            }
            ImGui::TableNextColumn();
            if (fixture.basin >= 0 && flows[fixture.basin].depth > 0.0005f)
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
            if (liters > 0.0f)
                ImGui::Text("%.2f", liters);
            else
                ImGui::TextDisabled("-");
            ImGui::SetItemTooltip("%.2f bar", bar);
            ImGui::PopID();
        }
        ImGui::EndTable();
    }
    if (ImGui::Button("Close all taps"))
        for (const ZNSim::PipePart& part : parts)
            if (part.type == ZNSim::PipePart::Type::Tap)
                SetControl(part.control, false);
    UILayout::Hint("In the house: click a tap, a basin (its plug), a toilet or a boiler.");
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
    const auto slider = [&](float ZNSim::CircuitPart::* value, float low, float high, const char* format, const std::vector<int>& own) {
        if (own.empty())
            return;
        float now = parts[own.front()].*value;
        if (!UILayout::Bar("##value", &now, low, high, format, ImGuiSliderFlags_AlwaysClamp))
            return;
        for (const int i : own)
        {
            parts[i].*value = now;
            sim.GetInitial().circuit[i] = parts[i];
        }
        changed = true;
    };
    const auto row = [&](const char* label, const std::function<void(const Family&)>& cell) { Row(label, families.size(), [&](size_t i) { cell(families[i]); }); };
    if (BeginFamilies(families.size()))
    {
        row("Now", [&](const Family& family) {
            float watts = 0.0f;
            for (const int i : family.sources)
                watts += std::fabs(parts[i].volts * flows[i].amps);
            ImGui::Text("%.0f W", watts);
        });
        row("Voltage", [&](const Family& family) { slider(&ZNSim::CircuitPart::volts, 60.0f, 150.0f, "%.0f V", family.sources); });
        row("Per outlet", [&](const Family& family) { slider(&ZNSim::CircuitPart::watts, 50.0f, 3000.0f, "%.0f W", family.plugged); });
        row("Breakers", [&](const Family& family) { slider(&ZNSim::CircuitPart::amps, 10.0f, 60.0f, "%.0f A", family.ordinary); });
        row("Can trip", [&](const Family& family) {
            bool trips = !family.breakers.empty() && parts[family.breakers.front()].trips;
            if (!ImGui::Checkbox("##trips", &trips))
                return;
            for (const int i : family.breakers)
            {
                parts[i].trips = trips;
                sim.GetInitial().circuit[i] = parts[i];
            }
            changed = true;
        });
        ImGui::EndTable();
    }

    ChooseFamily("Breakers");
    if (shownFamily < static_cast<int>(families.size()))
    {
        const Family& family = families[shownFamily];
        ImGui::PushID(shownFamily);
        if (ImGui::BeginTable("breakers", 4, ImGuiTableFlags_SizingFixedFit))
        {
            ImGui::TableSetupColumn("on");
            ImGui::TableSetupColumn("name", ImGuiTableColumnFlags_WidthStretch);
            ImGui::TableSetupColumn("load", ImGuiTableColumnFlags_WidthFixed, 70.0f);
            ImGui::TableSetupColumn("amps", ImGuiTableColumnFlags_WidthFixed, 88.0f);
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
                ImGui::TextUnformatted(family.titles.at(i).c_str());
                ImGui::SetItemTooltip("%s", part.name.c_str());
                ImGui::TableNextColumn();
                RenderLoad(std::fabs(flows[i].amps) / part.amps);
                ImGui::TableNextColumn();
                // Too much: how close it is to letting go.
                if (flows[i].heat > 0.005f)
                    ImGui::TextColored(ImVec4(1.0f, 0.45f, 0.35f, 1.0f), "heat %.0f %%", 100.0f * flows[i].heat);
                else
                    ImGui::Text("%.1f / %.0f A", std::fabs(flows[i].amps), part.amps);
                ImGui::SetItemTooltip("%.1f A of %.0f, heat %.0f %%", std::fabs(flows[i].amps), part.amps, 100.0f * flows[i].heat);
                ImGui::PopID();
            }
            ImGui::EndTable();
        }
        if (ImGui::TreeNode("Devices"))
        {
            if (ImGui::BeginTable("devices", 3, ImGuiTableFlags_SizingFixedFit))
            {
                ImGui::TableSetupColumn("on");
                ImGui::TableSetupColumn("name", ImGuiTableColumnFlags_WidthStretch);
                ImGui::TableSetupColumn("use");
                std::string room;
                for (const Family::Device& device : family.devices)
                {
                    const int i = device.control, load = device.load;
                    RoomHeading(device.room, room, 1);
                    ImGui::PushID(i);
                    ImGui::TableNextColumn();
                    bool on = world.IsControlOn(parts[i].control);
                    ImGui::BeginDisabled(automatic.count(parts[i].control) != 0);   // the boiler does that by itself
                    if (ImGui::Checkbox("##on", &on))
                        SetControl(parts[i].control, on);
                    ImGui::EndDisabled();
                    ImGui::TableNextColumn();
                    ImGui::AlignTextToFramePadding();
                    ImGui::TextUnformatted(device.title.c_str());
                    ImGui::SetItemTooltip("%s", parts[i].control.c_str());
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
    UILayout::Hint("In the house: click a lamp, a switch, an outlet, a machine or a breaker panel.");
    return changed;
}

// What is shown, not a condition: the same for both worlds.
void HouseScene::RenderView()
{
    ImGui::TextDisabled("Walls and floors");
    int showing = static_cast<int>(house);
    if (UILayout::Choose("walls", { "Solid", "See-through", "Hidden" }, showing))
        ShowHouse(static_cast<Showing>(showing));
    ImGui::BeginDisabled(house != Showing::SeeThrough);
    float percent = GetSeeThroughOpacity() * 100.0f;
    if (UILayout::Slider("Opacity", &percent, 0.5f, 60.0f, "%.1f %%", ImGuiSliderFlags_Logarithmic | ImGuiSliderFlags_AlwaysClamp))
        SetSeeThroughOpacity(percent / 100.0f);
    ImGui::EndDisabled();

    UILayout::Section("Storeys");
    if (ImGui::BeginTable("storeys", 2, ImGuiTableFlags_SizingStretchSame))
    {
        for (size_t i = 0; i < std::size(kStoreys); ++i)
        {
            ImGui::TableNextColumn();
            bool shown = storeysShown[i];
            if (ImGui::Checkbox(kStoreys[i].name, &shown))
            {
                storeysShown[i] = shown;
                SetGroupShown(kStoreys[i].group, shown);
            }
        }
        ImGui::EndTable();
    }

    UILayout::Section("Parts");
    const float size = ImGui::GetFrameHeight();
    for (size_t i = 0; i < std::size(kParts); ++i)
    {
        const Part& part = kParts[i];
        ImGui::PushID(part.name);
        bool shown = partsShown[i];
        if (ImGui::Checkbox(part.name, &shown))
            ShowPart(i, shown);
        if (part.color.w > 0.0f)
        {
            ImGui::SameLine(ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x - size);
            ImGui::ColorButton("##color", ImVec4(part.color.x, part.color.y, part.color.z, 1.0f), ImGuiColorEditFlags_NoTooltip | ImGuiColorEditFlags_NoDragDrop, ImVec2(size, size));
        }
        ImGui::PopID();
    }
    UILayout::Hint("X: walls solid or see-through.");
}

bool HouseScene::RenderPanelControls(ZNSim::Simulation& sim)
{
    UILayout::Choose("tab", { "Water", "Electricity", "View" }, tab);
    bool changed = false;
    if (tab == 0)
        changed = RenderWater(sim);
    else if (tab == 1)
        changed = RenderPower(sim);
    else
    {
        RenderView();
        RenderWalkHelp();
    }
    return changed;
}
