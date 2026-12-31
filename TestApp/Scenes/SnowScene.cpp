#include "SnowScene.h"
#include "SceneModels.h"
#include "TestApp/UI/UILayout.h"
#include "ZNFramework/Simulation/Rules/PhysicsRule.h"
#include "ZNFramework/Simulation/Rules/ReturnFallenRule.h"
#include "ZNFramework/Simulation/Rules/WalkRule.h"
#include <imgui.h>
#include <algorithm>
#include <cfloat>
#include <cmath>

using namespace ZNFramework;

namespace
{
    // These places are those of Tools/make_street_corner.py.
    const ZNVector3 kLamp(2.75f, 6.66f, 0.1f);              // below the glass of the street lamp
    const ZNVector3 kCar(-3.75f, 0.0f, -6.45f);             // its middle, on the road: it waits at the crossing
    constexpr float kCarLength = 4.0f, kCarTurn = -90.0f;   // m, degrees. At 0 it looks towards -z, now towards +x
    const ZNVector3 kMirror(1.5f, 1.125f, -4.9f);           // the middle of its glass
    constexpr float kMirrorTurn = -12.0f;                   // degrees. At 0 it shows what is towards +z
    constexpr float kHalf = 8.0f;                           // of the street corner
    constexpr float kFrontWall = 1.8f, kSideWall = -2.6f;   // of the house

    const ZNVector3 kLampColor(1.0f, 0.62f, 0.27f);
    const ZNVector3 kHeadlightColor(0.88f, 0.94f, 1.0f);
    const ZNVector3 kWindowColor(1.0f, 0.66f, 0.34f);
}

SnowScene::SnowScene()
    : WorldScene("street_corner.json")
{
}

