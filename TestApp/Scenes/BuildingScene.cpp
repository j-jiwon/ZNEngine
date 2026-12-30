#include "BuildingScene.h"
#include "TestApp/UI/UILayout.h"
#include "ZNFramework/Math/ZNMeshCut.h"
#include "ZNFramework/Simulation/Rules/CircuitRule.h"
#include "ZNFramework/Simulation/Rules/ElevatorRule.h"
#include "ZNFramework/Simulation/Rules/HeatRule.h"
#include "ZNFramework/Simulation/Rules/PhysicsRule.h"
#include "ZNFramework/Simulation/Rules/PlumbingRule.h"
#include "ZNFramework/Simulation/Rules/ReturnFallenRule.h"
#include "ZNFramework/Simulation/Rules/WalkRule.h"
#include <imgui.h>
#include <algorithm>
#include <cctype>
#include <cfloat>
#include <cmath>
#include <cstring>
#include <functional>
#include <map>
#include <set>
#include <unordered_map>
#include <unordered_set>

using namespace ZNFramework;

namespace
{
    // The building itself: in the way when the pipes are what matters.
    constexpr const char* kWallLooks[] = { "brick", "wall", "floor", "ceiling", "roof", "concrete", "beam", "stairs", "door", "window" };

    // A floor plan is cut through these. Pipes, wires and lamps stay whole.
    constexpr const char* kCutLooks[] = { "brick", "wall", "floor", "ceiling", "roof", "concrete", "beam", "stairs", "door", "window", "glass",
                                          "shower", "steel", "device", "cabinet", "counter", "cloth", "table", "appliance", "machine", "panel" };
    constexpr float kCutHeight = 1.2f;   // m above the floor
    constexpr float kPlanPitch = 66.0f;  // degrees down

    // Of the parts of a building. More of them start again with the first.
    const ZNVector3 kZoneColors[] = {
        { 0.36f, 0.58f, 0.80f }, { 0.86f, 0.58f, 0.30f }, { 0.45f, 0.70f, 0.42f }, { 0.80f, 0.45f, 0.50f }, { 0.62f, 0.50f, 0.78f },
        { 0.84f, 0.74f, 0.34f }, { 0.36f, 0.68f, 0.66f }, { 0.64f, 0.56f, 0.46f },
    };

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
        { "Rain",        ZNVector4(0.10f, 0.52f, 0.50f, 1.0f), { "pipe_rain", "pipe_other" } },
        { "Baths, taps, boilers", ZNVector4(0, 0, 0, 0), { "ceramic", "chrome", "steel", "machine", "shower" } },
        { "Electric",    ZNVector4(0.95f, 0.72f, 0.05f, 1.0f), { "outlet", "switch", "panel", "lamp", "device", "appliance", "button" } },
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
        // Over the other columns too, which are empty in this row.
        ImGui::PushClipRect(ImGui::GetWindowDrawList()->GetClipRectMin(), ImVec2(ImGui::GetWindowPos().x + ImGui::GetWindowContentRegionMax().x, ImGui::GetWindowDrawList()->GetClipRectMax().y), false);
        ImGui::TextDisabled("%s", room.c_str());
        ImGui::PopClipRect();
        ImGui::TableNextRow();
    }

    // A table with a label and one column for each of the names. Rows are filled by Row().
    bool BeginColumns(const std::vector<std::string>& names)
    {
        if (!ImGui::BeginTable("columns", 1 + static_cast<int>(names.size())))
            return false;
        ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthFixed, 110.0f);
        for (size_t i = 0; i < names.size(); ++i)
            ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthStretch);
        if (names.size() < 2)
            return true;
        ImGui::TableNextColumn();
        for (const std::string& name : names)
        {
            ImGui::TableNextColumn();
            ImGui::TextUnformatted(name.c_str());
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

    constexpr size_t kMostColumns = 3;   // of a table in the panel

    // In rooms like "Consult. 2C03" the last word is a number: storey, part of the building, room.
    bool IsRoomNumber(const std::string& word)
    {
        return word.size() > 2 && std::isdigit(static_cast<unsigned char>(word[0])) && std::isupper(static_cast<unsigned char>(word[1]));
    }

    bool IsInside(const std::vector<ZNVector3>& outline, float x, float z)
    {
        bool inside = false;
        for (size_t i = 0, k = outline.size() - 1; i < outline.size(); k = i++)
        {
            const ZNVector3 a = outline[i], b = outline[k];
            if ((a.z > z) != (b.z > z) && x < a.x + (z - a.z) / (b.z - a.z) * (b.x - a.x))
                inside = !inside;
        }
        return inside;
    }

    // Of the names of its parts: "main_breaker_ms2_a" is of the panel "ms2".
    std::string PanelIn(const std::string& name, const char* before)
    {
        const std::string rest = name.substr(std::strlen(before));
        return rest.substr(0, rest.rfind('_'));
    }
}

BuildingScene::BuildingScene(std::string worldFile)
    : WorldScene(std::move(worldFile)), partsShown(std::size(kParts), true)
{
}

void BuildingScene::Initialize()
{
    ZNCamera* cam = new ZNCamera();
    cam->SetRange(0.1f, 400.0f);
    SetCamera(cam);

    ZNDirectionalLight* light = Platform::CreateDirectionalLight();
    light->SetDirection(ZNVector3(0.55f, -0.8f, 0.35f));
    SetDirectionalLight(light);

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

    AddLook("cut",       ZNVector4(0.07f, 0.07f, 0.08f, 1.0f), 0.95f);
    for (size_t i = 0; i < std::size(kZoneColors); ++i)
        AddLook(("zone_" + std::to_string(i)).c_str(), ZNVector4(kZoneColors[i].x, kZoneColors[i].y, kZoneColors[i].z, 1.0f), 0.90f);

    AddWireLook("cable", ZNVector4(0.16f, 0.16f, 0.18f, 1.0f), false);
    AddLampLook("lamp",      ZNVector4(0.86f, 0.84f, 0.78f, 1.0f), ZNVector3(3.0f, 2.2f, 1.2f), 6.0f, 9.0f, true);
    SetLamps(16);
    AddLampLook("outlet",    kParts[6].color, ZNVector3(3.0f, 0.9f, 0.15f), 0.0f, 1.0f);
    AddLampLook("appliance", ZNVector4(0.80f, 0.80f, 0.82f, 1.0f), ZNVector3(0.9f, 0.55f, 0.15f), 0.0f, 1.0f);
    AddLampLook("button",    ZNVector4(0.72f, 0.72f, 0.70f, 1.0f), ZNVector3(3.0f, 1.3f, 0.2f), 0.0f, 1.0f);
    AddLampLook("machine",   ZNVector4(0.35f, 0.42f, 0.50f, 1.0f), ZNVector3(0.40f, 0.20f, 0.04f), 0.0f, 1.0f);

    HideBackFaces(true);   // walls, floors and roof touch each other; seen when the camera is inside a wall
    AddWarmthBeads({ "pipe_cold", "pipe_hot" });
    AddWaterBeads("pipe_drain", ZNVector4(0.50f, 0.50f, 0.54f, 1.0f), ZNVector3(0.32f, 0.32f, 0.38f));
    AddFixtureWater(ZNVector4(0.16f, 0.50f, 0.80f, 0.9995f));   // else a few centimetres would show no color
    MergeFixedMeshes(true);
    ShowWalls(walls);
    ShowPart(std::size(kParts) - 1, false);   // furniture stands in front of the pipes
    whole = plan = { walls, partsShown };
    plan.walls = Showing::Solid;
    plan.parts[std::size(kParts) - 1] = true;
    for (size_t i = 0; i < std::size(kParts); ++i)   // pipes and wires would cover the rooms
        if (kParts[i].color.w > 0.0f)
            plan.parts[i] = false;
    SetViews({ View::Free, View::Walk });
    SetWalkingYaw(180.0f);   // from the window into the room
}

