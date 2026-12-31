#include "WorldScene.h"
#include "Flight.h"
#include "SceneManager.h"
#include "TestApp/UI/SceneDebugUI.h"
#include "TestApp/UI/UILayout.h"
#include "ZNFramework/Simulation/ShapeMath.h"
#include "ZNFramework/Simulation/WorldFile.h"
#include <imgui.h>
#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstdlib>

using namespace ZNFramework;

WorldScene::WorldScene(std::string worldFile)
    : worldFile(std::move(worldFile)), view(*this)
{
    shader.reset(new ZNShader());
    shader->Load(GetResourcePath() / L"Shaders" / L"deferred_lighting.hlsli");
    const auto loadSeeThrough = [](const wchar_t* file) {
        ZNShader* loaded = new ZNShader();
        loaded->Load(GetResourcePath() / L"Shaders" / file);
        loaded->TargetSceneColor();
        loaded->EnableAlphaBlend();
        loaded->DisableDepthWrite();
        return loaded;
    };
    volumeShader.reset(loadSeeThrough(L"volume.hlsli"));
    waterShader.reset(new ZNShader());
    waterShader->Load(GetResourcePath() / L"Shaders" / L"water.hlsli");
    waterShader->TargetSceneColor();
    waterShader->ReadScene();
    view.SetFilter([this](const ZNSim::Object& object) { return !hiddenLooks.count(object.look) && !hiddenGroups.count(object.group); });
}

WorldScene::~WorldScene() = default;

ZNMaterial* WorldScene::CreateMaterial(ZNVector4 color, float roughness, SurfacePattern pattern)
{
    materials.emplace_back(ZNMaterialFactory::CreatePBR(shader.get(), color, 0.0f, roughness));
    MaterialParams params = materials.back()->GetParams();
    params.SetSurface(pattern);
    materials.back()->SetParams(params);
    return materials.back().get();
}

void WorldScene::AddLook(const char* look, ZNVector4 color, float roughness, float metallic, SurfacePattern pattern)
{
    materials.emplace_back(ZNMaterialFactory::CreatePBR(shader.get(), color, metallic, roughness));
    MaterialParams params = materials.back()->GetParams();
    params.SetSurface(pattern);
    materials.back()->SetParams(params);
    view.SetLook(look, materials.back().get());
    lookMaterials[look].solid = materials.back().get();
}

void WorldScene::SetShine(const char* look, ZNVector3 color)
{
    ZNMaterial* material = lookMaterials[look].solid;
    MaterialParams params = material->GetParams();
    params.emissiveColor = ZNVector4(color.x, color.y, color.z, 1.0f);
    material->SetParams(params);
}

void WorldScene::SetShowing(const char* look, Showing showing)
{
    wantsRebuild = true;
    if (showing == Showing::Hidden)
    {
        hiddenLooks.insert(look);
        return;
    }
    hiddenLooks.erase(look);
    LookMaterials& own = lookMaterials[look];
    if (own.volume)
    {
        view.SetLook(look, own.volume, true);
        return;
    }
    if (showing == Showing::SeeThrough && !own.seeThrough)
    {
        ZNVector4 color = own.solid->GetParams().albedoColor;
        color.w = seeThroughOpacity;
        materials.emplace_back(ZNMaterialFactory::CreatePBR(volumeShader.get(), color));
        own.seeThrough = materials.back().get();
        SetSeeThroughLight(seeThroughLight);
    }
    view.SetLook(look, showing == Showing::Solid ? own.solid : own.seeThrough, showing == Showing::SeeThrough);
}

void WorldScene::SetSeeThroughOpacity(float opacity)
{
    seeThroughOpacity = opacity;
    for (auto& [look, own] : lookMaterials)
        if (own.seeThrough)
        {
            MaterialParams params = own.seeThrough->GetParams();
            params.albedoColor.w = opacity;
            own.seeThrough->SetParams(params);
        }
}

void WorldScene::SetSeeThroughLight(float light)
{
    seeThroughLight = light;
    for (auto& [look, own] : lookMaterials)
        for (ZNMaterial* material : { own.seeThrough, own.volume })
            if (material)
            {
                MaterialParams params = material->GetParams();
                params.ao = light;
                material->SetParams(params);
            }
}

void WorldScene::SetGroupShown(const std::string& group, bool shown)
{
    wantsRebuild = true;
    if (shown)
        hiddenGroups.erase(group);
    else
        hiddenGroups.insert(group);
}

void WorldScene::RebuildViews()
{
    if (!simulation)
        return;
    if (IsActiveScene())
        SceneDebugUI::Get().ClearSelection();   // the objects it may point to go away
    if (secondView)
        secondView->Clear();
    view.Build(simulation->GetWorld());
    if (secondView)
    {
        secondView->CopyLooks(view);
        secondView->Build(second->GetWorld());
    }
}

void WorldScene::AddVolumeLook(const char* look, ZNVector4 color)
{
    materials.emplace_back(ZNMaterialFactory::CreatePBR(volumeShader.get(), color));
    view.SetLook(look, materials.back().get(), true);
    lookMaterials[look].volume = materials.back().get();
}

void WorldScene::AddWaterLook(const char* look, ZNVector4 color, float ripples)
{
    materials.emplace_back(ZNMaterialFactory::CreatePBR(waterShader.get(), color, 0.0f, ripples));
    view.SetLook(look, materials.back().get());
    waterColors[look] = color;
}

ZNMaterial* WorldScene::CreateLedMaterial(ZNVector4 off)
{
    if (!ledTexture)
    {
        MaterialData lens;
        lens.texturePaths[static_cast<size_t>(TextureType::Emissive)] = (GetResourcePath() / L"Textures" / L"led.png").wstring();
        materials.emplace_back(ZNMaterialFactory::CreatePBRFromData(shader.get(), lens));
        ledTexture = materials.back().get();
    }
    materials.emplace_back(ZNMaterialFactory::CreatePBR(shader.get(), off, 0.0f, 0.5f));
    materials.back()->CopyTexturesFrom(ledTexture);
    return materials.back().get();
}

void WorldScene::AddLedLook(const char* look, ZNVector4 off, const TouchGlow& glow)
{
    view.SetLook(look, CreateLedMaterial(off));
    view.SetGlow(look, glow);
}

void WorldScene::AddLeds(const char* look, ZNVector4 off, const TouchGlow& glow)
{
    view.SetGlow(look, glow, CreateLedMaterial(off));
}

