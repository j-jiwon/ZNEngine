#include "StyleDoorScene.h"
#include "TestApp/UI/UILayout.h"
#include "ZNFramework/Simulation/Rules/PhysicsRule.h"
#include "ZNFramework/Simulation/Rules/ReturnFallenRule.h"
#include "ZNFramework/Simulation/Rules/WalkRule.h"
#include <imgui.h>
#include <algorithm>
#include <cmath>
#include <string_view>

using namespace ZNFramework;

namespace
{
    constexpr float kDistance = 3.6f;    // of the camera from the person, m
    constexpr float kShoulder = 0.45f, kHigher = 0.35f;   // it looks over the shoulder: straight ahead leads through the door
    constexpr float kFrame = 0.28f;      // the camera stays this far from the edge of an opening, m
    constexpr float kAboveGround = 0.3f;
    constexpr float kDegrees = 57.2957795f;
}

StyleDoorScene::StyleDoorScene()
    : WorldScene("doors.json")
{
}

void StyleDoorScene::Initialize()
{
    ZNCamera* cam = new ZNCamera();
    cam->SetPosition(ZNVector3(2.5f, 1.6f, -5.0f));
    cam->SetRotation(-3.0f, 0.0f);
    cam->SetMoveSpeed(4.0f);
    SetCamera(cam);

    ZNDirectionalLight* light = Platform::CreateDirectionalLight();
    light->SetDirection(ZNVector3(-0.55f, -0.75f, 0.42f));
    light->SetIntensity(3.0f);
    light->SetColor(ZNVector3(1.0f, 0.97f, 0.92f));
    light->SetAmbientIntensity(0.55f);
    SetDirectionalLight(light);

    SetEnvCubemapTexture(GetResourcePath() / L"Textures" / L"studio_grey.jpg");
    SetSkyboxTexture(GetResourcePath() / L"Textures" / L"studio_grey.jpg");

    AddLook("ground", ZNVector4(0.42f, 0.42f, 0.43f, 1.0f), 0.75f, 0.0f, SurfacePattern::Concrete);
    AddLook("oak",    ZNVector4(0.50f, 0.31f, 0.16f, 1.0f), 0.55f, 0.0f, SurfacePattern::Wood);
    AddLook("red",    ZNVector4(0.55f, 0.06f, 0.05f, 1.0f), 0.40f);
    AddLook("teal",   ZNVector4(0.03f, 0.30f, 0.32f, 1.0f), 0.40f);
    AddLook("yellow", ZNVector4(0.75f, 0.45f, 0.04f, 1.0f), 0.40f);

    // The figure keeps its materials for as long as the scene is there.
    const auto look = [this](ZNVector4 color, float roughness, SurfacePattern pattern = SurfacePattern::Plain) { return CreateMaterial(color, roughness, pattern); };
    figure.Build(*this, { look(ZNVector4(0.86f, 0.31f, 0.025f, 1.0f), 0.75f), look(ZNVector4(0.014f, 0.011f, 0.011f, 1.0f), 0.70f),
                          look(ZNVector4(0.86f, 0.80f, 0.70f, 1.0f), 0.75f), look(ZNVector4(0.012f, 0.018f, 0.045f, 1.0f), 0.42f),
                          look(ZNVector4(0.90f, 0.55f, 0.08f, 1.0f), 0.25f, SurfacePattern::Plain), look(ZNVector4(0.70f, 0.85f, 0.05f, 1.0f), 0.12f),
                          look(ZNVector4(0.55f, 0.13f, 0.13f, 1.0f), 0.40f), look(ZNVector4(0.60f, 0.010f, 0.016f, 1.0f), 0.80f, SurfacePattern::Fabric) });

    glow = Platform::CreatePointLight();
    glow->SetIntensity(0.0f);
    glow->SetRadius(6.0f);
    AddPointLight(glow);
    AddSound("weather", Sounds::Kind::Rain, 1.0f);   // no object looks like that

    SetComparable(false);
    SetViews({ View::Follow, View::Walk, View::Free }, "person", kDistance);
    LoadWorldFile();
    if (simulation)
        simulation->Play();
}

void StyleDoorScene::AddRules(ZNSim::Simulation& sim)
{
    sim.AddRule(std::make_unique<ZNSim::WalkRule>());
    sim.AddRule(std::make_unique<ZNSim::PhysicsRule>());
    sim.AddRule(std::make_unique<ZNSim::ReturnFallenRule>(-10.0f));
}