// Reads the building, and looks at all of it.
void BuildingScene::Open()
{
    opened = true;
    ShowObjectsLater();   // everything below still decides which
    LoadWorldFile();
    if (!simulation)
        return;
    simulation->Play();   // nothing happens until something is clicked

    ZNVector3 low(FLT_MAX, FLT_MAX, FLT_MAX), high = low * -1.0f;
    std::set<std::string> groups;
    for (const ZNSim::Object& object : simulation->GetWorld().GetObjects())
    {
        if (!object.group.empty())
            groups.insert(object.group);
        if (std::find(std::begin(kWallLooks), std::end(kWallLooks), object.look) == std::end(kWallLooks))
            continue;
        const ZNVector3 at = object.pose.position;
        low = ZNVector3((std::min)(low.x, at.x), (std::min)(low.y, at.y), (std::min)(low.z, at.z));
        high = ZNVector3((std::max)(high.x, at.x), (std::max)(high.y, at.y), (std::max)(high.z, at.z));
    }
    // The drawings are moved so that their middle is at 0. All of this fits a house, and grows with the building.
    const float size = (std::max)(1.0f, 0.5f * (high.x - low.x + high.z - low.z) / 18.0f);
    ZNCamera* cam = GetCamera();
    cam->SetPosition((size > 1.5f ? ZNVector3(-14.0f, 15.0f, -15.0f) : ZNVector3(-10.5f, 7.0f, -10.0f)) * size);   // a wide one from higher up
    cam->SetTarget(ZNVector3(0.0f, 2.2f, 0.0f));
    cam->SetMoveSpeed(5.0f * size);
    SetComparison(ZNVector3((std::max)(12.0f, high.x - low.x + 3.0f), 0.0f, 0.0f), ZNVector3(0.5f, 3.5f, -5.5f) * size, "Left", "Right");
    SetShadowArea(ZNVector3(0.0f, 2.0f, 0.0f), 14.0f * size, 60.0f * size);

    storeys.clear();
    std::vector<std::string> levels;
    for (const std::string& group : groups)
        if (group.starts_with("level_"))
            levels.push_back(group);
    std::sort(levels.begin(), levels.end(), [](const std::string& a, const std::string& b) { return std::make_pair(a.size(), a) > std::make_pair(b.size(), b); });
    if (groups.count("roof"))
        storeys.push_back({ "Roof", "roof" });
    for (const std::string& level : levels)
        storeys.push_back({ levels.size() == 2 ? (level == levels[0] ? "Upper floor" : "Lower floor") : "Floor " + level.substr(6), level });
    if (groups.count("ground"))
        storeys.push_back({ "Foundation", "ground" });
    FindRooms();
    if (size > 1.5f)   // too much to see through
    {
        ceilings = false;
        ShowWalls(whole.walls = Showing::Solid);
    }
}

void BuildingScene::FindRooms()
{
    const std::vector<ZNSim::Room>& found = simulation->GetWorld().GetRooms();
    rooms.clear();
    zones.clear();
    std::set<std::string> names;
    const auto zoneOf = [](const RoomShown& room) { return room.number.empty() ? UILayout::Readable(room.name, false) : "Part " + room.number.substr(1, 1); };
    for (const ZNSim::Room& room : found)
    {
        if (room.name.starts_with("Roof"))   // of a lower part
        {
            rooms.push_back({ .name = room.name });
            continue;
        }
        RoomShown shown = { .name = room.name, .group = room.group, .outline = room.outline };
        if (const size_t space = room.name.rfind(' '); space != std::string::npos && IsRoomNumber(room.name.substr(space + 1)))
        {
            shown.name = room.name.substr(0, space);
            shown.number = room.name.substr(space + 1);
        }
        // Its name stands in the largest rectangle that filling it gives: the middle of a corner room is not in it.
        Outline around;
        for (size_t i = 0; i < room.outline.size(); ++i)
            around.push_back({ room.outline[i], room.outline[(i + 1) % room.outline.size()] });
        std::vector<ZNVector3> corners;
        FillOutline(around, room.floor, corners);
        float most = 0.0f;
        for (size_t i = 0; i + 5 < corners.size(); i += 6)
        {
            const float left = (std::max)(corners[i].x, corners[i + 1].x), right = (std::min)(corners[i + 2].x, corners[i + 5].x);
            const float depth = corners[i + 1].z - corners[i].z;
            if ((right - left) * depth <= most)
                continue;
            most = (right - left) * depth;
            shown.middle = ZNVector3(0.5f * (left + right), room.floor, corners[i].z + 0.5f * depth);
            shown.width = right - left;
            shown.depth = depth;
        }
        names.insert(zoneOf(shown));
        rooms.push_back(std::move(shown));
    }
    for (Storey& storey : storeys)
    {
        std::vector<float> floors;   // most are at the same height; a ramp or a gallery is not
        for (const ZNSim::Room& room : found)
            if (room.group == storey.group)
                floors.push_back(room.floor);
        storey.rooms = !floors.empty() && storey.group != "roof";
        std::sort(floors.begin(), floors.end());
        storey.floor = floors.empty() ? 0.0f : floors[floors.size() / 2];
    }
    zones.assign(names.begin(), names.end());
    for (RoomShown& room : rooms)
        if (!room.outline.empty())
            room.zone = static_cast<int>(std::find(zones.begin(), zones.end(), zoneOf(room)) - zones.begin());
}