// All of it shines, once it is given an emissive color.
ZNMaterial* WorldScene::CreateShiningMaterial(ZNVector4 off)
{
    materials.emplace_back(ZNMaterialFactory::CreatePBR(shader.get(), off, 0.0f, 0.5f));
    ZNTexture* everywhere = Platform::CreateTexture();
    everywhere->InitSolidColor(255, 255, 255, 255);
    materials.back()->SetTexture(TextureType::Emissive, everywhere);
    return materials.back().get();
}

namespace
{
    // Blue, green, yellow, and red from where it is too much.
    TouchGlow WireGlow()
    {
        TouchGlow glow;
        glow.byPower = true;
        glow.shades = { { 0.0f,   ZNVector3(0.0f, 0.0f, 0.0f) },   { 0.01f, ZNVector3(0.03f, 0.22f, 0.90f) },
                        { 0.30f,  ZNVector3(0.04f, 0.75f, 0.35f) }, { 0.80f, ZNVector3(1.20f, 0.85f, 0.06f) },
                        { 1.05f,  ZNVector3(1.70f, 0.42f, 0.04f) }, { 1.25f, ZNVector3(2.60f, 0.06f, 0.03f) } };
        return glow;
    }
}

void WorldScene::AddWireLook(const char* look, ZNVector4 off, bool shadow)
{
    lookMaterials[look].solid = CreateShiningMaterial(off);
    view.SetLook(look, lookMaterials[look].solid);
    TouchGlow glow = WireGlow();
    glow.shadow = shadow;
    view.SetGlow(look, glow);
}

void WorldScene::AddLampLook(const char* look, ZNVector4 off, ZNVector3 color, float spill, float reach, bool shadows)
{
    lookMaterials[look].solid = CreateShiningMaterial(off);
    view.SetLook(look, lookMaterials[look].solid);

    TouchGlow glow;
    glow.color = color;
    glow.spill = spill;
    glow.spillReach = reach;
    glow.byPower = true;
    glow.lampShadows = shadows;
    view.SetGlow(look, glow);
}

namespace
{
    constexpr float kColdest = 12.0f, kHottest = 50.0f;   // Celsius
    constexpr int   kWarmthShades = 20;
}

void WorldScene::AddWaterBeads(const char* look, ZNVector4 color, ZNVector3 shine)
{
    ZNMaterial* material = CreateShiningMaterial(color);
    MaterialParams params = material->GetParams();
    params.emissiveColor = ZNVector4(shine.x, shine.y, shine.z, 1.0f);
    material->SetParams(params);
    view.SetBeads(look, { material });
}

// Cold as from the street, up to as hot as from a boiler. Brighter than 1: it glows.
ZNVector3 WorldScene::WarmthColor(float degrees)
{
    static const std::pair<float, ZNVector3> kShades[] = {
        { kColdest, ZNVector3(0.05f, 0.55f, 2.4f) }, { 22.0f, ZNVector3(0.05f, 1.5f, 1.2f) },
        { 35.0f, ZNVector3(1.9f, 1.4f, 0.08f) }, { kHottest, ZNVector3(2.5f, 0.22f, 0.04f) } };
    for (size_t i = 1; i < std::size(kShades); ++i)
        if (const auto& [high, color] = kShades[i]; degrees < high || i + 1 == std::size(kShades))
        {
            const auto& [low, before] = kShades[i - 1];
            return before + (color - before) * std::clamp((degrees - low) / (high - low), 0.0f, 1.0f);
        }
    return ZNVector3();
}

void WorldScene::AddWarmthBeads(std::initializer_list<const char*> looks)
{
    std::vector<ZNMaterial*> shades;
    for (int i = 0; i < kWarmthShades; ++i)
    {
        const ZNVector3 shine = WarmthColor(kColdest + (kHottest - kColdest) * i / (kWarmthShades - 1));
        ZNMaterial* material = CreateShiningMaterial(ZNVector4(0.35f * shine.x, 0.35f * shine.y, 0.35f * shine.z, 1.0f));
        MaterialParams params = material->GetParams();
        params.emissiveColor = ZNVector4(shine.x, shine.y, shine.z, 1.0f);
        material->SetParams(params);
        shades.push_back(material);
    }
    for (const char* look : looks)
        view.SetBeads(look, shades, kColdest, kHottest);
}

void WorldScene::AddFixtureWater(ZNVector4 color)
{
    materials.emplace_back(ZNMaterialFactory::CreatePBR(waterShader.get(), color, 0.0f, 0.4f));
    ZNMaterial* water = materials.back().get();
    ZNMaterial* drops = CreateShiningMaterial(ZNVector4(color.x, color.y, color.z, 1.0f));
    MaterialParams params = drops->GetParams();
    params.emissiveColor = ZNVector4(0.5f * color.x, 0.5f * color.y, 0.7f * color.z, 1.0f);   // else too dark to see
    drops->SetParams(params);
    view.SetFixtureWater(water, drops);
}

void WorldScene::AddPictureLook(const char* look, const std::filesystem::path& picture, float roughness, float glow)
{
    MaterialData data;
    data.params.roughness = roughness;
    data.params.albedoColor = ZNVector4(1.0f, 1.0f, 1.0f, 1.0f);
    data.texturePaths[static_cast<size_t>(TextureType::Albedo)] = picture.wstring();
    if (glow > 0.0f)
    {
        data.params.emissiveColor = ZNVector4(glow, glow, glow, 1.0f);
        data.texturePaths[static_cast<size_t>(TextureType::Emissive)] = picture.wstring();
    }
    materials.emplace_back(ZNMaterialFactory::CreatePBRFromData(shader.get(), data));
    view.SetLook(look, materials.back().get());
    lookMaterials[look].solid = materials.back().get();
}

void WorldScene::AddBallLook(const char* look)
{
    AddPictureLook(look, GetResourcePath() / L"Textures" / L"ball_stripes.png", 0.35f);
}

void WorldScene::LoadWorldFile()
{
    ZNSim::WorldDesc desc;
    if (!ZNSim::LoadWorld(GetResourcePath() / L"Worlds" / worldFile, desc, loadError))
    {
        // Keep whatever was running, so a typo in the file does not lose the current world.
        ZNLOG_ERROR(LogChannel::Scene, "%s: %s", worldFile.c_str(), loadError.c_str());
        return;
    }

    const bool comparing = second != nullptr;
    Start(desc, comparing ? &desc : nullptr);
}

