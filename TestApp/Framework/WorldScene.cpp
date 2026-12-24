#include "WorldScene.h"
#include "SceneDebugUI.h"
#include "UILayout.h"
#include "ZNSim/WorldFile.h"
#include <imgui.h>
#include <imgui_internal.h>

using namespace ZNFramework;

WorldScene::WorldScene(std::string worldFile)
    : worldFile(std::move(worldFile)), view(*this)
{
    shader.reset(Platform::CreateShader());
    shader->Load(GetResourcePath() / L"Shaders" / L"deferred_lighting.hlsli");
}

WorldScene::~WorldScene() = default;

void WorldScene::AddLook(const char* look, ZNVector4 color, float roughness, float metallic)
{
    materials.emplace_back(ZNMaterialFactory::CreatePBR(shader.get(), color, metallic, roughness));
    view.SetLook(look, materials.back().get());
}

void WorldScene::AddBallLook(const char* look)
{
    MaterialData ball;
    ball.params.roughness = 0.35f;
    ball.params.albedoColor = ZNVector4(1.0f, 1.0f, 1.0f, 1.0f);
    ball.texturePaths[static_cast<size_t>(TextureType::Albedo)] =
        (GetResourcePath() / L"Textures" / L"ball_stripes.png").wstring();
    materials.emplace_back(ZNMaterialFactory::CreatePBRFromData(shader.get(), ball));
    view.SetLook(look, materials.back().get());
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

    const bool   playing = simulation && simulation->IsPlaying();
    const double speed   = simulation ? simulation->GetSpeed() : 1.0;

    simulation = std::make_unique<ZNSim::Simulation>(std::move(desc));
    AddRules(*simulation);
    simulation->SetSpeed(speed);
    if (!playing)
        simulation->Pause();   // starts paused: the scene is loaded long before it is shown

    if (IsActiveScene())
        SceneDebugUI::Get().ClearSelection();   // Build() frees the objects it may point to
    view.Build(simulation->GetWorld());
}

void WorldScene::TogglePlay()
{
    if (simulation->IsPlaying()) simulation->Pause();
    else                         simulation->Play();
}

void WorldScene::Update(float deltaTime)
{
    if (simulation)
    {
        simulation->Advance(deltaTime);
        view.Sync(*simulation);
    }
    ZNScene::Update(deltaTime);
}

void WorldScene::OnKeyboardEvent(const KeyboardEvent& event)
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

void WorldScene::RenderForward()
{
    ZNScene::RenderForward();
    if (SceneDebugUI::Get().IsVisible())
        RenderSimulationPanel();
}

void WorldScene::RenderSimulationPanel()
{
    // Top-right, beside the engine's GBuffer Preview panel, which fills the height of the edge.
    const ImGuiWindow* gbuffer = ImGui::FindWindowByName("GBuffer Preview");
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    const float right = gbuffer ? gbuffer->Pos.x : vp->WorkPos.x + vp->WorkSize.x;
    ImGui::SetNextWindowPos(ImVec2(right - UILayout::Margin, vp->WorkPos.y + UILayout::Margin),
                            ImGuiCond_Always, ImVec2(1.0f, 0.0f));
    ImGui::Begin("Simulation", nullptr, ImGuiWindowFlags_AlwaysAutoResize);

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

        ImGui::Separator();
        ImGui::Text("Time    %.3f s  (step %llu)", simulation->GetTime(),
                    static_cast<unsigned long long>(simulation->GetStepCount()));
        RenderPanelControls(*simulation);
        ImGui::Separator();
    }

    if (ImGui::Button("Reload world file"))
        LoadWorldFile();
    if (!loadError.empty())
        ImGui::TextWrapped("%s: %s", worldFile.c_str(), loadError.c_str());

    ImGui::End();
}