bool BuildingScene::IsShown(const std::string& group) const
{
    if (shownStorey >= 0)
        return group == storeys[shownStorey].group;
    const auto storey = std::find_if(storeys.begin(), storeys.end(), [&](const Storey& one) { return one.group == group; });
    return storey == storeys.end() || storey->shown;
}

void BuildingScene::ShowStorey(int index)
{
    if (GetView() != View::Free)
        ShowView(View::Free);
    if (index == shownStorey)
        return;
    ZNCamera* cam = GetCamera();
    const int before = shownStorey;
    if (before < 0)
    {
        wholePosition = cam->GetPosition();
        wholePitch = cam->GetPitch();
        wholeYaw = cam->GetYaw();
        wholeSpeed = cam->GetMoveSpeed();
    }
    ApplyStorey(index);
    if (index >= 0)
        LookAtStorey(before);
    else
    {
        cam->SetPosition(wholePosition);
        cam->SetRotation(wholePitch * 57.29578f, wholeYaw * 57.29578f);
        cam->SetMoveSpeed(wholeSpeed);
    }
    cam->SetLevel(index >= 0);
}

// From high above, north up. From one storey to the next it only moves up or down.
void BuildingScene::LookAtStorey(int before)
{
    ZNCamera* cam = GetCamera();
    const Storey& storey = storeys[shownStorey];
    if (before >= 0)
    {
        cam->SetPosition(cam->GetPosition() + ZNVector3(0.0f, storey.floor - storeys[before].floor, 0.0f));
        return;
    }
    ZNVector3 low(FLT_MAX, 0.0f, FLT_MAX), high(-FLT_MAX, 0.0f, -FLT_MAX);
    for (const RoomShown& room : rooms)   // of all storeys: the same place for each
        for (const ZNVector3& corner : room.outline)
        {
            low = ZNVector3((std::min)(low.x, corner.x), 0.0f, (std::min)(low.z, corner.z));
            high = ZNVector3((std::max)(high.x, corner.x), 0.0f, (std::max)(high.z, corner.z));
        }
    const ImVec2 screen = ImGui::GetIO().DisplaySize;
    const float free = (std::max)(200.0f, screen.x - UILayout::PanelWidth - 2.0f * UILayout::Margin);   // beside the panel
    const float tall = 2.0f * std::tan(0.5f * cam->GetFieldOfView());   // seen at a distance of 1
    const float pitch = kPlanPitch / 57.29578f;
    // The near edge looks larger than the far one: some more room for it.
    const float away = 1.04f * (std::max)((high.z - low.z) * std::sin(pitch) / tall, (high.x - low.x) / (tall * free / (std::max)(1.0f, screen.y)))
                     + 0.5f * (high.z - low.z) * std::cos(pitch);
    const ZNVector3 middle(0.5f * (low.x + high.x) + 0.5f * (screen.x - free) / (std::max)(1.0f, screen.y) * tall * away, storey.floor, 0.5f * (low.z + high.z));
    cam->SetRotation(-kPlanPitch, 0.0f);
    cam->SetPosition(middle - cam->GetForward() * away);
    cam->SetMoveSpeed((std::max)(5.0f, 0.35f * away));
}

void BuildingScene::ApplyStorey(int index)
{
    Setting& old = shownStorey < 0 ? whole : plan;
    old = { walls, partsShown };
    shownStorey = index;
    for (const Storey& storey : storeys)
        SetGroupShown(storey.group, IsShown(storey.group));
    if (index < 0)
        SetCut(std::nullopt);
    else
        SetCut(ZNWorldView::Cut{ storeys[index].floor + kCutHeight, { std::begin(kCutLooks), std::end(kCutLooks) }, "cut" });
    const Setting next = index < 0 ? whole : plan;
    ShowWalls(next.walls);
    for (size_t i = 0; i < next.parts.size(); ++i)
        ShowPart(i, next.parts[i]);
}

// On a plan, and wherever the ceilings are taken off to look in from above. Whoever walks sees the floor itself.
void BuildingScene::ColorRooms()
{
    if (shownStorey < 0 && (ceilings || !doors || walls != Showing::Solid))
    {
        SetRoomLooks(nullptr);
        return;
    }
    std::unordered_map<std::string, std::string> lookOf;
    const std::vector<ZNSim::Room>& found = simulation->GetWorld().GetRooms();
    for (size_t i = 0; i < found.size(); ++i)
        if (!rooms[i].outline.empty())
            lookOf[found[i].name + "/" + found[i].group] = "zone_" + std::to_string(rooms[i].zone % std::size(kZoneColors));
    SetRoomLooks([this, lookOf](const ZNSim::Room& room) {
        const auto own = lookOf.find(room.name + "/" + room.group);
        return own != lookOf.end() && IsShown(room.group) ? own->second : std::string();
    });
}

void BuildingScene::RenderUI()
{
    WorldScene::RenderUI();
    if (shownStorey >= 0 && simulation)
        RenderRooms();
}