void SnowScene::Initialize()
{
    ZNCamera* cam = new ZNCamera();
    cam->SetPosition(ZNVector3(12.4f, 9.6f, -14.0f));
    cam->SetTarget(ZNVector3(0.5f, 2.6f, 0.2f));
    cam->SetMoveSpeed(4.0f);
    SetCamera(cam);

    // The night: hardly any light from above.
    ZNDirectionalLight* light = Platform::CreateDirectionalLight();
    light->SetDirection(ZNVector3(-0.35f, -0.70f, 0.60f));   // onto what faces the eye at first
    light->SetColor(ZNVector3(0.42f, 0.58f, 1.0f));
    SetDirectionalLight(light);
    SetShadowArea(ZNVector3(0.0f, 2.0f, 0.0f), 26.0f, 60.0f);

    SetEnvCubemapTexture(GetResourcePath() / L"Textures" / L"night_blue.png", 256);
    SetSkyboxTexture(GetResourcePath() / L"Textures" / L"night_blue.png", 256);
    SetBloom(1.0f, 0.35f);

    AddLook("table",        ZNVector4(0.10f, 0.12f, 0.17f, 1.0f), 0.70f);
    AddLook("base",         ZNVector4(0.26f, 0.13f, 0.07f, 1.0f), 0.40f, 0.0f, SurfacePattern::Wood);
    AddLook("asphalt",      ZNVector4(0.085f, 0.088f, 0.095f, 1.0f), 0.82f, 0.0f, SurfacePattern::Asphalt);
    AddLook("pavement",     ZNVector4(0.36f, 0.35f, 0.33f, 1.0f), 0.88f, 0.0f, SurfacePattern::Paving);
    AddLook("curb",         ZNVector4(0.40f, 0.39f, 0.37f, 1.0f), 0.85f, 0.0f, SurfacePattern::Concrete);
    AddLook("stone",        ZNVector4(0.42f, 0.39f, 0.34f, 1.0f), 0.88f, 0.0f, SurfacePattern::Concrete);
    AddLook("brick",        ZNVector4(0.40f, 0.15f, 0.11f, 1.0f), 0.90f, 0.0f, SurfacePattern::Bricks);
    AddLook("tar",          ZNVector4(0.07f, 0.07f, 0.08f, 1.0f), 0.95f, 0.0f, SurfacePattern::Concrete);
    AddLook("yellow_paint", ZNVector4(0.72f, 0.46f, 0.05f, 1.0f), 0.70f, 0.0f, SurfacePattern::Concrete);
    AddLook("white_paint",  ZNVector4(0.66f, 0.66f, 0.63f, 1.0f), 0.70f, 0.0f, SurfacePattern::Concrete);
    AddLook("iron",         ZNVector4(0.13f, 0.12f, 0.12f, 1.0f), 0.55f, 0.7f, SurfacePattern::Brushed);
    AddLook("steel",        ZNVector4(0.36f, 0.38f, 0.40f, 1.0f), 0.50f, 0.4f, SurfacePattern::Brushed);
    AddLook("rust",         ZNVector4(0.26f, 0.13f, 0.08f, 1.0f), 0.85f, 0.0f, SurfacePattern::Concrete);
    AddLook("black",        ZNVector4(0.01f, 0.01f, 0.01f, 1.0f), 1.00f);
    AddLook("pole_wood",    ZNVector4(0.25f, 0.16f, 0.10f, 1.0f), 0.90f, 0.0f, SurfacePattern::Wood);
    AddLook("porcelain",    ZNVector4(0.62f, 0.60f, 0.56f, 1.0f), 0.25f);
    AddLook("frame",        ZNVector4(0.44f, 0.42f, 0.37f, 1.0f), 0.60f);
    AddLook("door",         ZNVector4(0.05f, 0.15f, 0.13f, 1.0f), 0.45f, 0.0f, SurfacePattern::Wood);
    AddLook("awning_red",   ZNVector4(0.45f, 0.05f, 0.04f, 1.0f), 0.85f, 0.0f, SurfacePattern::Fabric);
    AddLook("awning_white", ZNVector4(0.66f, 0.62f, 0.55f, 1.0f), 0.85f, 0.0f, SurfacePattern::Fabric);
    AddLook("clay",         ZNVector4(0.46f, 0.18f, 0.09f, 1.0f), 0.85f);
    AddLook("plant",        ZNVector4(0.07f, 0.20f, 0.06f, 1.0f), 0.70f);
    AddLook("sign_red",     ZNVector4(0.56f, 0.03f, 0.03f, 1.0f), 0.40f);
    AddLook("sign_green",   ZNVector4(0.02f, 0.24f, 0.12f, 1.0f), 0.40f);
    AddLook("sign_white",   ZNVector4(0.76f, 0.75f, 0.71f, 1.0f), 0.45f);
    AddLook("sign_dark",    ZNVector4(0.07f, 0.06f, 0.06f, 1.0f), 0.70f);
    AddLook("hydrant_red",  ZNVector4(0.50f, 0.06f, 0.04f, 1.0f), 0.50f);
    AddLook("bin",          ZNVector4(0.09f, 0.10f, 0.10f, 1.0f), 0.60f, 0.3f);
    AddLook("bag",          ZNVector4(0.02f, 0.02f, 0.022f, 1.0f), 0.28f);
    AddLook("carton",       ZNVector4(0.44f, 0.28f, 0.15f, 1.0f), 0.90f, 0.0f, SurfacePattern::Fabric);
    AddLook("carton_tape",  ZNVector4(0.56f, 0.42f, 0.24f, 1.0f), 0.35f);
    AddLook("rubber",       ZNVector4(0.02f, 0.02f, 0.02f, 1.0f), 0.80f);
    AddLook("bicycle",      ZNVector4(0.04f, 0.12f, 0.22f, 1.0f), 0.35f);
    AddLook("soil",         ZNVector4(0.08f, 0.05f, 0.03f, 1.0f), 1.00f, 0.0f, SurfacePattern::Asphalt);
    AddLook("bark",         ZNVector4(0.17f, 0.12f, 0.085f, 1.0f), 0.95f, 0.0f, SurfacePattern::Wood);
    AddLook("dry_leaf",     ZNVector4(0.42f, 0.15f, 0.03f, 1.0f), 0.80f);
    AddLook("mirror_glass", ZNVector4(0.02f, 0.02f, 0.02f, 1.0f), 0.60f);
    AddLook("mirror_frame", ZNVector4(0.50f, 0.33f, 0.11f, 1.0f), 0.38f, 0.8f);
    AddLook("window_light", ZNVector4(0.10f, 0.10f, 0.11f, 1.0f), 0.15f);
    AddLook("lamp_light",   ZNVector4(0.80f, 0.76f, 0.68f, 1.0f), 0.30f);

    lamp = AddSpot(kLamp, ZNVector3(2.4f, 0.0f, -0.1f), kLampColor, 35.0f, 62.0f, 30.0f);
    windows.push_back(AddSpot(ZNVector3(-6.3f, 2.3f, kFrontWall - 0.1f), ZNVector3(-6.3f, 0.0f, kFrontWall - 2.6f), kWindowColor, 25.0f, 70.0f, 9.0f));
    windows.push_back(AddSpot(ZNVector3(kSideWall + 0.1f, 2.3f, 3.7f), ZNVector3(kSideWall + 2.6f, 0.0f, 3.7f), kWindowColor, 25.0f, 70.0f, 9.0f));
    ParkCar();
    ShowLights();
    SetMirror({ kMirror, ZNVector3(std::sin(kMirrorTurn * 0.0174532925f), 0.0f, std::cos(kMirrorTurn * 0.0174532925f)), 0.80f, 1.85f });
    hat.Build(*this, CreateMaterial(ZNVector4(0.62f, 0.02f, 0.025f, 1.0f), 0.90f, SurfacePattern::Fabric),
              CreateMaterial(ZNVector4(0.86f, 0.85f, 0.82f, 1.0f), 1.00f, SurfacePattern::Plain));

    AddSound("snow", Sounds::Kind::Snow, 1.0f);   // no object looks like these
    AddSound("wind", Sounds::Kind::Wind, 1.0f);
    SetComparable(false);
    SetWalkingYaw(170.0f);
    SetFlying(true);
    SetViews({ View::Free, View::Walk });
    LoadWorldFile();
    if (simulation)
        simulation->Play();
}