// From the beginning, with one world or two.
void WorldScene::Start(ZNSim::WorldDesc desc, const ZNSim::WorldDesc* other)
{
    const bool   playing = simulation && simulation->IsPlaying();
    const double speed   = simulation ? simulation->GetSpeed() : 1.0;
    const auto create = [&](ZNSim::WorldDesc from, int index) {
        auto created = std::make_unique<ZNSim::Simulation>(std::move(from));
        AddRules(*created);
        records[index] = nullptr;
        hits[index] = nullptr;
        if (!hitSounds.empty())
        {
            auto rule = std::make_unique<ZNSim::HitRule>();
            hits[index] = rule.get();
            created->AddRule(std::move(rule));
        }
        if (other)
        {
            auto record = std::make_unique<ZNSim::RecordRule>();
            records[index] = record.get();
            created->AddRule(std::move(record));
        }
        created->SetSpeed(speed);
        if (!playing)
            created->Pause();   // starts paused: the scene is loaded long before it is shown
        return created;
    };
    if (IsActiveScene())
        SceneDebugUI::Get().ClearSelection();   // the objects it may point to go away

    secondView.reset();
    second.reset();
    hits[1] = nullptr;
    if (other)
        second = create(*other, 1);
    simulation = create(std::move(desc), 0);
    view.SetSpillLights(other ? lamps / 2 : lamps);
    if (wantsRebuild)
        view.Clear();   // the next Update() builds it. A large building takes seconds, so not twice
    else
        view.Build(simulation->GetWorld());
    if (second)
    {
        secondView = std::make_unique<ZNWorldView>(*this);
        secondView->CopyLooks(view);
        secondView->SetOffset(offset);
        secondView->SetSpillLights(lamps / 2);
        secondView->Build(second->GetWorld());
    }
}

void WorldScene::SetComparing(bool on)
{
    if (!simulation || on == (second != nullptr))
        return;
    const ZNSim::WorldDesc desc = simulation->GetInitial();
    const auto controls = SwitchesOn();
    Start(desc, on ? &desc : nullptr);
    for (const std::string& control : controls)
        SetControl(control, true);
    const ZNVector3 move = cameraMove * (on ? 1.0f : -1.0f);
    if (shownView != View::Free)
        freePosition += move;
    else if (ZNCamera* cam = GetCamera())
        cam->SetPosition(cam->GetPosition() + move);
    SetShadowArea(shadowMiddle, shadowSize, shadowFar);
}

void WorldScene::SetComparison(ZNVector3 newOffset, ZNVector3 newCameraMove, const char* first, const char* other)
{
    offset = newOffset;
    cameraMove = newCameraMove;
    names[0] = first;
    names[1] = other;
}

void WorldScene::SetShadowArea(ZNVector3 middle, float size, float farPlane)
{
    shadowMiddle = middle;
    shadowSize = size;
    shadowFar = farPlane;
    if (ZNDirectionalLight* light = GetDirectionalLight())
    {
        light->SetShadowFocusPoint(second ? middle + offset * 0.5f : middle);
        light->SetShadowBounds(second ? size + 0.5f * offset.Length() : size, 0.1f, farPlane);
    }
}

void WorldScene::SetControl(const std::string& control, bool on)
{
    for (ZNSim::Simulation* world : { simulation.get(), second.get() })
        if (world)
            world->GetWorld().SetControl(control, on);
}

void WorldScene::ResetAll()
{
    simulation->Reset();
    if (second)
        second->Reset();
}

// What people switched on. A breaker that let go is a result, so it starts closed again. A flush is over soon.
std::vector<std::string> WorldScene::SwitchesOn() const
{
    const ZNSim::World& world = simulation->GetWorld();
    std::vector<std::string> on(world.GetControlsOn().begin(), world.GetControlsOn().end());
    for (const ZNSim::CircuitPart& part : world.GetCircuit())
        if (part.type == ZNSim::CircuitPart::Type::Breaker)
            std::erase(on, part.control);
    for (const ZNSim::PipePart& part : world.GetPlumbing())
        if (part.type == ZNSim::PipePart::Type::Cistern)
            std::erase(on, part.control);
    for (const ZNSim::Elevator& elevator : world.GetElevators())   // it answers calls by itself
    {
        std::erase(on, elevator.pump);
        for (size_t stop = 0; stop < elevator.stops.size(); ++stop)
            std::erase(on, elevator.CallOf(static_cast<int>(stop)));
    }
    return on;
}

// After a condition changed: from the beginning, but what was switched on stays on.
void WorldScene::RestartKeepingControls()
{
    const auto controls = SwitchesOn();
    ResetAll();
    for (const std::string& control : controls)
        SetControl(control, true);
}

void WorldScene::StepAll()
{
    for (ZNSim::Simulation* world : { simulation.get(), second.get() })
        if (world)
        {
            world->Pause();
            world->Step();
        }
}

void WorldScene::TogglePlay()
{
    const bool play = !simulation->IsPlaying();
    for (ZNSim::Simulation* world : { simulation.get(), second.get() })
        if (world)
            play ? world->Play() : world->Pause();
}

void WorldScene::Update(float deltaTime)
{
    if (wantsReload)
        LoadWorldFile();
    if (wantsCompare)
        SetComparing(!second);
    if (wantsRebuild)
        RebuildViews();
    wantsReload = wantsCompare = wantsRebuild = false;

    Walk();
    if (simulation)
    {
        simulation->Advance(deltaTime);
        view.Sync(*simulation);
    }
    if (second)
    {
        second->Advance(deltaTime);   // the same number of steps, as both have the same clock
        secondView->Sync(*second);
    }
    UpdateView(deltaTime);
    ShowWater();
    if (sounds)
        sounds->SetUnderWater(ZNGraphicsContext::GetInstance().GetUnderWater().density > 0.0f, deltaTime);
    PlayHits();
    ZNScene::Update(deltaTime);
}

namespace
{
    constexpr float kDegrees = 57.2957795f;

    // The part of the way to go in this frame, to be there in about 1 / perSecond.
    float Ease(float perSecond, float seconds) { return 1.0f - std::exp(-perSecond * seconds); }

    ZNSim::Object* FindPerson(ZNSim::World& world)
    {
        for (ZNSim::Object& object : world.GetObjects())
            if (object.walk)
                return &object;
        return nullptr;
    }
}

