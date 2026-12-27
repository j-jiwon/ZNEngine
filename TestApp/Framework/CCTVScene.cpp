#include "CCTVScene.h"
#include "SceneDebugUI.h"
#include "UILayout.h"
#include <imgui.h>
#include <iostream>
#include "ZNFramework/Graphics/Platform/Direct3D12/RenderTexture.h"
#include "ZNFramework/Graphics/Platform/Direct3D12/Material.h"
#include "ZNFramework/Graphics/Platform/Direct3D12/Shader.h"

using namespace ZNFramework;

// Layout (top-down, +Z forward):
//   Player cam  @ (0, 3, -6)  looking +Z
//   Monitored objects near  Z = 1-2
//   TV screen   @ (0, 2.5, 4) facing player (-Z normal)
//   CCTV cam    @ (0, 7, 1.5) pitched -80deg (nearly overhead)

void CCTVScene::Initialize()
{
    defaultShader = Platform::CreateShader();
    defaultShader->Load(GetResourcePath() / L"Shaders" / L"deferred_lighting.hlsli");

    cctvShader = Platform::CreateShader();
    cctvShader->Load(GetResourcePath() / L"Shaders" / L"forward_pbr.hlsli");

    tvUnlitShader = Platform::CreateShader();
    tvUnlitShader->Load(GetResourcePath() / L"Shaders" / L"screen_unlit.hlsli");

    glassShader = Platform::CreateShader();
    glassShader->Load(GetResourcePath() / L"Shaders" / L"forward_lit.hlsli");
    DXGI_FORMAT hdrFormat = DXGI_FORMAT_R16G16B16A16_FLOAT;
    dynamic_cast<Shader*>(tvUnlitShader)->SetRenderTargetFormats(1, &hdrFormat);
    dynamic_cast<Shader*>(glassShader)->SetRenderTargetFormats(1, &hdrFormat);
    glassShader->EnableAlphaBlend();
    glassShader->DisableDepthWrite();

    // --- Player camera --- same room.glb bounds as MirrorBallScene (X:[-1.43,1.43]
    // Y:[0.10,1.87] Z:[-1.55,1.75]), so reuse its camera placement.
    ZNCamera* cam = new ZNCamera();
    cam->SetPosition(ZNVector3(2.636f, 3.195f, -3.519f));
    cam->SetRotation(-20.63f, -41.90f);
    cam->SetMoveSpeed(1.5f);
    SetCamera(cam);

    // --- Directional light ---
    ZNDirectionalLight* dirLight = Platform::CreateDirectionalLight();
    dirLight->SetDirection(ZNVector3(0.3f, -1.0f, 0.5f));
    dirLight->SetIntensity(2.5f);
    dirLight->SetColor(ZNVector3(0.8f, 0.8f, 0.8f));
    dirLight->SetAmbientIntensity(0.8f);
    dirLight->SetShadowFocusPoint(ZNVector3(0.0f, 0.0f, 2.0f));
    dirLight->SetShadowBounds(20.0f, 0.1f, 50.0f);
    SetDirectionalLight(dirLight);

    // --- CCTV infrastructure ---
    cctvRT = new RenderTexture();
    cctvRT->Init(512, 288);

    // Overhead camera: positioned high, pitching sharply down
    cctvCamera = new ZNCamera();
    cctvCamera->SetPosition(ZNVector3(-1.95f, 3.15f, 2.05f));
    cctvCamera->SetRotation(-36.5f, 144.0f); // nearly straight down
    cctvCamera->SetPerspective(3.141592f / 3.0f, 512.0f / 288.0f, 0.1f, 50.0f); // 60deg wide

    // TV screen: CreatePlane is XZ; after -90°X rotation X=width, Z(local)=height(world)
    tvMat = ZNMaterialFactory::CreatePBR(tvUnlitShader,
        ZNVector4(1.0f, 1.0f, 1.0f, 1.0f), 0.0f, 1.0f);
    static_cast<Material*>(tvMat)->SetAlbedoSRVHandle(cctvRT->GetSRVCpuHandle());

    tvScreen = new ZNGameObject();
    tvScreen->SetMesh(ZNMeshFactory::CreatePlane(0.5f));
    tvScreen->GetMesh()->SetMaterial(tvMat);
    tvScreen->SetMaterial(tvMat);
    tvScreen->SetName("TV Screen");
    tvScreen->SetTag("TV");
    tvScreen->GetTransform().position = ZNVector3(1.03f, 1.27f, 2.21f);
    tvScreen->GetTransform().scale    = ZNVector3(1.016f, 0.008f, 0.567f); // 16:9
    tvScreen->GetTransform().rotation = ZNVector3(-90.0f, 0.0f, 0.0f);
    tvScreen->SetCastShadow(false);
    AddForwardGameObject(tvScreen);

    // Register CCTV camera for SceneDebugUI's common camera indicator
    RegisterDebugCamera(cctvCamera, "CCTV Overhead");

    room = SceneModels::AddRoom(*this, defaultShader, glassShader, false);

    // Auto-render: all scene gameObjects use their own material params through cctvShader.
    // No manual per-object CCTV material needed.
    AddOffscreenCamera(cctvCamera, cctvRT, "CCTV_Room", cctvShader);
}

