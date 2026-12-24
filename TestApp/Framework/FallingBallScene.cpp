#include "FallingBallScene.h"
#include "SceneDebugUI.h"
#include "UILayout.h"
#include "ZNSim/PhysicsRule.h"
#include "ZNSim/WorldFile.h"
#include <imgui.h>
#include <imgui_internal.h>

using namespace ZNFramework;

FallingBallScene::FallingBallScene()
    : view(*this)
{
}

FallingBallScene::~FallingBallScene() = default;

void FallingBallScene::Initialize()
{
    shader.reset(Platform::CreateShader());
    shader->Load(GetResourcePath() / L"Shaders" / L"deferred_lighting.hlsli");

    ZNCamera* cam = new ZNCamera();
    cam->SetPosition(ZNVector3(0.5f, 5.0f, -15.0f));
    cam->SetRotation(0.0f, 0.0f);
    cam->SetMoveSpeed(4.0f);
    SetCamera(cam);

    ZNDirectionalLight* light = Platform::CreateDirectionalLight();
    light->SetDirection(ZNVector3(-0.5f, -0.6f, 0.6f));
    light->SetIntensity(2.0f);
    light->SetColor(ZNVector3(1.0f, 1.0f, 1.0f));
    light->SetAmbientIntensity(1.0f);
    light->SetShadowFocusPoint(ZNVector3(0.0f, 5.0f, 0.0f));
    light->SetShadowBounds(15.0f, 0.1f, 60.0f);
    SetDirectionalLight(light);

    SetEnvCubemapTexture(GetResourcePath() / L"Textures" / L"studio_grey.jpg");
    SetSkyboxTexture(GetResourcePath() / L"Textures" / L"studio_grey.jpg");

    const auto addLook = [this](const char* look, ZNVector4 color, float metallic, float roughness) {
        materials.emplace_back(ZNMaterialFactory::CreatePBR(shader.get(), color, metallic, roughness));
        view.SetLook(look, materials.back().get());
    };
    addLook("floor", ZNVector4(0.32f, 0.34f, 0.37f, 1.0f), 0.0f, 0.80f);
    addLook("ramp", ZNVector4(0.20f, 0.42f, 0.55f, 1.0f), 0.0f, 0.60f);
    addLook("crate", ZNVector4(0.62f, 0.42f, 0.22f, 1.0f), 0.0f, 0.70f);
    addLook("pole", ZNVector4(0.25f, 0.27f, 0.30f, 1.0f), 0.0f, 0.60f);
    addLook("mark", ZNVector4(0.95f, 0.70f, 0.10f, 1.0f), 0.0f, 0.50f);

    // Striped, so that rolling shows.
    MaterialData ball;
    ball.params.roughness = 0.35f;
    ball.params.albedoColor = ZNVector4(1.0f, 1.0f, 1.0f, 1.0f);
    ball.texturePaths[static_cast<size_t>(TextureType::Albedo)] =
        (GetResourcePath() / L"Textures" / L"ball_stripes.png").wstring();
    materials.emplace_back(ZNMaterialFactory::CreatePBRFromData(shader.get(), ball));
    view.SetLook("ball", materials.back().get());

    LoadWorldFile();
}

void FallingBallScene::LoadWorldFile()
{
    ZNSim::WorldDesc desc;
    if (!ZNSim::LoadWorld(GetResourcePath() / L"Worlds" / L"falling_ball.json", desc, loadError))
    {
        // Keep whatever was running, so a typo in the file does not lose the current world.
        ZNLOG_ERROR(LogChannel::Scene, "falling_ball.json: %s", loadError.c_str());
        return;
    }

    const bool   playing = simulation && simulation->IsPlaying();
    const double speed   = simulation ? simulation->GetSpeed() : 1.0;

    simulation = std::make_unique<ZNSim::Simulation>(std::move(desc));
    simulation->AddRule(std::make_unique<ZNSim::PhysicsRule>());
    simulation->SetSpeed(speed);
    if (!playing)
        simulation->Pause();   // starts paused: the scene is loaded long before it is shown

    if (IsActiveScene())
        SceneDebugUI::Get().ClearSelection();   // Build() frees the objects it may point to
    view.Build(simulation->GetWorld());
}