bool WorldScene::IsHeld(KEY_TYPE key)
{
    const ZNWindow* window = ZNWindowContext::GetInstance().GetWindow();
    return window && !ImGui::GetIO().WantTextInput && window->IsKeyDown(static_cast<int>(key));
}

void WorldScene::SetViews(std::vector<View> newViews, std::string object, float distance)
{
    views = std::move(newViews);
    viewed = std::move(object);
    viewDistance = distance;
    ShowView(views.front());
}

void WorldScene::ShowView(View view)
{
    ZNCamera* cam = GetCamera();
    if (!cam || view == shownView)
        return;
    if (shownView == View::Free)
    {
        freePosition = cam->GetPosition();
        freePitch = cam->GetPitch() * kDegrees;
        freeYaw = cam->GetYaw() * kDegrees;
    }
    if (shownView == View::Walk)
    {
        walkPitch = cam->GetPitch() * kDegrees;
        walkYaw = cam->GetYaw() * kDegrees;
    }
    const bool changesHeight = flies && simulation && (view == View::Walk || shownView == View::Walk);
    const ZNVector3 eye = cam->GetPosition();
    const float pitch = cam->GetPitch() * kDegrees, yaw = cam->GetYaw() * kDegrees, field = cam->GetFieldOfView() * kDegrees;
    shownView = view;
    viewStarts = true;
    heading = 0.0f;
    cam->SetFieldOfView((view == View::Ride ? 75.0f : view == View::Walk ? 65.0f : 45.0f) / kDegrees);
    if (view == View::Free || view == View::Follow)   // Follow starts with what the free camera looked like
        cam->SetRotation(freePitch, freeYaw);
    if (view == View::Free)
        cam->SetPosition(freePosition);
    if (view == View::Walk)
        cam->SetRotation(walkPitch, walkYaw);
    if (changesHeight)
    {
        cam->SetPosition(eye);
        cam->SetRotation(pitch, yaw);
        cam->SetFieldOfView(field / kDegrees);
        flightFrom = eye;
        fieldBefore = field;
        flown = 0.0f;
        flight = Flight::End(Flight::kRise);
        if (ZNSim::Object* person = view == View::Walk ? FindPerson(simulation->GetWorld()) : nullptr)
        {
            person->pose.position = FindLanding(simulation->GetWorld(), eye) + ZNVector3(0.0f, person->shape.halfLength + 0.01f, 0.0f);
            person->velocity = ZNVector3();
            flight = (std::min)(Flight::kDescendSeconds + Flight::kDescendPerMetre * (person->pose.position - eye).Length(), Flight::kDescendLongest);
        }
    }
    OnView(view);
}

// The keys belong to the person: seen from inside, or from behind.
bool WorldScene::IsWalking() const
{
    if (!simulation || (shownView != View::Walk && shownView != View::Follow))
        return false;
    const ZNSim::Object* person = FindPerson(simulation->GetWorld());
    return person && (shownView == View::Walk || person->name == viewed);
}

// What the keys mean for the person. In water they go where the eyes look, on land only around.
void WorldScene::Walk()
{
    if (!simulation || !FindPerson(simulation->GetWorld()))
        return;
    ZNVector3 wish;
    bool up = false, hurry = false;
    if (const ZNCamera* cam = GetCamera(); cam && IsWalking() && !IsLanding())
    {
        const auto axis = [](KEY_TYPE more, KEY_TYPE less) { return (IsHeld(more) ? 1.0f : 0.0f) - (IsHeld(less) ? 1.0f : 0.0f); };
        const bool swims = FindPerson(simulation->GetWorld())->walk->submerged > 0.6f;
        const ZNVector3 ahead = swims ? cam->GetForward() : ZNVector3(std::sin(cam->GetYaw()), 0.0f, std::cos(cam->GetYaw()));
        wish = ahead * axis(KEY_TYPE::KEY_W, KEY_TYPE::KEY_S) + cam->GetRight() * axis(KEY_TYPE::KEY_D, KEY_TYPE::KEY_A);
        if (swims)
            wish.y += axis(KEY_TYPE::KEY_E, KEY_TYPE::KEY_Q);
        up = IsHeld(KEY_TYPE::KEY_SPACE);
        hurry = IsHeld(KEY_TYPE::KEY_SHIFT);
        if (wish.LengthSq() > 0.0f || up)
            ImGui::SetWindowFocus(nullptr);   // a focused panel would take Space too
        if (wish.LengthSq() > 1.0f)
            wish = wish.Normalize();
        // When time runs fast, only the world hurries.
        wish = wish * (1.0f / (std::max)(1.0f, static_cast<float>(simulation->GetSpeed())));
    }
    for (ZNSim::Simulation* world : { simulation.get(), second.get() })
        if (ZNSim::Object* person = world ? FindPerson(world->GetWorld()) : nullptr)
        {
            person->walk->wish = wish;
            person->walk->up = up;
            person->walk->hurry = hurry;
        }
}