ZNSpotLight* SnowScene::AddSpot(ZNVector3 position, ZNVector3 target, ZNVector3 color, float inner, float outer, float range)
{
    ZNSpotLight* light = Platform::CreateSpotLight();
    light->SetPosition(position);
    light->SetDirection((target - position).Normalize());
    light->SetColor(color);
    light->SetCutoffAngle(inner, outer);
    light->SetAttenuation(0.5f, 0.0f, 1.0f);
    light->SetShadowRange(range);
    AddSpotLight(light);
    return light;
}

namespace
{
    // The model has one texture with a color for each part, so what a triangle is shows in where it looks there.
    enum CarPart { Body, Headlight, TailLight, CarParts };
    CarPart PartAt(const ZNVector2& uv)
    {
        const auto near = [](float a, float b) { return std::fabs(a - b) < 0.01f; };
        if (near(uv.x, 0.219f))
            return Headlight;
        return near(uv.x, 0.344f) && std::fabs(uv.y - 0.5f) > 0.26f ? TailLight : Body;
    }
}

// The world file has two boxes in its place, so that nobody walks through.
void SnowScene::ParkCar()
{
    ModelData model;
    if (!SceneModels::Load(GetResourcePath() / L"Models" / L"sedan-sports.glb", model) || model.meshes.empty())
        return;
    carShader.reset(new ZNShader());
    carShader->Load(GetResourcePath() / L"Shaders" / L"deferred_lighting.hlsli");
    std::vector<ZNMaterial*> materials;
    for (const MaterialData& data : model.materials)
    {
        carMaterials.emplace_back(ZNMaterialFactory::CreatePBRFromData(carShader.get(), data));
        materials.push_back(carMaterials.back().get());
    }
    for (ZNMaterial*& glass : carGlass)
    {
        carMaterials.emplace_back(ZNMaterialFactory::CreatePBR(carShader.get(), ZNVector4(0.5f, 0.5f, 0.5f, 1.0f), 0.0f, 0.2f));
        glass = carMaterials.back().get();
    }

    float lowest = FLT_MAX, front = FLT_MAX, back = -FLT_MAX;
    for (const MeshData& mesh : model.meshes)
        for (const Vertex& vertex : mesh.vertices)
        {
            lowest = (std::min)(lowest, vertex.pos.y);
            front = (std::min)(front, vertex.pos.z);
            back = (std::max)(back, vertex.pos.z);
        }
    const float scale = kCarLength / (back - front);
    Transform place;
    const float sine = std::sin(kCarTurn * 0.0174532925f), cosine = std::cos(kCarTurn * 0.0174532925f);
    const auto turned = [&](ZNVector3 v) { return ZNVector3(v.x * cosine + v.z * sine, v.y, v.z * cosine - v.x * sine); };
    place.position = kCar - turned(ZNVector3(0.0f, lowest * scale, 0.5f * (front + back) * scale));
    place.rotation = ZNVector3(0.0f, kCarTurn, 0.0f);
    place.scale = ZNVector3(scale, scale, scale);
    ZNGameObject* root = AddModelRoot("Car", place);
    ZNVector3 middle[2];   // of the headlights
    int corners[2] = {};
    for (const MeshData& mesh : model.meshes)
    {
        MeshData parts[CarParts] = { mesh, mesh, mesh };
        for (MeshData& part : parts)
            part.indices.clear();
        for (size_t i = 0; i + 2 < mesh.indices.size(); i += 3)
        {
            const CarPart which = PartAt(mesh.vertices[mesh.indices[i]].uv);
            parts[which].indices.insert(parts[which].indices.end(), mesh.indices.begin() + i, mesh.indices.begin() + i + 3);
            for (size_t k = i; which == Headlight && k < i + 3; ++k)
            {
                const ZNVector3 at = mesh.vertices[mesh.indices[k]].pos;
                middle[at.x > 0.0f] += at;
                ++corners[at.x > 0.0f];
            }
        }
        for (int which = 0; which < CarParts; ++which)
        {
            if (parts[which].indices.empty())
                continue;
            ZNMaterial* material = which == Body ? SceneModels::MaterialFor(mesh, materials) : carGlass[which == TailLight];
            ZNGameObject* part = SceneModels::CreateObject(parts[which], material, "Car_" + std::to_string(carMeshes.size()));
            carMeshes.emplace_back(part->GetMesh());
            root->AddChild(part);
            AddGameObject(part);
        }
    }
    for (int side = 0; side < 2; ++side)
        if (corners[side])
        {
            const ZNVector3 from = place.position + turned(middle[side] * (scale / corners[side]) + ZNVector3(0.0f, 0.06f, -0.12f));
            headlights.push_back(AddSpot(from, from + turned(ZNVector3(side ? 0.4f : -0.4f, -1.1f, -10.0f)), kHeadlightColor, 5.0f, 34.0f, 40.0f));
            headlights.back()->SetAttenuation(3.0f, 0.0f, 1.0f);   // it aims far ahead, not at the road before it
        }
}