// The names in the rooms, as far as they fit. The one under the mouse is told in full.
void BuildingScene::RenderRooms()
{
    const ZNCamera* cam = GetCamera();
    const ImVec2 screen = ImGui::GetIO().DisplaySize;
    const ZNMatrix4 project = cam->ProjectionMatrix();
    const auto onScreen = [&](const ZNVector3& place, ImVec2& at) {
        const ZNVector3 to = place - cam->GetPosition();
        const auto along = [&](const ZNVector3& way) { return to.x * way.x + to.y * way.y + to.z * way.z; };
        const float deep = along(cam->GetForward());
        if (deep < 0.5f)
            return false;
        at = ImVec2((0.5f + 0.5f * along(cam->GetRight()) * project._11 / deep) * screen.x, (0.5f - 0.5f * along(cam->GetUp()) * project._22 / deep) * screen.y);
        return true;
    };

    ImDrawList* draw = ImGui::GetBackgroundDrawList();
    ImFont* font = ImGui::GetFont();
    const std::string& group = storeys[shownStorey].group;
    for (const RoomShown& room : rooms)
    {
        ImVec2 middle, left, right, front, back;
        const ZNVector3 x(0.5f * room.width, 0.0f, 0.0f), z(0.0f, 0.0f, 0.5f * room.depth);
        if (room.group != group || !onScreen(room.middle, middle) || !onScreen(room.middle - x, left) || !onScreen(room.middle + x, right)
            || !onScreen(room.middle - z, front) || !onScreen(room.middle + z, back))
            continue;
        const float width = std::hypot(right.x - left.x, right.y - left.y) - 6.0f, height = std::hypot(front.x - back.x, front.y - back.y) - 2.0f;
        const float size = std::clamp(0.30f * height, 12.0f, 19.0f);
        const auto wide = [&](const std::string& text) { return font->CalcTextSizeA(size, FLT_MAX, 0.0f, text.c_str()).x; };
        const auto write = [&](const std::string& text, float line) {
            const ImVec2 place(std::round(middle.x - 0.5f * wide(text)), std::round(middle.y + line * size));
            draw->AddText(font, size, place, night ? IM_COL32(236, 236, 240, 255) : IM_COL32(16, 16, 20, 255), text.c_str());
        };
        const bool name = wide(room.name) <= width, number = !room.number.empty() && wide(room.number) <= width;
        if (name && number && height >= 2.0f * size)
        {
            write(room.name, -1.0f);
            write(room.number, 0.0f);
        }
        else if (height >= 0.8f * size && (number || name))
            write(name ? room.name : room.number, -0.5f);
    }

    if (ImGui::GetIO().WantCaptureMouse || GetView() != View::Free)
        return;
    const ImVec2 mouse = ImGui::GetIO().MousePos;
    if (mouse.x < 0.0f || mouse.y < 0.0f || mouse.x >= screen.x || mouse.y >= screen.y)
        return;
    const ZNVector3 way = cam->GetRayThrough(mouse.x / screen.x, mouse.y / screen.y);
    if (way.y > -0.01f)
        return;
    const ZNVector3 at = cam->GetPosition() + way * ((storeys[shownStorey].floor - cam->GetPosition().y) / way.y);
    for (const RoomShown& room : rooms)
        if (room.group == group && IsInside(room.outline, at.x, at.z))
        {
            ImGui::SetTooltip("%s%s%s", room.name.c_str(), room.number.empty() ? "" : "\n", room.number.c_str());
            break;
        }
}

void BuildingScene::AddRules(ZNSim::Simulation& sim)
{
    sim.AddRule(std::make_unique<ZNSim::PlumbingRule>());
    sim.AddRule(std::make_unique<ZNSim::CircuitRule>());
    sim.AddRule(std::make_unique<ZNSim::HeatRule>());
    sim.AddRule(std::make_unique<ZNSim::ElevatorRule>());
    sim.AddRule(std::make_unique<ZNSim::WalkRule>());
    sim.AddRule(std::make_unique<ZNSim::PhysicsRule>());
    sim.AddRule(std::make_unique<ZNSim::ReturnFallenRule>(-3.0f));   // there is no ground around the house
    FindFixtures(sim.GetWorld());
    FindPanels(sim.GetWorld());
}

void BuildingScene::FindPanels(const ZNSim::World& world)
{
    using Type = ZNSim::CircuitPart::Type;
    const std::vector<ZNSim::CircuitPart>& parts = world.GetCircuit();
    const auto rooms = RoomsOf(world);
    const auto roomOf = [&](const std::string& name) {
        const auto found = rooms.find(name);
        return found == rooms.end() ? std::string("Elsewhere") : found->second;
    };
    std::unordered_map<std::string, std::vector<int>> from;
    for (size_t i = 0; i < parts.size(); ++i)
        from[parts[i].from].push_back(static_cast<int>(i));
    // Everything behind a point, on along the wires and switches until something uses it up.
    const auto behind = [&](const std::string& start, const std::function<void(int)>& does) {
        std::unordered_set<std::string> seen;
        std::vector<std::string> open = { start };
        while (!open.empty())
        {
            const std::string point = open.back();
            open.pop_back();
            if (!seen.insert(point).second)
                continue;
            for (const int i : from[point])
            {
                if (parts[i].name.starts_with("feeder_"))   // to another panel
                    continue;
                does(i);
                if (parts[i].type != Type::Load)
                    open.push_back(parts[i].to);
            }
        }
    };

    std::map<std::string, Panel> found;
    std::map<std::string, std::vector<std::string>> lines;   // of each panel: where they start
    for (size_t i = 0; i < parts.size(); ++i)
        if (parts[i].type == Type::Source)
            found[PanelIn(parts[i].name, "power_")].sources.push_back(static_cast<int>(i));
        else if (parts[i].name.starts_with("main_breaker_"))
        {
            const std::string name = PanelIn(parts[i].name, "main_breaker_");
            found[name].breakers.push_back(static_cast<int>(i));
            lines[name].push_back(parts[i].to);
        }
    // All that a switch works. Those of one machine, one for each line it is on, have the same control.
    std::unordered_map<std::string, std::set<int>> works;
    controlOf.clear();
    for (const ZNSim::CircuitPart& part : parts)
        if (part.type == Type::Switch)
            behind(part.to, [&](int i) {
                if (parts[i].type != Type::Load)
                    return;
                works[part.control].insert(i);
                controlOf[parts[i].name] = part.control;
            });

    // Back from what uses it to the first breaker.
    std::unordered_map<std::string, int> into;
    for (size_t i = 0; i < parts.size(); ++i)
        if (parts[i].type != Type::Load)
            into[parts[i].to] = static_cast<int>(i);
    breakerOf.clear();
    for (const ZNSim::CircuitPart& part : parts)
        if (part.type == Type::Load)
            for (auto before = into.find(part.from); before != into.end(); before = into.find(parts[before->second].from))
                if (parts[before->second].type == Type::Breaker || parts[before->second].type == Type::Source)
                {
                    breakerOf[part.name] = parts[before->second].control;
                    break;
                }
    // What works by itself: a click changes what it depends on.
    for (auto& [name, control] : automatic)
        if (control.empty())
            control = breakerOf[name];
    for (const ZNSim::Elevator& elevator : world.GetElevators())
        if (!elevator.pump.empty())
            automatic[elevator.pump] = breakerOf[elevator.pump];

    const auto titleOf = [&](const ZNSim::CircuitPart& breaker) {
        if (breaker.name.starts_with("main_breaker_"))
            return "Main, line " + std::to_string(breaker.name.back() - 'a' + 1);
        std::set<std::string> served;
        std::string machine;
        behind(breaker.to, [&](int i) {
            if (parts[i].type != Type::Load)
                return;
            machine = parts[i].name;
            served.insert(roomOf(machine));
        });
        if (!breaker.name.starts_with("breaker_"))   // its own
            return UILayout::Readable(machine, false);
        std::string title;
        for (const std::string& room : served)
            title += (title.empty() ? "" : ", ") + room;
        return title;
    };
    panels.clear();
    for (auto& [name, panel] : found)
    {
        panel.name = name;
        const bool number = name.find_first_not_of("0123456789") == std::string::npos;
        panel.title = number ? "Home " + name : name;
        if (!number)
            std::transform(panel.title.begin(), panel.title.end(), panel.title.begin(), [](unsigned char letter) { return static_cast<char>(std::toupper(letter)); });
        std::set<int> own;   // in the order of the file
        for (const std::string& line : lines[name])
            behind(line, [&](int i) { own.insert(i); });
        std::set<std::string> listed;
        for (const int i : own)
        {
            const ZNSim::CircuitPart& part = parts[i];
            if (part.type == Type::Load)
            {
                panel.loads.push_back(i);
                if (part.name.starts_with("outlet_"))
                    panel.plugged.push_back(i);
            }
            else if (part.type == Type::Switch && listed.insert(part.control).second && !works[part.control].empty())
            {
                const std::set<int>& loads = works[part.control];
                const std::string& first = parts[*loads.begin()].name;
                const bool group = part.control.ends_with("_lights");
                panel.devices.push_back({ i, { loads.begin(), loads.end() }, group ? "lights" : part.control, roomOf(first) });
            }
            else if (part.type == Type::Breaker)
            {
                panel.breakers.push_back(i);
                if (part.name.starts_with("breaker_"))
                    panel.ordinary.push_back(i);
            }
        }
        std::sort(panel.breakers.begin(), panel.breakers.end());
        for (const int i : panel.breakers)
            panel.titles[i] = titleOf(parts[i]);
        std::stable_sort(panel.devices.begin(), panel.devices.end(), [&](const Panel::Device& a, const Panel::Device& b) {
            return std::make_pair(a.room, UILayout::Readable(a.kind, false)) < std::make_pair(b.room, UILayout::Readable(b.kind, false));
        });
        std::vector<Panel::Device*> devices;
        for (Panel::Device& device : panel.devices)
            devices.push_back(&device);
        NumberByRoom(devices, [](const Panel::Device& device) { return device.kind; });
        panels.push_back(std::move(panel));
    }
}