// The opening of a door is below its top and between its sides.
void StyleDoorScene::FindDoors()
{
    style.doors.clear();
    constexpr DrawingStyle kStyles[] = { DrawingStyle::Real, DrawingStyle::Comic, DrawingStyle::Real, DrawingStyle::Sketch };
    for (const ZNSim::Object& object : simulation->GetWorld().GetObjects())
    {
        if (!std::string_view(object.name).starts_with("door_") || !std::string_view(object.name).ends_with("_top"))
            continue;
        const size_t index = style.doors.size();
        StyleDoor& door = style.doors.emplace_back();
        door.before = kStyles[index % std::size(kStyles)];
        door.beyond = kStyles[(index + 1) % std::size(kStyles)];
        door.across = object.pose.rotation.Rotate(ZNVector3(1.0f, 0.0f, 0.0f));
        door.halfWidth = object.shape.halfExtents.x;
        door.halfHeight = 0.5f * (object.pose.position.y - object.shape.halfExtents.y);
        door.middle = ZNVector3(object.pose.position.x, door.halfHeight, object.pose.position.z);
    }
}

void StyleDoorScene::Update(float deltaTime)
{
    WorldScene::Update(deltaTime);
    ZNCamera* cam = GetCamera();
    const ZNSim::Object* object = simulation ? simulation->GetWorld().Find("person") : nullptr;
    if (!cam || !object || !object->walk)
        return;

    FindDoors();
    const ZNVector3 now = simulation->GetBlendedPose(*object).position;
    if (simulation->GetTime() < time)   // back to the start
    {
        personStyle = DrawingStyle::Real;
        entered = -1;
        above.Reset();
        person = now;
        eye = cam->GetPosition();
        style.camera = DrawingStyle::Real;
    }
    time = simulation->GetTime();
    for (size_t i = 0; i < style.doors.size(); ++i)
        if (style.doors[i].Reaches(person, now) >= 0.0f)
            entered = static_cast<int>(i);
    personStyle = style.After(personStyle, person, now);
    person = now;

    const View seen = GetView();
    if (seen == View::Follow)
        KeepBehind(now);
    else
        entered = -1;
    // The camera changes where it goes through a door itself. With the person, and no door between them, it is
    // where they are, however it got there.
    const ZNVector3 at = cam->GetPosition();
    style.camera = style.After(style.camera, eye, at);
    if (seen != View::Free && std::none_of(style.doors.begin(), style.doors.end(), [&](const StyleDoor& door) { return door.Reaches(now, at) >= 0.0f; }))
        style.camera = personStyle;
    eye = at;
    ZNGraphicsContext::GetInstance().SetStyleDoors(style);

    figure.SetVisible(seen != View::Walk);
    figure.Update(now - ZNVector3(0.0f, object->shape.halfLength, 0.0f), object->velocity, object->walk->onGround,
                  simulation->IsPlaying() ? deltaTime * static_cast<float>(simulation->GetSpeed()) : 0.0f,
                  !fewPoses || personStyle == DrawingStyle::Real ? 0.0f : personStyle == DrawingStyle::Comic ? 12.0f : 8.0f);

    ShowWeather(*object, now - ZNVector3(0.0f, object->shape.halfLength, 0.0f), deltaTime);

    DrawingMarks around;
    if (marks)
    {
        const float speed = std::sqrt(object->velocity.x * object->velocity.x + object->velocity.z * object->velocity.z);
        around.feet = now - ZNVector3(0.0f, object->shape.halfLength, 0.0f);
        if (speed > 0.1f)
            around.way = ZNVector3(object->velocity.x / speed, 0.0f, object->velocity.z / speed);
        around.rush = simulation->IsPlaying() || speed > 0.1f ? std::clamp((figure.GetPace() - 1.35f) / 0.65f, 0.0f, 1.0f) : 0.0f;
        around.words = figure.GetWords();
        around.words.insert(around.words.end(), above.GetWords().begin(), above.GetWords().end());
        if (seen != View::Walk)
            around.echoes = figure.GetEchoes();
    }
    ZNGraphicsContext::GetInstance().SetDrawingMarks(around);

    // Shadows only where the person is, in steps so that their edges do not crawl.
    SetShadowArea(ZNVector3(std::round(now.x / 2.0f) * 2.0f, 0.0f, std::round(now.z / 2.0f) * 2.0f + 4.0f), 14.0f, 60.0f);
}