void WorldScene::UpdateView(float deltaTime)
{
    ZNCamera* cam = GetCamera();
    const float flownBefore = flown;
    flown = (std::min)(flown + deltaTime, flight + Flight::End(Flight::kTouch));
    const float part = flight > 0.0f ? (std::min)(flown / flight, 1.0f) : 1.0f;
    const bool changesHeight = flies && flight > 0.0f && (shownView == View::Free || shownView == View::Walk);
    if (cam && changesHeight && flownBefore < flight)
    {
        const float widens = (std::min)(flown / (std::min)(flight, 1.6f), 1.0f);
        cam->SetFieldOfView((fieldBefore + ((shownView == View::Walk ? 65.0f : 45.0f) - fieldBefore) * widens * widens * (3.0f - 2.0f * widens)) / kDegrees);
    }
    if (cam && changesHeight && shownView == View::Free && flownBefore < flight)
        // The keys move it at the same time.
        cam->SetPosition(cam->GetPosition() + ZNVector3(0.0f, Flight::At(Flight::kRise, flown) - Flight::At(Flight::kRise, flownBefore), 0.0f));
    if (!cam || !simulation || shownView == View::Free)
        return;
    const ZNSim::Object* object = shownView == View::Walk ? FindPerson(simulation->GetWorld()) : simulation->GetWorld().Find(viewed);
    if (!object)
        return;
    const ZNVector3 position = simulation->GetBlendedPose(*object).position;
    const ZNVector3 before = seenFrom;
    if (shownView == View::Follow)
    {
        seenFrom = viewStarts ? position : before + (position - before) * Ease(8.0f, deltaTime);
        cam->SetPosition(seenFrom - cam->GetForward() * viewDistance);
    }
    else if (shownView == View::Ride)
    {
        // Turns smoothly to where it goes, the short way around. Too slow to tell: keeps looking.
        const float speed = std::sqrt(object->velocity.x * object->velocity.x + object->velocity.z * object->velocity.z);
        if (speed > 0.5f)
        {
            const float turn = std::remainder(std::atan2(object->velocity.x, object->velocity.z) - heading, 6.2831853f);
            heading += turn * Ease((std::min)(6.0f, speed), simulation->IsPlaying() ? deltaTime * (std::min)(1.0f, static_cast<float>(simulation->GetSpeed())) : 0.0f);
        }
        seenFrom = position;
        cam->SetPosition(position + ZNVector3(0.0f, 2.2f * object->shape.radius, 0.0f));
        cam->SetRotation(-10.0f, heading * kDegrees);
    }
    else
    {
        seenFrom = position + ZNVector3(0.0f, 0.88f * object->shape.halfLength, 0.0f);
        // Steps are no jolts. Falling and floating are followed as they are.
        if (!viewStarts && object->walk->onGround && std::fabs(seenFrom.y - before.y) < 0.5f)
            seenFrom.y = before.y + (seenFrom.y - before.y) * Ease(12.0f, deltaTime);
        ZNVector3 eye = seenFrom;
        if (changesHeight && part < 1.0f)
        {
            const float along = part * part * (3.0f - 2.0f * part), down = 1.0f - Flight::At(Flight::kDescend, part);
            eye = flightFrom + ZNVector3((seenFrom.x - flightFrom.x) * along, (seenFrom.y - flightFrom.y) * down, (seenFrom.z - flightFrom.z) * along);
        }
        else if (changesHeight)
            eye.y += Flight::At(Flight::kTouch, flown - flight);
        cam->SetPosition(eye);
    }
    viewStarts = false;
}

// Tells the renderer what the water needs: the time, and whether the camera is in it.
void WorldScene::ShowWater()
{
    ZNGraphicsContext& context = ZNGraphicsContext::GetInstance();
    UnderWater under;
    if (const ZNCamera* cam = GetCamera(); cam && simulation)
    {
        const ZNSim::World& world = simulation->GetWorld();
        context.SetWaterTime(static_cast<float>(std::fmod(simulation->GetTime(), 3600.0)));
        if (const ZNSim::Volume* water = ZNSim::WaterAt(world, cam->GetPosition()))
        {
            const ZNVector4 color = waterColors[water->look];
            under.color = ZNVector3(color.x, color.y, color.z);
            under.density = -std::log(1.0f - (std::min)(color.w, 0.9999f));
            under.surface = water->pose.position.y + water->shape.halfExtents.y;
        }
    }
    context.SetUnderWater(under);
}

void WorldScene::AddSound(const char* look, Sounds::Kind kind, float loud)
{
    if (!sounds)
        sounds = Sounds::Get();
    hitSounds[look] = { kind, loud };
    sounds->Prepare(kind);
}

// Quieter from further away, and from the side it is on.
bool WorldScene::Hear(Sounds::Kind kind, const ZNVector3& where, float& volume, float& pan) const
{
    const ZNCamera* cam = GetCamera();
    if (!sounds || !simulation || !cam)
        return false;
    const ZNVector3 to = where - cam->GetPosition();
    const float distance = to.Length();
    constexpr float kNear = 5.0f;
    // Little of a sound gets through the surface of water. A splash is at the surface.
    const ZNSim::World& world = simulation->GetWorld();
    const bool through = kind != Sounds::Kind::Splash &&
                         (ZNSim::WaterAt(world, where) == nullptr) != (ZNSim::WaterAt(world, cam->GetPosition()) == nullptr);
    volume *= (through ? 0.4f : 1.0f) * (std::min)(1.0f, kNear / (std::max)(distance, 0.01f));
    pan = 0.8f * ZNVector3::Dot(to, cam->GetRight()) / (std::max)(distance, 1.0f);
    return true;
}

// Lower while time is slow.
void WorldScene::PlaySound(Sounds::Kind kind, float volume, const ZNVector3& where)
{
    if (float pan; Hear(kind, where, volume, pan))
        sounds->Play(kind, volume, pan, std::clamp(static_cast<float>(simulation->GetSpeed()), 0.25f, 1.0f));
}

void WorldScene::LoopSound(Sounds::Kind kind, float volume, const ZNVector3& where, float seconds)
{
    if (float pan; Hear(kind, where, volume, pan))
        sounds->Loop(kind, volume, pan, seconds);
}

void WorldScene::Leave()
{
    if (sounds)
        sounds->StopLoops();
}

void WorldScene::PlayHits()
{
    constexpr float kQuiet = 0.04f;   // of full volume: not worth a sound
    const ZNSim::Simulation* worlds[2] = { simulation.get(), second.get() };
    for (int i = 0; i < 2; ++i)
    {
        if (!worlds[i] || !hits[i])
            continue;
        const std::vector<ZNSim::Object>& objects = worlds[i]->GetWorld().GetObjects();
        for (const ZNSim::Contact& hit : hits[i]->Take())
            for (const size_t which : { hit.a, hit.b })
            {
                const ZNSim::Object& object = objects[which];
                const auto sound = hitSounds.find(object.look);
                if (sound == hitSounds.end())
                    continue;
                // What does something when touched is heard at any speed.
                const bool acts = !object.solid || object.kick || object.portal;
                const float volume = (std::max)(acts ? 0.5f : 0.0f, hit.speed / sound->second.loud);
                if (volume > kQuiet)
                    PlaySound(sound->second.kind, (std::min)(1.0f, volume), hit.point + (i ? offset : ZNVector3()));
            }
    }

    if (ZNSim::Object* person = simulation && sounds ? FindPerson(simulation->GetWorld()) : nullptr)
    {
        if (person->walk->submerged > 0.05f && wet <= 0.05f && person->velocity.y < -1.0f)
            PlaySound(Sounds::Kind::Splash, 0.2f * -person->velocity.y, person->pose.position);
        wet = person->walk->submerged;
    }
}