void BuildingScene::Update(float deltaTime)
{
    if (!opened)
        Open();
    if (wantsDaylight)
        ApplyDaylight();
    wantsDaylight = false;
    WorldScene::Update(deltaTime);
}

// By day it shows where everything is, by night which lamps are on.
void BuildingScene::ApplyDaylight()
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

// By where the water comes from, and by room.
void BuildingScene::FindFixtures(const ZNSim::World& world)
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
                automatic[name] = name == parts[i].name ? parts[i].control : std::string();   // its breaker, from FindPanels()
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
    mains.clear();
    for (size_t begin = 0; begin < fixtures.size();)   // the numbers start again behind each main
    {
        std::vector<Fixture*> own;
        mains.push_back(fixtures[begin].main);
        for (const int main = fixtures[begin].main; begin < fixtures.size() && fixtures[begin].main == main; ++begin)
            own.push_back(&fixtures[begin]);
        NumberByRoom(own, [](const Fixture& f) { return f.name; });
    }
}

// The thing closest to the line, and of those behind each other the nearest. Walls are no obstacle unless they are solid; then only what is near counts.
bool BuildingScene::OnClickRay(const ZNSim::World& world, const ZNVector3& eye, const ZNVector3& way)
{
    const float reach = shownStorey >= 0 ? 1000.0f : walls == Showing::Solid ? 4.0f : 100.0f;   // nothing is in the way of a plan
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
        if (const ZNSim::Object* object = world.Find(fixture.name); object && !IsShown(object->group))
            continue;
        if (fixture.cistern >= 0)
            offer(fixture.position, 0.12f, [this, control = pipes[fixture.cistern].control] { SetControl(control, true); });
        else if (fixture.cold >= 0 && fixture.hot >= 0)
            offer(fixture.position, 0.12f, [this, &world, cold = pipes[fixture.cold].control, hot = pipes[fixture.hot].control] {
                const bool coldOn = world.IsControlOn(cold), hotOn = world.IsControlOn(hot);
                SetControl(cold, !hotOn);
                SetControl(hot, coldOn);
            });
        else if (const int only = (std::max)(fixture.cold, fixture.hot); only >= 0)
            offer(fixture.position, 0.12f, toggle(pipes[only].control));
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

    for (const ZNSim::Elevator& elevator : world.GetElevators())
        for (const ZNSim::Elevator::Button& button : elevator.buttons)
            if (const ZNSim::Object* object = world.Find(button.object); object && IsShown(object->group))
                offer(MiddleOf(*object), 0.08f, [this, call = elevator.CallOf(button.stop)] { SetControl(call, true); });

    // Everything on a switch, and the switches.
    std::unordered_map<std::string, std::string> switches;
    for (const ZNSim::CircuitPart& part : world.GetCircuit())
        if (part.type == ZNSim::CircuitPart::Type::Switch)
            switches[part.name] = part.control;
    for (const ZNSim::Object& object : world.GetObjects())
    {
        if (!IsShown(object.group))
            continue;
        if (object.look == "panel")
            offer(MiddleOf(object), 0.3f, [this, &world, panel = object.name.substr(object.name.rfind('_') + 1)] { ClickPanel(world, panel); });
        else if (automatic.count(object.name))
            offer(MiddleOf(object), 0.35f, toggle(automatic[object.name]));
        else if (const auto own = controlOf.find(object.name); own != controlOf.end())
            offer(MiddleOf(object), object.look == "outlet" ? 0.07f : object.look == "lamp" ? 0.22f : 0.35f, toggle(own->second));
        else if (const auto works = switches.find(object.name); works != switches.end())
            offer(MiddleOf(object), 0.07f, toggle(works->second));
    }
    if (act)
        act();
    return act != nullptr;
}

// Puts back what let go. When nothing did, the main breaker goes off.
void BuildingScene::ClickPanel(const ZNSim::World& world, const std::string& panel)
{
    for (size_t i = 0; i < panels.size(); ++i)
    {
        if (panels[i].name != panel)
            continue;
        if (panels.size() > kMostColumns)   // and shows it
        {
            shownPanel = static_cast<int>(i);
            tab = 1;
        }
        bool any = false;
        for (const int k : panels[i].breakers)
            if (const std::string control = world.GetCircuit()[k].control; world.IsControlOn(control))
            {
                SetControl(control, false);
                any = true;
            }
        if (!any)
            SetControl("main_breaker_" + panel + "_off", true);
    }
}

void BuildingScene::ShowWalls(Showing showing)
{
    walls = showing;
    for (const char* look : kWallLooks)
        SetShowing(look, showing);
    if (!doors)
        SetShowing("door", Showing::Hidden);
    if (!ceilings && doors)   // whoever walks sees them
        SetShowing("ceiling", Showing::Hidden);
    if (simulation)
        ColorRooms();
}

