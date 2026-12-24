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
    const auto loadSeeThrough = [](const wchar_t* file) {
        ZNShader* loaded = Platform::CreateShader();
        loaded->Load(GetResourcePath() / L"Shaders" / file);
        loaded->TargetSceneColor();
        loaded->EnableAlphaBlend();
        loaded->DisableDepthWrite();
        return loaded;
    };
    volumeShader.reset(loadSeeThrough(L"volume.hlsli"));
    waterShader.reset(loadSeeThrough(L"water.hlsli"));
}

WorldScene::~WorldScene() = default;

void WorldScene::AddLook(const char* look, ZNVector4 color, float roughness, float metallic)
{
    materials.emplace_back(ZNMaterialFactory::CreatePBR(shader.get(), color, metallic, roughness));
    view.SetLook(look, materials.back().get());
}

void WorldScene::AddVolumeLook(const char* look, ZNVector4 color)
{
    materials.emplace_back(ZNMaterialFactory::CreatePBR(volumeShader.get(), color));
    view.SetLook(look, materials.back().get());
}

void WorldScene::AddWaterLook(const char* look, ZNVector4 color)
{
    materials.emplace_back(ZNMaterialFactory::CreatePBR(waterShader.get(), color));
    view.SetLook(look, materials.back().get());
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

// Each volume on or off, and the values it sets in the world file.
void WorldScene::RenderVolumeControls()
{
    std::vector<ZNSim::Volume>& volumes = simulation->GetWorld().GetVolumes();
    for (size_t i = 0; i < volumes.size(); ++i)
    {
        ZNSim::Volume& volume = volumes[i];
        ImGui::PushID(static_cast<int>(i));
        ImGui::Separator();
        bool changed = ImGui::Checkbox(volume.name.c_str(), &volume.on);
        ImGui::BeginDisabled(!volume.on);
        if (volume.gravity)
            changed |= ImGui::DragFloat3("Gravity", &volume.gravity->x, 0.1f, -200.0f, 200.0f, "%.1f");
        if (volume.density)
            changed |= ImGui::SliderFloat("Density", &*volume.density, 0.0f, 8000.0f, "%.0f kg/m3", ImGuiSliderFlags_AlwaysClamp);
        if (volume.viscosity)
            changed |= ImGui::SliderFloat("Viscosity", &*volume.viscosity, 0.0f, 5000.0f, "%.3f Pa s",
                                          ImGuiSliderFlags_Logarithmic | ImGuiSliderFlags_AlwaysClamp);
        ImGui::EndDisabled();
        if (changed)
            simulation->GetInitial().volumes[i] = volume;   // so that Reset() keeps it
        ImGui::PopID();
    }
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
        RenderVolumeControls();
        ImGui::Separator();
    }

    if (ImGui::Button("Reload world file"))
        LoadWorldFile();
    if (!loadError.empty())
        ImGui::TextWrapped("%s: %s", worldFile.c_str(), loadError.c_str());

    ImGui::End();
}