void SnowScene::ShowLights()
{
    lamp->SetIntensity(lampOn ? 135.0f * lampPower : 0.0f);
    SetShine("lamp_light", kLampColor * (lampOn ? 14.0f * lampPower : 0.0f));
    for (ZNSpotLight* light : headlights)
        light->SetIntensity(headlightsOn ? 95.0f * headlightPower : 0.0f);
    for (ZNSpotLight* light : windows)
        light->SetIntensity(windowsOn ? 3.0f : 0.0f);
    SetShine("window_light", kWindowColor * (windowsOn ? 0.9f : 0.0f));
    const ZNVector3 glass[] = { kHeadlightColor * (6.0f * headlightPower), ZNVector3(1.4f, 0.03f, 0.02f) };
    for (size_t i = 0; i < std::size(carGlass); ++i)
        if (carGlass[i])
        {
            MaterialParams params = carGlass[i]->GetParams();
            params.albedoColor = i ? ZNVector4(0.35f, 0.02f, 0.02f, 1.0f) : ZNVector4(0.6f, 0.6f, 0.6f, 1.0f);
            params.emissiveColor = headlightsOn ? ZNVector4(glass[i].x, glass[i].y, glass[i].z, 1.0f) : ZNVector4();
            carGlass[i]->SetParams(params);
        }
    GetDirectionalLight()->SetIntensity(0.35f * moonlight);
    GetDirectionalLight()->SetAmbientIntensity(2.6f * moonlight);
}

