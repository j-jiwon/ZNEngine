#include "IndoorScene.h"
#include "TestApp/UI/UILayout.h"
#include "ZNFramework/Simulation/Rules/CircuitRule.h"
#include "ZNFramework/Simulation/Rules/DriveRule.h"
#include "ZNFramework/Simulation/Rules/PhysicsRule.h"
#include "ZNFramework/Simulation/Rules/ReturnFallenRule.h"
#include "ZNFramework/Simulation/Rules/WalkRule.h"
#include <imgui.h>
#include <nlohmann/json.hpp>
#include <algorithm>
#include <cctype>
#include <cmath>
#include <fstream>
#include <stdexcept>

using namespace ZNFramework;
using nlohmann::json;

namespace
{
    constexpr const char* kLightsOff = "lights_off";   // the control of the breaker of all lights
    constexpr const char* kCeiling = "ceiling";        // the group
    constexpr const char* kCutWalls = "cut";           // the tops of the walls, seen instead of the ceiling
    constexpr float kDoorOpens = 1.3f, kDoorCloses = 1.7f;   // from its middle, m

    constexpr float kOpenRoof = 0.25f;
    constexpr float kDark = 0.12f;   // of the light from all around, that is left without lamps

    // Names of SurfacePattern, in its order.
    constexpr const char* kPatterns[] = { "plain", "plaster", "wood", "planks", "tiles", "bricks", "concrete", "paving", "fabric",
                                          "brushed", "shingles", "ceiling_tiles", "carpet", "laminate" };

    SurfacePattern PatternOf(const std::string& name)
    {
        for (size_t i = 0; i < std::size(kPatterns); ++i)
            if (name == kPatterns[i])
                return static_cast<SurfacePattern>(i);
        throw std::runtime_error("unknown pattern '" + name + "'");
    }

    ZNVector3 VectorOf(const json& j) { return ZNVector3(j.at(0).get<float>(), j.at(1).get<float>(), j.at(2).get<float>()); }
}

IndoorScene::IndoorScene(std::string file)
    : WorldScene(file), worldFile(std::move(file))
{
}

std::vector<std::string> IndoorScene::FindLocalWorlds()
{
    std::vector<std::string> found;
    std::error_code none;   // most computers have no such folder
    for (const auto& entry : std::filesystem::directory_iterator(GetResourcePath() / L"Worlds" / L"Local", none))
        if (const std::string name = entry.path().filename().string(); name.ends_with(".json") && !name.ends_with(".looks.json"))
            found.push_back("Local/" + name);
    std::sort(found.begin(), found.end());
    return found;
}

std::string IndoorScene::TitleOf(const std::string& file)
{
    std::string title = std::filesystem::path(file).stem().string();
    if (!title.empty())
        title[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(title[0])));
    return title;
}

void IndoorScene::Initialize()
{
    SetCamera(new ZNCamera());
    ZNDirectionalLight* light = Platform::CreateDirectionalLight();
    SetDirectionalLight(light);
    SetSkyboxTexture(GetResourcePath() / L"Textures" / L"studio_grey.jpg");

    ReadLooks();
    SetLamps(16);
    SetComparable(false);
    SetViews({ View::Walk, View::Free });
    LoadWorldFile();
    if (simulation)
        simulation->Play();
}