void WorldScene::OnKeyboardEvent(const KeyboardEvent& event)
{
    if (!simulation || event.state != KEY_STATE::DOWN)
        return;

    switch (event.type)
    {
    case KEY_TYPE::KEY_P: TogglePlay(); break;
    case KEY_TYPE::KEY_N: StepAll(); break;
    case KEY_TYPE::KEY_R: ResetAll(); break;
    case KEY_TYPE::KEY_C: wantsCompare = comparable; break;
    case KEY_TYPE::KEY_M:
        if (sounds)
            sounds->on = !sounds->on;
        break;
    case KEY_TYPE::KEY_V:
    {
        const auto now = std::find(views.begin(), views.end(), shownView);
        ShowView(now == views.end() || now + 1 == views.end() ? views.front() : *(now + 1));
        break;
    }
    default: break;
    }
}

void WorldScene::OnMouseEvent(const MouseEvent& event)
{
    if (event.type != MOUSE_TYPE::LBUTTON)
        return;
    if (event.state == MOUSE_STATE::DOWN)
    {
        pressedX = event.x;
        pressedY = event.y;
        return;
    }
    constexpr int kSteady = 4;   // pixels a hand may move during a click
    const ZNWindow* window = ZNWindowContext::GetInstance().GetWindow();
    const ZNCamera* cam = GetCamera();
    const bool click = pressedX >= 0 && std::abs(event.x - pressedX) <= kSteady && std::abs(event.y - pressedY) <= kSteady;
    pressedX = -1;
    if (event.state != MOUSE_STATE::UP || !click || !simulation || !window || !cam)
        return;

    const ZNVector3 way = cam->GetRayThrough((event.x + 0.5f) / window->Width(), (event.y + 0.5f) / window->Height());
    if (OnClickRay(simulation->GetWorld(), cam->GetPosition(), way) || (second && OnClickRay(second->GetWorld(), cam->GetPosition() - offset, way)))
        return;
    auto hit = ZNSim::CastRay(simulation->GetWorld(), cam->GetPosition(), way, 100.0f);
    const ZNSim::World* world = &simulation->GetWorld();
    if (second)
        if (const auto other = ZNSim::CastRay(second->GetWorld(), cam->GetPosition() - offset, way, 100.0f); other && (!hit || other->distance < hit->distance))
        {
            hit = other;
            world = &second->GetWorld();
        }
    if (hit)
        OnClick(*world, world->GetObjects()[hit->object]);
}

void WorldScene::RenderUI()
{
    SceneDebugUI& ui = SceneDebugUI::Get();
    ui.onTopBar = [this] { if (simulation) RenderTopBar(); };
    ui.onToolsExtras = [this] {
        if (ImGui::MenuItem("Reload world file"))
            wantsReload = true;
        if (sounds)
        {
            UILayout::Checkbox("Sound", &sounds->on);
            ImGui::SetItemTooltip("M");
            ImGui::SetNextItemWidth(130.0f);
            UILayout::Bar("##volume", &sounds->volume, 0.0f, 1.0f, "Volume %.2f", ImGuiSliderFlags_AlwaysClamp);
        }
    };
    if (ui.IsVisible())
        RenderScenePanel();
}

// What one world is like: the scene's own controls, then each volume on or off and its values.
bool WorldScene::RenderConditions(ZNSim::Simulation& world)
{
    bool anyChanged = RenderPanelControls(world);
    std::vector<ZNSim::Volume>& volumes = world.GetWorld().GetVolumes();
    for (size_t i = 0; i < volumes.size(); ++i)
    {
        ZNSim::Volume& volume = volumes[i];
        ImGui::PushID(static_cast<int>(i));
        ImGui::Separator();
        bool changed = UILayout::Checkbox(UILayout::Readable(volume.name).c_str(), &volume.on);
        ImGui::BeginDisabled(!volume.on);
        if (volume.gravity)
        {
            UILayout::Label("Gravity");
            changed |= ImGui::DragFloat3("##Gravity", &volume.gravity->x, 0.1f, -200.0f, 200.0f, "%.1f");
        }
        if (volume.density)
            changed |= UILayout::Slider("Density", &*volume.density, 0.0f, 8000.0f, "%.0f kg/m\xC2\xB3", ImGuiSliderFlags_AlwaysClamp);
        if (volume.viscosity)
            changed |= UILayout::Slider("Viscosity", &*volume.viscosity, 0.0f, 5000.0f, "%.3f Pa s",
                                        ImGuiSliderFlags_Logarithmic | ImGuiSliderFlags_AlwaysClamp);
        ImGui::EndDisabled();
        if (changed)
            world.GetInitial().volumes[i] = volume;   // so that Reset() keeps it
        anyChanged |= changed;
        ImGui::PopID();
    }

    return RenderCircuit(world) || anyChanged;
}

// Every part of it, with its values.
bool WorldScene::RenderCircuit(ZNSim::Simulation& world)
{
    constexpr float kValues = 124.0f;   // in line with what follows the labels
    bool anyChanged = false;
    std::vector<ZNSim::CircuitPart>& circuit = world.GetWorld().GetCircuit();
    for (size_t i = 0; i < circuit.size(); ++i)
    {
        using Type = ZNSim::CircuitPart::Type;
        ZNSim::CircuitPart& part = circuit[i];
        const ZNSim::CircuitFlow& flow = world.GetWorld().GetFlows()[i];
        ImGui::PushID(part.name.c_str());
        bool changed = false;
        const float amps = std::fabs(flow.amps);
        if (part.type == Type::Source || part.type == Type::Load)
        {
            UILayout::Section(UILayout::Readable(part.name).c_str());
            ImGui::SameLine(kValues);
            ImGui::Text("%.0f V   %.1f A   %.0f W", std::fabs(flow.volts), amps, std::fabs(flow.volts * flow.amps));
        }
        else if (part.type == Type::Breaker)
        {
            UILayout::Section(UILayout::Readable(part.name).c_str());
            ImGui::SameLine(kValues);
            ImGui::Text("%.1f A   %s", amps, world.GetWorld().IsControlOn(part.control) ? "off" : "on");
            UILayout::Label("Heat");
            char heat[16];
            snprintf(heat, sizeof(heat), "%.0f %%", 100.0f * flow.heat);
            ImGui::ProgressBar((std::min)(flow.heat, 1.0f), ImVec2(-1.0f, 0.0f), heat);
            changed = UILayout::Slider("Rated", &part.amps, 1.0f, 100.0f, "%.0f A", ImGuiSliderFlags_Logarithmic | ImGuiSliderFlags_AlwaysClamp);
            UILayout::Label("Can trip");
            changed |= UILayout::Checkbox("##trips", &part.trips);
        }
        if (part.type == Type::Source)
            changed = UILayout::Slider("Voltage", &part.volts, 1.0f, 400.0f, "%.0f V", ImGuiSliderFlags_AlwaysClamp);
        else if (part.type == Type::Load)
            changed = UILayout::Slider("Made for", &part.watts, 1.0f, 3000.0f, "%.0f W", ImGuiSliderFlags_Logarithmic | ImGuiSliderFlags_AlwaysClamp);
        if (changed)
            world.GetInitial().circuit[i] = part;
        anyChanged |= changed;
        ImGui::PopID();
    }

    bool first = true;
    for (size_t i = 0; i < circuit.size(); ++i)
    {
        if (circuit[i].type != ZNSim::CircuitPart::Type::Wire || circuit[i].amps <= 0.0f)
            continue;
        if (first)
            UILayout::Section("Wires");
        first = false;
        const float amps = std::fabs(world.GetWorld().GetFlows()[i].amps);
        ImGui::PushID(circuit[i].name.c_str());
        RenderWireColor(amps / circuit[i].amps);
        ImGui::SameLine();
        ImGui::TextUnformatted(UILayout::Readable(circuit[i].name).c_str());
        ImGui::SameLine(kValues + 60.0f);
        ImGui::Text("%.1f / %.0f A", amps, circuit[i].amps);
        ImGui::PopID();
    }
    return anyChanged;
}