void CCTVScene::Update(float deltaTime)
{
    ZNScene::Update(deltaTime);
}

void CCTVScene::Render()
{
    auto& sel = SceneDebugUI::Get().GetSelection();
    void* selPtr = (sel.type == SceneDebugUI::SelectionType::GameObject) ? sel.ptr : nullptr;
    ZNGraphicsContext::GetInstance().GetCommandQueue()->SetWireframeSelectedObject(selPtr);

    ZNScene::Render();
}

void CCTVScene::RenderForward()
{
    ZNScene::RenderForward();

    // Cameras + Room Model in Outliner
    SceneDebugUI::Get().onOutlinerExtras = [this]() {
        auto& sel = SceneDebugUI::Get().GetSelection();

        if (ImGui::TreeNodeEx("Cameras", ImGuiTreeNodeFlags_DefaultOpen))
        {
            bool isSel = (sel.type == SceneDebugUI::SelectionType::Custom && sel.ptr == cctvCamera);
            if (ImGui::Selectable("CCTV Overhead", isSel))
            {
                sel.type = SceneDebugUI::SelectionType::Custom;
                sel.ptr  = cctvCamera;
            }
            ImGui::TreePop();
        }

        if (!room.objects.empty())
        {
            std::string label = "Room Model (" + std::to_string(room.objects.size()) + ")";
            if (ImGui::TreeNodeEx(label.c_str(), ImGuiTreeNodeFlags_None))
            {
                for (auto* obj : room.objects)
                {
                    bool isSel = (sel.type == SceneDebugUI::SelectionType::GameObject && sel.ptr == obj);
                    if (ImGui::Selectable(obj->GetName().c_str(), isSel))
                    {
                        sel.type = SceneDebugUI::SelectionType::GameObject;
                        sel.ptr  = obj;
                    }
                }
                ImGui::TreePop();
            }
        }
    };

    // Inspector for CCTV overhead camera
    SceneDebugUI::Get().onInspectorExtras = [this](void* ptr) {
        ZNCamera* cam = static_cast<ZNCamera*>(ptr);
        ImGui::Text("Camera: CCTV Overhead");
        ZNVector3 camPos = cam->GetPosition();
        float posArr[3] = { camPos.x, camPos.y, camPos.z };
        UILayout::Label("Position");
        if (ImGui::DragFloat3("##Position", posArr, 0.05f, 0.0f, 0.0f, "%.2f"))
            cam->SetPosition(ZNVector3(posArr[0], posArr[1], posArr[2]));
        const float RAD_TO_DEG = 180.0f / 3.14159265f;
        float pitchDeg = cam->GetPitch() * RAD_TO_DEG;
        float yawDeg   = cam->GetYaw()   * RAD_TO_DEG;
        float rot[2]   = { pitchDeg, yawDeg };
        UILayout::Label("Pitch, yaw");
        if (ImGui::DragFloat2("##Rotation", rot, 0.5f, -180.0f, 180.0f, "%.1f"))
            cam->SetRotation(rot[0], rot[1]);
    };

    if (!SceneDebugUI::Get().IsVisible()) return;

    // Scene-specific Debug panel extras: room mesh count info
    if (!room.objects.empty())
    {
        SceneDebugUI::Get().onDebugExtras = [this]() {
            ImGui::Text("Room: %d meshes", (int)room.objects.size());
        };
    }
    else
    {
        SceneDebugUI::Get().onDebugExtras = nullptr;
    }
}