void IndoorScene::ReadLooks()
{
    const auto path = (GetResourcePath() / L"Worlds" / worldFile).replace_extension(".looks.json");
    try
    {
        std::ifstream file(path);
        if (!file)
            throw std::runtime_error("cannot be read");
        const json root = json::parse(file);

        // What light comes from all around, and what shows in smooth things: a panorama next to the world file.
        const std::string around = root.value("surroundings", std::string());
        SetEnvCubemapTexture(around.empty() ? GetResourcePath() / L"Textures" / L"studio_grey.jpg" : path.parent_path() / std::filesystem::path(around).filename());

        if (const auto sun = root.find("sun"); sun != root.end())
        {
            ZNDirectionalLight* light = GetDirectionalLight();
            light->SetDirection(VectorOf(sun->at("direction")));
            light->SetColor(VectorOf(sun->at("color")));
            sunlight = sun->at("strength").get<float>();
            light->SetIntensity(sunlight);
            ambient = sun->at("ambient").get<float>();
        }
        SetSoftCorners(root.value("soft_corners", 0.0f));
        if (const auto area = root.find("shadows"); area != root.end())
            SetShadowArea(VectorOf(area->at("middle")), area->at("size").get<float>(), 80.0f);
        if (const auto view = root.find("view"); view != root.end())
        {
            GetCamera()->SetPosition(VectorOf(view->at("from")));
            GetCamera()->SetTarget(VectorOf(view->at("to")));
            GetCamera()->SetMoveSpeed(5.0f);
            SetWalkingYaw(view->at("yaw").get<float>());
        }
        for (const auto& [name, look] : root.at("looks").items())
        {
            if (const auto picture = look.find("picture"); picture != look.end())
            {
                AddPictureLook(name.c_str(), path.parent_path() / std::filesystem::path(picture->get<std::string>()).filename(),
                               look.value("roughness", 0.6f), look.value("glow", 0.0f));
                continue;
            }
            const ZNVector3 c = VectorOf(look.at("color"));
            if (look.contains("alpha"))
                AddVolumeLook(name.c_str(), ZNVector4(c.x, c.y, c.z, look["alpha"].get<float>()));
            else if (look.contains("shine"))
                AddLampLook(name.c_str(), ZNVector4(c.x, c.y, c.z, 1.0f), VectorOf(look["shine"]), look.value("spill", 0.0f),
                            look.value("reach", 5.0f), look.value("shadows", false));
            else
                AddLook(name.c_str(), ZNVector4(c.x, c.y, c.z, 1.0f), look.value("roughness", 0.6f), look.value("metallic", 0.0f),
                        PatternOf(look.value("pattern", std::string("plain"))));
        }
    }
    catch (const std::exception& error)
    {
        looksError = path.filename().string() + ": " + error.what();
        ZNLOG_ERROR(LogChannel::Scene, "%s", looksError.c_str());
    }
}

void IndoorScene::AddRules(ZNSim::Simulation& sim)
{
    sim.AddRule(std::make_unique<ZNSim::DriveRule>());
    sim.AddRule(std::make_unique<ZNSim::CircuitRule>());
    sim.AddRule(std::make_unique<ZNSim::WalkRule>());
    sim.AddRule(std::make_unique<ZNSim::PhysicsRule>());
    sim.AddRule(std::make_unique<ZNSim::ReturnFallenRule>(-5.0f));
}

void IndoorScene::Update(float deltaTime)
{
    if (simulation)
    {
        OpenDoors();
        // Most of what comes from all around is light of the lamps, thrown back by walls and floor.
        GetDirectionalLight()->SetAmbientIntensity(ambient * (simulation->GetWorld().IsControlOn(kLightsOff) ? kDark : 1.0f));
    }
    WorldScene::Update(deltaTime);
}

// A door is what moves with a control named "door_...". Other things may move with it, such as its handle.
void IndoorScene::OpenDoors()
{
    const ZNSim::World& world = simulation->GetWorld();
    const std::vector<ZNSim::Object>& objects = world.GetObjects();
    const auto person = std::find_if(objects.begin(), objects.end(), [](const ZNSim::Object& object) { return object.walk.has_value(); });
    if (person == objects.end())
        return;
    for (const ZNSim::ObjectDesc& door : simulation->GetInitial().objects)
    {
        if (!door.drive || door.name != door.drive->control || !door.name.starts_with("door_"))
            continue;
        const ZNVector3 away = door.pose.position - person->pose.position;   // of the closed door
        const float distance = std::sqrt(away.x * away.x + away.z * away.z);
        const bool open = world.IsControlOn(door.name);
        if (open ? distance > kDoorCloses : distance < kDoorOpens)
            SetControl(door.name, !open);
    }
}

void IndoorScene::ShowCeiling(bool shown)
{
    ceiling = shown;
    SetGroupShown(kCeiling, shown);
    SetGroupShown(kCutWalls, !shown);
    // Made for what comes in through windows, too much for rooms without a ceiling.
    GetDirectionalLight()->SetIntensity(shown ? sunlight : kOpenRoof * sunlight);
}

// From above there is nothing to see with it.
void IndoorScene::OnView(View view)
{
    ShowCeiling(view == View::Walk);
}

void IndoorScene::ToggleLights()
{
    SetControl(kLightsOff, !simulation->GetWorld().IsControlOn(kLightsOff));
}

void IndoorScene::OnKeyboardEvent(const KeyboardEvent& event)
{
    if (simulation && event.state == KEY_STATE::DOWN && event.type == KEY_TYPE::KEY_L)
        ToggleLights();
    else
        WorldScene::OnKeyboardEvent(event);
}

bool IndoorScene::RenderPanelControls(ZNSim::Simulation& sim)
{
    if (!looksError.empty())
        ImGui::TextWrapped("%s", looksError.c_str());
    bool lights = !sim.GetWorld().IsControlOn(kLightsOff);
    if (UILayout::Checkbox("Lights (L)", &lights))
        ToggleLights();
    if (UILayout::Checkbox("Ceiling", &ceiling))
        ShowCeiling(ceiling);
    RenderWalkHelp();
    return false;
}