void WorldScene::RenderDegrees(float degrees)
{
    const ZNVector3 color = WarmthColor(degrees);
    const float most = (std::max)({ color.x, color.y, color.z });
    ImGui::TextColored(ImVec4(0.6f * color.x / most, 0.6f * color.y / most, 0.6f * color.z / most, 1.0f), "%.0f \xC2\xB0""C", degrees);
}

static ImVec4 WireColor(float load)
{
    const ZNVector3 color = WireGlow().ShadeAt(load);
    const float most = (std::max)({ 1.0f, color.x, color.y, color.z });
    return ImVec4(color.x / most, color.y / most, color.z / most, 1.0f);
}

void WorldScene::RenderLoad(float load)
{
    const ImVec2 size(ImGui::GetContentRegionAvail().x, ImGui::GetFrameHeight());
    ImVec2 corner = ImGui::GetCursorScreenPos();
    corner.y += 0.5f * size.y - 5.0f;
    ImDrawList* draw = ImGui::GetWindowDrawList();
    draw->AddRectFilled(corner, ImVec2(corner.x + size.x, corner.y + 10.0f), ImGui::GetColorU32(ImGuiCol_FrameBg));
    if (load > 0.005f)
        draw->AddRectFilled(corner, ImVec2(corner.x + size.x * std::clamp(load, 0.06f, 1.0f), corner.y + 10.0f), ImGui::GetColorU32(WireColor(load)));
    draw->AddRect(corner, ImVec2(corner.x + size.x, corner.y + 10.0f), ImGui::GetColorU32(ImGuiCol_Border));
    ImGui::Dummy(size);
}

void WorldScene::RenderWireColor(float load)
{
    ImGui::ColorButton("##color", WireColor(load), ImGuiColorEditFlags_NoTooltip | ImGuiColorEditFlags_NoDragDrop,
                       ImVec2(ImGui::GetTextLineHeight(), ImGui::GetTextLineHeight()));
}

namespace
{
    constexpr ImU32 kColors[2] = { IM_COL32(0, 70, 190, 255), IM_COL32(200, 70, 0, 255) };

    // The last seconds of the same object in both worlds.
    void DrawGraph(const ZNSim::RecordRule::Track* const (&tracks)[2], int quantity)
    {
        constexpr size_t kShown = 600;   // samples: 10 s
        const auto value = [quantity](const ZNSim::RecordRule::Sample& sample) {
            return quantity == 0 ? sample.velocity.Length() : quantity == 1 ? sample.position.y
                 : quantity == 2 ? sample.position.x : sample.position.z;
        };
        const size_t count = (std::min)(tracks[0]->samples.size(), tracks[1]->samples.size());
        const size_t from = count > kShown ? count - kShown : 0;
        float low = FLT_MAX, high = -FLT_MAX;
        for (const auto* track : tracks)
            for (size_t i = from; i < count; ++i)
            {
                low = (std::min)(low, value(track->samples[i]));
                high = (std::max)(high, value(track->samples[i]));
            }
        if (high - low < 0.01f)
        {
            low -= 0.005f;
            high += 0.005f;
        }

        const ImVec2 size(ImGui::GetContentRegionAvail().x, 100.0f), corner = ImGui::GetCursorScreenPos();
        const ImVec2 end(corner.x + size.x, corner.y + size.y);
        ImDrawList* draw = ImGui::GetWindowDrawList();
        draw->AddRectFilled(corner, end, IM_COL32(255, 255, 255, 255));
        draw->AddRect(corner, end, IM_COL32(0, 0, 0, 255));
        draw->PushClipRect(corner, end, true);
        for (int which = 1; which >= 0; --which)
        {
            for (size_t i = from; i < count; ++i)
                draw->PathLineTo(ImVec2(corner.x + size.x * static_cast<float>(i - from) / kShown,
                                        end.y - 3.0f - (size.y - 6.0f) * (value(tracks[which]->samples[i]) - low) / (high - low)));
            draw->PathStroke(kColors[which], 0, which ? 3.0f : 1.5f);   // the first on top, so that equal lines both show
        }
        draw->PopClipRect();
        char text[32];
        snprintf(text, sizeof(text), "%.2f", high);
        draw->AddText(ImVec2(corner.x + 4.0f, corner.y + 2.0f), ImGui::GetColorU32(ImGuiCol_TextDisabled), text);
        snprintf(text, sizeof(text), "%.2f", low);
        draw->AddText(ImVec2(corner.x + 4.0f, end.y - ImGui::GetTextLineHeight() - 2.0f), ImGui::GetColorU32(ImGuiCol_TextDisabled), text);
        ImGui::Dummy(size);
    }
}