void FallingBallScene::TogglePlay()
{
    if (simulation->IsPlaying()) simulation->Pause();
    else                         simulation->Play();
}

void FallingBallScene::Update(float deltaTime)
{
    if (simulation)
    {
        simulation->Advance(deltaTime);
        view.Sync(*simulation);
    }
    ZNScene::Update(deltaTime);
}

void FallingBallScene::OnKeyboardEvent(const KeyboardEvent& event)
{
    if (!simulation || event.state != KEY_STATE::DOWN)
        return;

    switch (event.type)
    {
    case KEY_TYPE::KEY_P: TogglePlay(); break;
    case KEY_TYPE::KEY_N: simulation->Pause(); simulation->Step(); break;
    case KEY_TYPE::KEY_R: simulation->Reset(); break;
    default: break;
    }
}

void FallingBallScene::RenderForward()
{
    ZNScene::RenderForward();
    if (SceneDebugUI::Get().IsVisible())
        RenderSimulationPanel();
}

void FallingBallScene::RenderSimulationPanel()
{
    // Top-right, beside the engine's GBuffer Preview panel, which fills the height of the edge.
    const ImGuiWindow* gbuffer = ImGui::FindWindowByName("GBuffer Preview");
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    const float right = gbuffer ? gbuffer->Pos.x : vp->WorkPos.x + vp->WorkSize.x;
    ImGui::SetNextWindowPos(ImVec2(right - UILayout::Margin, vp->WorkPos.y + UILayout::Margin),
                            ImGuiCond_Always, ImVec2(1.0f, 0.0f));
    ImGui::SetNextWindowSize(ImVec2(330.0f, 0.0f), ImGuiCond_FirstUseEver);
    ImGui::Begin("Simulation");

    if (simulation)
    {
        if (ImGui::Button(simulation->IsPlaying() ? "Pause (P)" : "Play (P)", ImVec2(100.0f, 0.0f)))
            TogglePlay();
        ImGui::SameLine();
        if (ImGui::Button("Step (N)"))
        {
            simulation->Pause();
            simulation->Step();
        }
        ImGui::SameLine();
        if (ImGui::Button("Reset (R)"))
            simulation->Reset();

        float speed = static_cast<float>(simulation->GetSpeed());
        if (ImGui::SliderFloat("Speed", &speed, 0.01f, 2.0f, "x%.2f", ImGuiSliderFlags_Logarithmic))
            simulation->SetSpeed(speed);

        // Written to both: the running world changes now, and Reset() keeps the new condition.
        float gravity = simulation->GetWorld().GetEnvironment().gravity.y;
        if (ImGui::SliderFloat("Gravity", &gravity, -25.0f, 5.0f, "%.2f m/s2"))
        {
            simulation->GetWorld().GetEnvironment().gravity.y = gravity;
            simulation->GetInitial().environment.gravity.y = gravity;
        }

        ImGui::Separator();
        ImGui::Text("Time    %.3f s  (step %llu)", simulation->GetTime(),
                    static_cast<unsigned long long>(simulation->GetStepCount()));
        if (const ZNSim::Object* ball = simulation->GetWorld().Find("ball"))
        {
            ImGui::Text("Height  %.3f m", ball->pose.position.y);
            ImGui::Text("Speed   %.3f m/s", ball->velocity.Length());
        }
        ImGui::Separator();
    }

    if (ImGui::Button("Reload world file"))
        LoadWorldFile();
    if (!loadError.empty())
        ImGui::TextWrapped("falling_ball.json: %s", loadError.c_str());

    ImGui::End();
}