// Nobody should walk into furniture they cannot see, or wonder which doors are open.
void BuildingScene::OnView(View view)
{
    const bool walks = view == View::Walk;
    const size_t furniture = std::size(kParts) - 1;
    doors = !walks;
    if (walks && shownStorey >= 0)   // through all of the building
    {
        planBefore = shownStorey;
        ApplyStorey(-1);
    }
    GetCamera()->SetLevel(!walks && planBefore >= 0);
    if (walks)
    {
        before = { walls, partsShown[furniture] };
        tab = 2;   // tells the keys
    }
    ShowWalls(walks ? Showing::Solid : before.walls);
    ShowPart(furniture, walks || before.furniture);
    if (!walks && planBefore >= 0)
    {
        ApplyStorey(planBefore);
        planBefore = -1;
    }
}

void BuildingScene::ShowPart(size_t index, bool shown)
{
    partsShown[index] = shown;
    for (const char* look : kParts[index].looks)
        SetShowing(look, shown ? Showing::Solid : Showing::Hidden);
}

void BuildingScene::OnKeyboardEvent(const KeyboardEvent& event)
{
    if (event.state == KEY_STATE::DOWN && event.type == KEY_TYPE::KEY_X)
        ShowWalls(walls == Showing::Solid ? Showing::SeeThrough : Showing::Solid);
    else if (event.state == KEY_STATE::DOWN && event.type == KEY_TYPE::KEY_F)
    {
        int next = shownStorey + 1;
        while (next < static_cast<int>(storeys.size()) && !storeys[next].rooms)
            ++next;
        ShowStorey(next < static_cast<int>(storeys.size()) ? next : -1);
    }
    else if (event.state == KEY_STATE::DOWN && event.type == KEY_TYPE::KEY_L)
    {
        night = !night;
        wantsDaylight = true;
    }
    else
        WorldScene::OnKeyboardEvent(event);
}

void BuildingScene::RenderBarExtras()
{
    if (!rooms.empty())
    {
        const bool walks = GetView() == View::Walk;
        ImGui::SameLine(0.0f, 24.0f);
        if (UILayout::Toggle("Whole", !walks && shownStorey < 0))
            ShowStorey(-1);
        ImGui::SetItemTooltip("F: the next one");
        for (size_t i = storeys.size(); i-- > 0;)
            if (storeys[i].rooms)
            {
                ImGui::SameLine();
                if (UILayout::Toggle(storeys[i].name.c_str(), !walks && shownStorey == static_cast<int>(i)))
                    ShowStorey(static_cast<int>(i));
            }
    }
    ImGui::SameLine();
    if (UILayout::Toggle("Night", night))
    {
        night = !night;
        wantsDaylight = true;
    }
    ImGui::SetItemTooltip("L");
}

// Whose taps or breakers are listed.
void BuildingScene::Choose(const char* heading, const std::vector<std::string>& names, int& shown)
{
    constexpr float kWidth = 170.0f;
    UILayout::Section(heading);
    shown = std::clamp(shown, 0, (std::max)(0, static_cast<int>(names.size()) - 1));
    if (names.size() < 2)
        return;
    ImGui::SameLine(ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x - kWidth);
    std::vector<const char*> texts;
    for (const std::string& name : names)
        texts.push_back(name.c_str());
    if (names.size() <= kMostColumns)
        UILayout::Choose(heading, texts, shown, kWidth);
    else
    {
        ImGui::SetNextItemWidth(kWidth);
        ImGui::PushID(heading);
        ImGui::Combo("##which", &shown, texts.data(), static_cast<int>(texts.size()), 20);
        ImGui::PopID();
    }
}