// The snow goes with the time of the world: it hangs in the air while that is stopped.
void SnowScene::Update(float deltaTime)
{
    WorldScene::Update(deltaTime);
    hat.Update(*GetCamera(), deltaTime);

    constexpr float kHigh = 12.0f, kMost = 60000.0f, kFalls = 1.0f;   // m, flakes, m/s
    Snowfall snow = GetSnowfall();
    snow.steps.clear();
    snow.flakes = static_cast<uint32>(kMost * snowing);
    snow.haze = 0.035f * snowing;
    snow.middle = ZNVector3(0.0f, 0.5f * kHigh, 0.0f);
    snow.size = ZNVector3(2.0f * kHalf, kHigh, 2.0f * kHalf);
    snow.velocity = ZNVector3(-0.8f * wind, -kFalls, 0.6f * wind);
    if (simulation && simulation->GetStepCount() < lastStep)   // back to the start
        deep = kFirstSnow;
    lastStep = simulation ? simulation->GetStepCount() : 0;
    if (simulation && simulation->IsPlaying())
    {
        const float seconds = (std::min)(deltaTime, 0.1f) * static_cast<float>(simulation->GetSpeed());
        deep = (std::min)(deep + pilesUp / 6000.0f * snowing * seconds, 0.6f);
        blowing = std::fmod(blowing + seconds, 6283.1853f);
        const float along = std::sin(0.7f * blowing) + 0.5f * std::sin(1.7f * blowing + 1.0f), across = std::sin(0.5f * blowing + 2.0f);
        snow.Advance(seconds, ZNVector3(-0.6f * along - 0.4f * across, 0.15f * std::sin(1.1f * blowing), 0.4f * along - 0.6f * across) * gusts);
    }
    // A quiet night: the air can just be heard, more of it in a wind.
    const bool blows = simulation && simulation->IsPlaying();
    LoopSound(Sounds::Kind::Wind, blows ? (std::min)(0.10f + 0.12f * wind + 0.05f * gusts, 0.6f) : 0.0f, GetCamera()->GetPosition(), deltaTime);
    LeaveTracks(snow.steps, deltaTime);
    snow.pile = deep;
    SetSnowfall(snow);
}