void StyleDoorScene::ShowWeather(const ZNSim::Object& object, const ZNVector3& feet, float seconds)
{
    const bool plays = simulation->IsPlaying();
    above.Update(feet, object.velocity, GetCamera()->GetRight(), plays ? seconds * static_cast<float>(simulation->GetSpeed()) : 0.0f);
    const LittleWeather& weather = above.Get();
    ZNGraphicsContext::GetInstance().SetLittleWeather(weather);

    const bool strikes = weather.flash > 0.0f;
    glow->SetPosition(weather.cloud);
    glow->SetColor(strikes ? ZNVector3(0.75f, 0.80f, 1.0f) : ZNVector3(1.0f, 0.78f, 0.42f));
    glow->SetIntensity(strikes ? 10.0f * weather.flash : 5.0f * weather.sun);
    glow->SetCastShadow(strikes || weather.sun > 0.0f);

    if (above.HasStruck())
        PlaySound(Sounds::Kind::Thunder, 1.0f, weather.strike);
    // Each piece fades in while the one before it fades out.
    untilRain -= seconds;
    if (plays && untilRain <= 0.0f && weather.rain > 0.2f)
    {
        PlaySound(Sounds::Kind::Rain, 0.35f * weather.rain, weather.cloud);
        untilRain = 0.5f * Sounds::kRainLasts;
    }
}

// The camera goes through the same door as the person, and until then sees them through its opening.
void StyleDoorScene::KeepBehind(const ZNVector3& now)
{
    ZNCamera& cam = *GetCamera();
    ZNVector3 at = cam.GetPosition() + cam.GetRight() * kShoulder + ZNVector3(0.0f, kHigher, 0.0f);
    if (entered >= 0 && entered < static_cast<int>(style.doors.size()))
    {
        const StyleDoor& door = style.doors[entered];
        const float mine = door.Side(now), its = door.Side(at);
        if ((mine < 0.0f) == (its < 0.0f))
            entered = -1;
        else
        {
            const float part = mine / (mine - its);   // of the way to the camera that is in front of the door
            const ZNVector3 way = at - now, through = now + way * part - door.middle;
            const float sideways = ZNVector3::Dot(through, door.across);
            const float widest = door.halfWidth - kFrame, highest = door.halfHeight - kFrame;
            const ZNVector3 allowed = way + (door.across * (std::clamp(sideways, -widest, widest) - sideways)
                                             + ZNVector3(0.0f, std::clamp(through.y, -highest, highest) - through.y, 0.0f)) * (1.0f / (std::max)(part, 0.01f));
            // Turns by as much as it moved around the person, who so stays at the same place in the picture.
            const auto around = [](const ZNVector3& v) { return std::atan2(v.x, v.z); };
            const auto above = [](const ZNVector3& v) { return std::atan2(v.y, std::sqrt(v.x * v.x + v.z * v.z)); };
            const float turn = std::remainder(around(allowed) - around(way), 6.2831853f), tilt = above(way) - above(allowed);
            if (std::fabs(turn) + std::fabs(tilt) > 1e-4f)
                cam.SetRotation((cam.GetPitch() + tilt) * kDegrees, (cam.GetYaw() + turn) * kDegrees);
            at = now + allowed;
        }
    }
    at.y = (std::max)(at.y, kAboveGround);
    cam.SetPosition(at);
}

void StyleDoorScene::OnKeyboardEvent(const KeyboardEvent& event)
{
    if (event.state != KEY_STATE::DOWN || event.type != KEY_TYPE::KEY_T)
        return WorldScene::OnKeyboardEvent(event);
    above.on = !above.on;
}

void StyleDoorScene::RenderBarExtras()
{
    ImGui::SameLine();
    if (UILayout::Toggle("Weather", above.on))
        above.on = !above.on;
    ImGui::SetItemTooltip("T");
}

bool StyleDoorScene::RenderPanelControls(ZNSim::Simulation& sim)
{
    UILayout::Value("Here", "%s", personStyle == DrawingStyle::Real ? "as it is" : personStyle == DrawingStyle::Comic ? "comic" : "sketch");
    UILayout::Checkbox("Fewer poses when drawn", &fewPoses);
    ImGui::SetItemTooltip("12 a second in the comic, 8 in the sketch, as in a film made by hand");
    UILayout::Checkbox("Drawn effects", &marks);
    ImGui::SetItemTooltip("The sounds of the feet, and in the comic also echoes and speed lines");
    UILayout::Section("Weather");
    UILayout::Checkbox("Above the tiger", &above.on);
    int kind = static_cast<int>(above.kind);
    if (UILayout::Choose("kind", { "Rain", "Snow", "Thunder", "Sun" }, kind))
    {
        above.kind = static_cast<CloudAbove::Kind>(kind);
        above.on = true;
    }
    RenderWalkHelp();
    return false;
}