// Conditions of both worlds, what differs in them, and what became of it.
void WorldScene::RenderComparison()
{
    const auto& firstTracks = records[0]->GetTracks();
    followed = std::clamp(followed, 0, (std::max)(0, static_cast<int>(firstTracks.size()) - 1));
    const std::string object = firstTracks.empty() ? "" : firstTracks[followed].object;

    ZNSim::Simulation* worlds[2] = { simulation.get(), second.get() };
    bool changed = false;
    UILayout::Choose("worlds", { names[0], names[1] }, shownWorld, 0.0f, kColors);
    changed |= RenderConditions(*worlds[shownWorld]);
    for (ZNSim::ObjectDesc& desc : worlds[shownWorld]->GetInitial().objects)
        if (desc.name == object)
        {
            UILayout::Section(object.c_str());
            changed |= UILayout::Slider("Density", &desc.density, 10.0f, 20000.0f, "%.0f kg/m\xC2\xB3", ImGuiSliderFlags_Logarithmic | ImGuiSliderFlags_AlwaysClamp);
            changed |= UILayout::Slider("Bounce", &desc.bounce, 0.0f, 1.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
            changed |= UILayout::Slider("Friction", &desc.friction, 0.0f, 2.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
        }
    if (changed)
        RestartKeepingControls();

    UILayout::Section("Different");
    const std::vector<std::string> lines = ZNSim::DifferentConditions(simulation->GetInitial(), second->GetInitial());
    constexpr size_t kLinesShown = 8;
    for (size_t i = 0; i < (std::min)(lines.size(), kLinesShown); ++i)
        ImGui::TextWrapped("%s", lines[i].c_str());
    if (lines.size() > kLinesShown)
        ImGui::Text("and %d more", static_cast<int>(lines.size() - kLinesShown));
    if (lines.empty())
        ImGui::TextUnformatted("nothing: both go the same way");

    if (firstTracks.empty())
        return;
    UILayout::Section("Result");
    UILayout::Label("Object");
    if (ImGui::BeginCombo("##Object", object.c_str()))
    {
        for (int i = 0; i < static_cast<int>(firstTracks.size()); ++i)
            if (ImGui::Selectable(firstTracks[i].object.c_str(), i == followed))
                followed = i;
        ImGui::EndCombo();
    }
    UILayout::Label("Graph");
    ImGui::Combo("##Graph", &quantity, "Speed, m/s\0Height, m\0X, m\0Z, m\0");
    const ZNSim::RecordRule::Track* tracks[2] = { &firstTracks[followed], &records[1]->GetTracks()[followed] };
    DrawGraph(tracks, quantity);
    const size_t last = (std::min)(tracks[0]->samples.size(), tracks[1]->samples.size()) - 1;
    UILayout::Value("Apart", "%.2f m", (tracks[0]->samples[last].position - tracks[1]->samples[last].position).Length());
    if (const auto parted = ZNSim::FirstApart(*tracks[0], *tracks[1], 0.01f))
        UILayout::Value("1 cm apart", "after %.2f s", ZNSim::RecordRule::SecondsAt(*parted));
}

void WorldScene::RenderTopBar()
{
    if (ImGui::Button(simulation->IsPlaying() ? "Pause###play" : "Play###play", ImVec2(70.0f, 0.0f)))
        TogglePlay();
    ImGui::SetItemTooltip("P");
    ImGui::SameLine();
    if (ImGui::Button("Step"))
        StepAll();
    ImGui::SetItemTooltip("1/240 s   (N)");
    ImGui::SameLine();
    if (ImGui::Button("Reset"))
        ResetAll();
    ImGui::SetItemTooltip("R");

    float speed = static_cast<float>(simulation->GetSpeed());
    ImGui::SameLine();
    ImGui::SetNextItemWidth(130.0f);
    if (UILayout::Bar("##speed", &speed, 0.01f, GetTopSpeed(), "x%.2f", ImGuiSliderFlags_Logarithmic))
        for (ZNSim::Simulation* world : { simulation.get(), second.get() })
            if (world)
                world->SetSpeed(speed);
    ImGui::SetItemTooltip("How fast time goes");

    ImGui::SameLine();
    const float left = ImGui::GetCursorPosX();
    ImGui::AlignTextToFramePadding();
    ImGui::TextDisabled("%.1f s", simulation->GetTime());
    ImGui::SetItemTooltip("Step %llu", static_cast<unsigned long long>(simulation->GetStepCount()));
    ImGui::SameLine(left + 70.0f);   // the same place, however long the number
    if (comparable)
    {
        if (UILayout::Toggle("Compare", second != nullptr))
            wantsCompare = true;
        ImGui::SetItemTooltip("Two worlds side by side   (C)");
    }
    if (views.size() > 1)
    {
        std::vector<const char*> names;
        for (const View view : views)
            names.push_back(flies && view == View::Free ? "Fly" : flies && view == View::Walk ? "Land" : view == View::Free ? "Free" : view == View::Follow ? "Follow" : view == View::Ride ? "Ride" : "Walk");
        int chosen = static_cast<int>(std::find(views.begin(), views.end(), shownView) - views.begin());
        ImGui::SameLine();
        ImGui::BeginGroup();
        if (UILayout::Choose("views", names, chosen, 70.0f * names.size()))
            ShowView(views[chosen]);
        ImGui::EndGroup();
        ImGui::SetItemTooltip("Where to see it from   (V)");
    }
    RenderBarExtras();
}

void WorldScene::RenderWalkHelp()
{
    if (!IsWalking())
        return;
    const ZNSim::Object* person = FindPerson(simulation->GetWorld());
    if (!person)
        return;
    const ZNSim::Walk& walk = *person->walk;
    UILayout::Section("Walking");
    UILayout::Value("Now", "%s, %.1f m/s", walk.climbs ? "climbing out" : walk.submerged > 0.6f ? "swimming" : walk.submerged > 0.05f ? "wading" : walk.onGround ? "on foot" : "in the air",
                    person->velocity.Length());
    UILayout::Value("W A S D", "go, with Shift faster");
    UILayout::Value("Mouse", "drag to look around");
    UILayout::Value("Space", walk.submerged > 0.6f ? "up, and out at the edge" : "jump");
    if (walk.submerged > 0.6f)
        UILayout::Value("Q, E", "down, up");
}

void WorldScene::RenderScenePanel()
{
    UILayout::BeginScenePanel(SceneManager::Get().GetEntries()[SceneManager::Get().GetCurrentIndex()].name.c_str());
    if (second)
        RenderComparison();
    else if (simulation)
        RenderConditions(*simulation);
    if (!loadError.empty())
        ImGui::TextWrapped("%s: %s", worldFile.c_str(), loadError.c_str());
    ImGui::End();
}