namespace
{
    // The highest solid thing at this place that is below `from`.
    float GroundAt(const ZNSim::World& world, float x, float z, float from)
    {
        float ground = 0.0f;
        for (const ZNSim::Object& object : world.GetObjects())
        {
            if (object.walk || !object.solid)
                continue;
            const ZNVector3 at(x - object.pose.position.x, 0.0f, z - object.pose.position.z);
            const auto top = [&](float y) { if (y > ground && y < from) ground = y; };
            if (object.shape.type == ZNSim::Shape::Type::Box)   // those here that are not upright are small
            {
                const ZNVector3 half = object.shape.halfExtents;
                if (std::fabs(at.x) < half.x && std::fabs(at.z) < half.z)
                    top(object.pose.position.y + half.y);
            }
            else if (object.shape.type == ZNSim::Shape::Type::Cylinder && at.Length() < object.shape.radius)
                top(object.pose.position.y + object.shape.halfLength);
            else if (object.shape.type == ZNSim::Shape::Type::Mesh && object.shape.triangles)
            {
                const std::vector<ZNVector3>& corners = *object.shape.triangles;   // meshes of this world are not turned
                for (size_t i = 0; i + 2 < corners.size(); i += 3)
                {
                    const ZNVector3 &a = corners[i], &b = corners[i + 1], &c = corners[i + 2];
                    const float area = (b.x - a.x) * (c.z - a.z) - (c.x - a.x) * (b.z - a.z);
                    if (std::fabs(area) < 1e-9f)
                        continue;
                    const float u = ((at.x - a.x) * (c.z - a.z) - (c.x - a.x) * (at.z - a.z)) / area;
                    const float v = ((b.x - a.x) * (at.z - a.z) - (at.x - a.x) * (b.z - a.z)) / area;
                    if (u >= 0.0f && v >= 0.0f && u + v <= 1.0f)
                        top(object.pose.position.y + a.y + u * (b.y - a.y) + v * (c.y - a.y));
                }
            }
        }
        return ground;
    }
}

// Below the eye, or as near to that as there is level ground outside of the house. Not on top of anything.
ZNVector3 SnowScene::FindLanding(const ZNSim::World& world, const ZNVector3& eye)
{
    constexpr float kEdge = kHalf - 0.6f, kLevel = 0.18f, kHighest = 0.5f, kRound = 0.4f;   // m
    const float x = std::clamp(eye.x, -kEdge, kEdge), z = std::clamp(eye.z, -kEdge, kEdge);
    for (float away = 0.0f; away < 2.0f * kHalf; away += 0.3f)
        for (int turn = 0; turn < (away > 0.0f ? 16 : 1); ++turn)
        {
            const float angle = turn * 0.39269908f;
            const ZNVector3 at(x + away * std::sin(angle), 0.0f, z - away * std::cos(angle));
            if (std::fabs(at.x) > kEdge || std::fabs(at.z) > kEdge || (at.x < kSideWall + kRound && at.z > kFrontWall - kRound))
                continue;
            float low = 100.0f, high = -100.0f;
            for (int i = 0; i < 9; ++i)
            {
                const float ground = GroundAt(world, at.x + (i % 3 - 1) * kRound, at.z + (i / 3 - 1) * kRound, 100.0f);
                low = (std::min)(low, ground);
                high = (std::max)(high, ground);
            }
            if (high < kHighest && high - low < kLevel)
                return ZNVector3(at.x, high, at.z);
        }
    return ZNVector3(-0.9f, 0.2f, 1.0f);   // where the person starts
}