// How much comes from the street, and what is open. Taps are the same in both worlds, the pressure is not.
bool BuildingScene::RenderWater(ZNSim::Simulation& sim)
{
    ZNSim::World& world = sim.GetWorld();
    std::vector<ZNSim::PipePart>& parts = world.GetPlumbing();
    const std::vector<ZNSim::PipeFlow>& flows = world.GetPipeFlows();
    bool changed = false;
    std::vector<std::string> names;
    for (size_t i = 0; i < mains.size(); ++i)
        names.push_back("Home " + std::to_string(i + 1));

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
    if (BeginColumns(names))
    {
        row("Now", [&](int i) { ImGui::Text("%.2f l/s", flows[i].liters); });
        row("Used", [&](int i) { ImGui::Text("%.1f l", flows[i].total); });
        row("Pressure", [&](int i) { slider(i, &ZNSim::PipePart::bar, 0.1f, 6.0f, 1.0f, "%.1f bar"); });
        row("Street water", [&](int i) { slider(i, &ZNSim::PipePart::degrees, 2.0f, 30.0f, 1.0f, "%.0f \xC2\xB0""C"); });
        boilerRow("Boiler", [&](int i) {
            bool on = !world.IsControlOn(parts[i].control);
            if (UILayout::Checkbox("##on", &on))
                SetControl(parts[i].control, !on);
            ImGui::SameLine();
            RenderDegrees(flows[i].degrees);
        });
        boilerRow("Heating with", [&](int i) { ImGui::Text("%.1f kW", flows[i].watts / 1000.0f); });
        boilerRow("Heat used", [&](int i) { ImGui::Text("%.2f kWh", flows[i].joules / 3.6e6); });
        boilerRow("Heats to", [&](int i) { slider(i, &ZNSim::PipePart::degrees, 30.0f, 70.0f, 1.0f, "%.0f \xC2\xB0""C"); });
        boilerRow("Max. power", [&](int i) { slider(i, &ZNSim::PipePart::watts, 1.0f, 60.0f, 1000.0f, "%.1f kW"); });
        ImGui::EndTable();
    }

    Choose("Taps", names, shownMain);
    if (mains.size() == panels.size())   // the same families
        shownPanel = shownMain;
    const auto tap = [&](const char* id, int part) {
        ImGui::TableNextColumn();
        if (part < 0)
            return;
        bool on = world.IsControlOn(parts[part].control);
        if (UILayout::Checkbox(id, &on))
            SetControl(parts[part].control, on);
    };
    if (ImGui::BeginTable("taps", 7, ImGuiTableFlags_SizingFixedFit))
    {
        ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthStretch);
        for (const char* title : { "Cold", "Hot", "Drain", "cm", "\xC2\xB0""C", "l/s" })
            ImGui::TableSetupColumn(title, ImGuiTableColumnFlags_WidthFixed, title[0] == 'l' || title[0] == 'c' ? 32.0f : title[0] == '\xC2' ? 42.0f : 0.0f);
        ImGui::TableNextRow();
        for (int i = 0; i < 7; ++i)
        {
            ImGui::TableNextColumn();
            ImGui::TextDisabled("%s", ImGui::TableGetColumnName(i));
        }
        std::string room;
        for (const Fixture& fixture : fixtures)
        {
            if (fixture.main != mains[shownMain])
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
    UILayout::Hint("In the building: click a tap, a basin (its plug), a toilet or a boiler.");
    return changed;
}

// What the panels supply, their breakers, and everything that can be switched on.
bool BuildingScene::RenderPower(ZNSim::Simulation& sim)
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
    std::vector<std::string> names, columns;
    for (const Panel& panel : panels)
        names.push_back(panel.title);
    const bool many = panels.size() > kMostColumns;   // then only the chosen one
    if (many)
        Choose("Panel", names, shownPanel);
    else
        columns = names;
    const auto row = [&](const char* label, const std::function<void(const Panel&)>& cell) {
        Row(label, many ? 1 : panels.size(), [&](size_t i) { cell(panels[many ? shownPanel : i]); });
    };
    if (!panels.empty() && BeginColumns(many ? std::vector<std::string>{ names[shownPanel] } : columns))
    {
        row("Now", [&](const Panel& panel) {
            float watts = 0.0f;
            for (const int i : panel.sources)
                watts += std::fabs(parts[i].volts * flows[i].amps);
            if (panel.sources.empty())   // behind another panel
                for (const int i : panel.loads)
                    watts += std::fabs(flows[i].volts * flows[i].amps);
            ImGui::Text("%.0f W", watts);
        });
        if (!many || !panels[shownPanel].sources.empty())
            row("Voltage", [&](const Panel& panel) {
                const bool high = !panel.sources.empty() && parts[panel.sources.front()].volts > 151.0f;
                slider(&ZNSim::CircuitPart::volts, high ? 151.5f : 60.0f, high ? 350.0f : 150.0f, "%.0f V", panel.sources);
            });
        row("Per outlet", [&](const Panel& panel) { slider(&ZNSim::CircuitPart::watts, 50.0f, 3000.0f, "%.0f W", panel.plugged); });
        row("Breakers", [&](const Panel& panel) { slider(&ZNSim::CircuitPart::amps, 10.0f, 60.0f, "%.0f A", panel.ordinary); });
        row("Can trip", [&](const Panel& panel) {
            bool trips = !panel.breakers.empty() && parts[panel.breakers.front()].trips;
            if (!UILayout::Checkbox("##trips", &trips))
                return;
            for (const int i : panel.breakers)
            {
                parts[i].trips = trips;
                sim.GetInitial().circuit[i] = parts[i];
            }
            changed = true;
        });
        ImGui::EndTable();
    }

    if (many)
        UILayout::Section("Breakers");
    else
        Choose("Breakers", names, shownPanel);
    if (mains.size() == panels.size())
        shownMain = shownPanel;
    if (shownPanel < static_cast<int>(panels.size()))
    {
        const Panel& panel = panels[shownPanel];
        ImGui::PushID(shownPanel);
        if (ImGui::BeginTable("breakers", 4, ImGuiTableFlags_SizingFixedFit))
        {
            ImGui::TableSetupColumn("on");
            ImGui::TableSetupColumn("name", ImGuiTableColumnFlags_WidthStretch);
            ImGui::TableSetupColumn("load", ImGuiTableColumnFlags_WidthFixed, 64.0f);
            ImGui::TableSetupColumn("amps", ImGuiTableColumnFlags_WidthFixed, 100.0f);
            std::set<std::string> seen;
            for (const int i : panel.breakers)
            {
                const ZNSim::CircuitPart& part = parts[i];
                const bool second = !seen.insert(part.control).second;   // of a pair, for 240 V: they go together
                if (second && !part.name.starts_with("main_"))
                    continue;
                ImGui::PushID(part.name.c_str());
                ImGui::TableNextColumn();
                bool on = !world.IsControlOn(part.control);
                if (UILayout::Checkbox("##on", &on))
                    SetControl(part.control, !on);
                ImGui::TableNextColumn();
                ImGui::AlignTextToFramePadding();
                ImGui::TextUnformatted(panel.titles.at(i).c_str());
                ImGui::SetItemTooltip("%s", part.name.c_str());
                ImGui::TableNextColumn();
                RenderLoad(std::fabs(flows[i].amps) / part.amps);
                ImGui::TableNextColumn();
                // Too much: how close it is to letting go.
                if (flows[i].heat > 0.005f)
                    ImGui::TextColored(ImVec4(0.75f, 0.05f, 0.05f, 1.0f), "heat %.0f %%", 100.0f * flows[i].heat);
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
                for (const Panel::Device& device : panel.devices)
                {
                    const int i = device.control;
                    RoomHeading(device.room, room, 1);
                    ImGui::PushID(i);
                    ImGui::TableNextColumn();
                    bool on = world.IsControlOn(parts[i].control);
                    ImGui::BeginDisabled(automatic.count(parts[i].control) != 0);   // the boiler does that by itself
                    if (UILayout::Checkbox("##on", &on))
                        SetControl(parts[i].control, on);
                    ImGui::EndDisabled();
                    ImGui::TableNextColumn();
                    ImGui::AlignTextToFramePadding();
                    if (device.loads.size() > 1 && device.kind == "lights")
                        ImGui::Text("%s (%d)", device.title.c_str(), static_cast<int>(device.loads.size()));
                    else
                        ImGui::TextUnformatted(device.title.c_str());
                    ImGui::SetItemTooltip("%s", parts[i].control.c_str());
                    ImGui::TableNextColumn();
                    float watts = 0.0f;
                    for (const int load : device.loads)
                        watts += std::fabs(flows[load].volts * flows[load].amps);
                    ImGui::Text("%.0f V   %.0f W", std::fabs(flows[device.loads.front()].volts), watts);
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
                if (const auto own = controlOf.find(object.name); own != controlOf.end())
                    SetControl(own->second, true);
    ImGui::SameLine();
    if (ImGui::Button("Everything off"))
        for (const ZNSim::CircuitPart& part : parts)
            if (part.type == Type::Switch)
                SetControl(part.control, false);
    UILayout::Hint("In the building: click a lamp, a switch, an outlet, a machine or a breaker panel.");
    return changed;
}

// Where the cabs are, and what they need. Calls are the same in both worlds.
void BuildingScene::RenderElevators(ZNSim::Simulation& sim, bool& changed)
{
    ZNSim::World& world = sim.GetWorld();
    std::vector<ZNSim::Elevator>& elevators = world.GetElevators();
    const std::vector<ZNSim::Cab>& cabs = world.GetCabs();
    std::vector<std::string> names;
    for (const ZNSim::Elevator& elevator : elevators)
        names.push_back(UILayout::Readable(elevator.name));
    if (!BeginColumns(names))
        return;
    const auto row = [&](const char* label, const std::function<void(size_t)>& cell) { Row(label, elevators.size(), cell); };
    row("Now", [&](size_t i) {
        const char* doing[] = { "Waits", "Doors open", "Doors close", "Goes up", "Goes down", "No electricity" };
        ImGui::TextUnformatted(doing[static_cast<int>(cabs[i].doing)]);
    });
    row("Height", [&](size_t i) { ImGui::Text("%.2f m", cabs[i].height); });
    row("Speed now", [&](size_t i) { ImGui::Text("%.2f m/s", std::fabs(cabs[i].velocity)); });
    row("Pump uses", [&](size_t i) {
        float watts = 0.0f;
        for (size_t k = 0; k < world.GetCircuit().size(); ++k)
            if (const std::string& name = world.GetCircuit()[k].name; world.GetCircuit()[k].type == ZNSim::CircuitPart::Type::Load && name.starts_with(elevators[i].pump) && !elevators[i].pump.empty())
                watts += std::fabs(world.GetFlows()[k].volts * world.GetFlows()[k].amps);
        ImGui::Text("%.1f kW", watts / 1000.0f);
    });
    row("Go to", [&](size_t i) {
        for (int stop = static_cast<int>(elevators[i].stops.size()) - 1; stop >= 0; --stop)
        {
            const std::string call = elevators[i].CallOf(stop);
            if (UILayout::Toggle(("Floor " + std::to_string(stop + 1)).c_str(), world.IsControlOn(call)))
                SetControl(call, true);
            if (stop > 0)
                ImGui::SameLine();
        }
    });
    const auto breaker = [&](const std::string& user) {
        const auto found = breakerOf.find(user);
        if (found == breakerOf.end())
            return;
        bool on = !world.IsControlOn(found->second);
        if (UILayout::Checkbox("##on", &on))
            SetControl(found->second, !on);
        ImGui::SetItemTooltip("%s", found->second.c_str());
    };
    ImGui::EndTable();
    UILayout::Section("Conditions");
    if (!BeginColumns(names))
        return;
    row("Top speed", [&](size_t i) {
        if (!UILayout::Bar("##value", &elevators[i].speed, 0.1f, 2.5f, "%.2f m/s", ImGuiSliderFlags_AlwaysClamp))
            return;
        sim.GetInitial().elevators[i].speed = elevators[i].speed;
        changed = true;
    });
    row("Pump breaker", [&](size_t i) { breaker(elevators[i].pump); });
    row("Doors, lamp", [&](size_t i) { breaker(elevators[i].supply); });
    ImGui::EndTable();
    UILayout::Hint("In the building: click a button beside the doors or in the cab. Its pump: a click on it turns its breaker off.");
}

// What the colors of the plan mean.
void BuildingScene::RenderZones()
{
    if (!ImGui::BeginTable("zones", 2, ImGuiTableFlags_SizingStretchSame))
        return;
    const float size = ImGui::GetFrameHeight();
    for (size_t i = 0; i < zones.size(); ++i)
    {
        const std::string& group = storeys[shownStorey].group;
        if (std::none_of(rooms.begin(), rooms.end(), [&](const RoomShown& room) { return room.group == group && room.zone == static_cast<int>(i); }))
            continue;
        const ZNVector3 color = kZoneColors[i % std::size(kZoneColors)];
        ImGui::TableNextColumn();
        ImGui::PushID(static_cast<int>(i));
        ImGui::ColorButton("##color", ImVec4(color.x, color.y, color.z, 1.0f), ImGuiColorEditFlags_NoTooltip | ImGuiColorEditFlags_NoDragDrop, ImVec2(size, size));
        ImGui::SameLine();
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(zones[i].c_str());
        ImGui::PopID();
    }
    ImGui::EndTable();
}

// What is shown, not a condition: the same for both worlds.
void BuildingScene::RenderView()
{
    ImGui::TextDisabled("Walls and floors");
    int showing = static_cast<int>(walls);
    if (UILayout::Choose("walls", { "Solid", "See-through", "Hidden" }, showing))
        ShowWalls(static_cast<Showing>(showing));
    ImGui::BeginDisabled(walls != Showing::SeeThrough);
    float percent = GetSeeThroughOpacity() * 100.0f;
    if (UILayout::Slider("Opacity", &percent, 0.5f, 60.0f, "%.1f %%", ImGuiSliderFlags_Logarithmic | ImGuiSliderFlags_AlwaysClamp))
        SetSeeThroughOpacity(percent / 100.0f);
    ImGui::EndDisabled();

    UILayout::Section(shownStorey < 0 ? "Storeys" : "Colors");
    if (shownStorey >= 0)
        RenderZones();
    else if (ImGui::BeginTable("storeys", 2, ImGuiTableFlags_SizingStretchSame))
    {
        for (Storey& storey : storeys)
        {
            ImGui::TableNextColumn();
            if (UILayout::Checkbox(storey.name.c_str(), &storey.shown))
                SetGroupShown(storey.group, storey.shown);
        }
        ImGui::EndTable();
    }

    if (shownStorey < 0 && UILayout::Checkbox("Ceilings", &ceilings))
        ShowWalls(walls);

    UILayout::Section("Parts");
    const float size = ImGui::GetFrameHeight();
    for (size_t i = 0; i < std::size(kParts); ++i)
    {
        const Part& part = kParts[i];
        ImGui::PushID(part.name);
        bool shown = partsShown[i];
        if (UILayout::Checkbox(part.name, &shown))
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

bool BuildingScene::RenderPanelControls(ZNSim::Simulation& sim)
{
    std::vector<const char*> tabs = { "Water", "Electricity", "View" };
    if (!sim.GetWorld().GetElevators().empty())
        tabs.push_back("Elevator");
    tab = (std::min)(tab, static_cast<int>(tabs.size()) - 1);
    UILayout::Choose("tab", tabs, tab);
    bool changed = false;
    if (tab == 0)
        changed = RenderWater(sim);
    else if (tab == 1)
        changed = RenderPower(sim);
    else if (tab == 3)
        RenderElevators(sim, changed);
    else
    {
        RenderView();
        RenderWalkHelp();
    }
    return changed;
}