// There is no body to look at, so the steps follow from how far it has come.
void SnowScene::LeaveTracks(std::vector<Footstep>& steps, float seconds)
{
    const ZNSim::Object* person = simulation ? simulation->GetWorld().Find("person") : nullptr;
    if (!person || !person->walk || !simulation->IsPlaying())
        return;
    const ZNVector3 before = feet;
    feet = person->pose.position - ZNVector3(0.0f, person->shape.halfLength, 0.0f);
    ZNVector3 moved = feet - before;
    moved.y = 0.0f;
    const float distance = moved.Length(), speed = std::hypot(person->velocity.x, person->velocity.z);
    if (IsLanding())
    {
        inAir = 1.0f;
        return;
    }
    if (distance > 1.0f)   // it was put somewhere else
    {
        walked = inAir = 0.0f;
        stands = true;
        return;
    }
    const ZNVector3 along = distance > 1e-4f ? moved * (1.0f / distance) : ZNVector3();
    const float yaw = GetCamera()->GetYaw();
    const auto put = [&](float ahead, float weight)
    {
        const float side = (leftNext ? -1.0f : 1.0f) * (speed > 2.5f ? 0.06f : 0.095f);
        const ZNVector3 right(std::cos(yaw), 0.0f, -std::sin(yaw));
        steps.push_back({ feet + along * ahead + right * side, yaw + (leftNext ? -0.12f : 0.12f), leftNext, weight });
        if (deep > 0.01f)
            PlaySound(Sounds::Kind::Snow, 0.45f * weight, steps.back().at);
        leftNext = !leftNext;
    };

    if (!person->walk->onGround)
    {
        inAir += seconds;
        return;
    }
    const bool lands = inAir > 0.15f;   // from a jump or from flying
    inAir = 0.0f;
    walked += distance;
    if (lands)
    {
        put(0.0f, 1.25f);
        put(0.0f, 1.25f);
        walked = 0.0f;
        stands = true;
    }
    else if (walked > (std::min)(0.45f + 0.17f * speed, 1.15f))   // of a step: 72 cm walking, more while running
    {
        put(0.12f, speed > 2.5f ? 1.15f : 1.0f);
        walked = 0.0f;
        stands = false;
    }
    else if (!stands && speed < 0.1f)   // the other foot comes beside
    {
        put(0.0f, 0.95f);
        walked = 0.0f;
        stands = true;
    }
}

void SnowScene::AddRules(ZNSim::Simulation& sim)
{
    sim.AddRule(std::make_unique<ZNSim::WalkRule>());
    sim.AddRule(std::make_unique<ZNSim::PhysicsRule>());
    sim.AddRule(std::make_unique<ZNSim::ReturnFallenRule>(-10.0f));
}

void SnowScene::OnKeyboardEvent(const KeyboardEvent& event)
{
    if (event.state != KEY_STATE::DOWN || (event.type != KEY_TYPE::KEY_L && event.type != KEY_TYPE::KEY_H))
        return WorldScene::OnKeyboardEvent(event);
    bool& on = event.type == KEY_TYPE::KEY_L ? lampOn : headlightsOn;
    on = !on;
    ShowLights();
}

void SnowScene::RenderBarExtras()
{
    ImGui::SameLine();
    if (UILayout::Toggle("Street lamp", lampOn))
        lampOn = !lampOn;
    ImGui::SameLine();
    if (UILayout::Toggle("Headlights", headlightsOn))
        headlightsOn = !headlightsOn;
    ShowLights();
}

bool SnowScene::RenderPanelControls(ZNSim::Simulation& sim)
{
    UILayout::Section("Snow");
    UILayout::Slider("Amount", &snowing, 0.0f, 1.0f, "%.2f");
    UILayout::Slider("Wind", &wind, 0.0f, 3.0f, "%.1f m/s");
    UILayout::Slider("Gusts", &gusts, 0.0f, 2.0f, "%.1f m/s");
    UILayout::Slider("Piles up", &pilesUp, 0.0f, 60.0f, "%.0f cm/min");
    UILayout::Value("On the ground", "%.1f cm", 100.0f * deep);
    if (ImGui::Button("Clear the snow"))
        deep = 0.0f;
    UILayout::Section("Light");
    UILayout::Checkbox("Street lamp (L)", &lampOn);
    UILayout::Slider("Lamp", &lampPower, 0.1f, 3.0f, "%.1f");
    UILayout::Checkbox("Headlights (H)", &headlightsOn);
    UILayout::Slider("Beam", &headlightPower, 0.1f, 3.0f, "%.1f");
    UILayout::Checkbox("Windows", &windowsOn);
    UILayout::Slider("Night", &moonlight, 0.0f, 4.0f, "%.1f");
    ShowLights();
    if (GetView() == View::Walk)
        RenderWalkHelp();
    return false;
}
