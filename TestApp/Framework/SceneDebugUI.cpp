#include "SceneDebugUI.h"
#include "SceneManager.h"
#include "UILayout.h"
#include <ZNFramework.h>
#include <ZNFramework/ZNLog.h>
#include <ZNFramework/Graphics/ZNLight.h>
#include <ZNFramework/Graphics/Platform/Direct3D12/Shader.h>
#include <imgui.h>
#include <Windows.h>
#include <algorithm>
#include <cmath>
#include <functional>

using namespace ZNFramework;

static constexpr float kPI = 3.14159265f;

SceneDebugUI::SceneDebugUI()
    : lastTime(Clock::now())
{
}

SceneDebugUI::~SceneDebugUI()
{
    ClearDebugEntries();
    delete dbgSolidShader;
    delete dbgAlphaShader;
}

void SceneDebugUI::ClearDebugEntries()
{
    // Indicators are owned solely here (never adopted into the scene pool), and ZNGameObject owns
    // neither its mesh nor its material — so each must be freed explicitly or it leaks on every
    // scene switch. Safe to delete now: with no frame pipelining, the previous frame's GPU work has
    // already completed (RenderEnd WaitSync), so nothing in flight still references these buffers.
    for (auto& e : spotEntries)
    {
        if (e.marker) delete e.marker->GetMesh();
        if (e.cone)   delete e.cone->GetMesh();
        delete e.markerMat;
        delete e.coneMat;
        delete e.marker;
        delete e.cone;
    }
    spotEntries.clear();

    for (auto& e : camEntries)
    {
        if (e.marker) delete e.marker->GetMesh();
        if (e.lens)   delete e.lens->GetMesh();
        delete e.mat;   // shared by marker + lens — deleted once
        delete e.marker;
        delete e.lens;
    }
    camEntries.clear();
}

// ---------------------------------------------------------------------------
// Debug overlay helpers
// ---------------------------------------------------------------------------

void SceneDebugUI::EnsureDebugShaders()
{
    if (dbgSolidShader && dbgAlphaShader) return;

    DXGI_FORMAT hdrFormat = DXGI_FORMAT_R16G16B16A16_FLOAT;

    if (!dbgSolidShader) {
        dbgSolidShader = Platform::CreateShader();
        dbgSolidShader->Load(GetResourcePath() / L"Shaders" / L"forward_unlit.hlsli");
        dynamic_cast<Shader*>(dbgSolidShader)->SetRenderTargetFormats(1, &hdrFormat);
    }
    if (!dbgAlphaShader) {
        dbgAlphaShader = Platform::CreateShader();
        dbgAlphaShader->Load(GetResourcePath() / L"Shaders" / L"forward_unlit.hlsli");
        dynamic_cast<Shader*>(dbgAlphaShader)->SetRenderTargetFormats(1, &hdrFormat);
        dbgAlphaShader->EnableAlphaBlend();
        dbgAlphaShader->DisableDepthWrite();
    }
}

void SceneDebugUI::OnSceneChanged(ZNScene* scene)
{
    // Free the previous scene's indicators before rebuilding (see ClearDebugEntries).
    ClearDebugEntries();
    showSpotIndicators = false;
    showCamIndicators  = false;
    trackedScene       = scene;

    if (!scene) return;
    EnsureDebugShaders();

    // Colour palette for spotlight indicators (cycles if >8 lights)
    static const ZNVector4 kPalette[] = {
        ZNVector4(1.f, 0.4f, 0.4f, 1.f),
        ZNVector4(0.4f, 1.f, 0.4f, 1.f),
        ZNVector4(0.4f, 0.6f, 1.f, 1.f),
        ZNVector4(1.f, 1.f, 0.3f, 1.f),
        ZNVector4(0.3f, 1.f, 1.f, 1.f),
        ZNVector4(1.f, 0.4f, 1.f, 1.f),
        ZNVector4(1.f, 0.7f, 0.2f, 1.f),
        ZNVector4(0.7f, 0.3f, 1.f, 1.f),
    };

    const auto& spots = scene->GetSpotLights();
    for (int i = 0; i < (int)spots.size(); ++i)
    {
        ZNSpotLight* light = spots[i];
        ZNVector4 col = kPalette[i % 8];
        float outerAngle = light->GetOuterCutoffAngle();
        ZNVector3 pos    = light->GetPosition();
        ZNVector3 dir    = light->GetDirection();

        SpotEntry e;
        e.light          = light;
        e.initOuterAngle = outerAngle;

        e.markerMat = ZNMaterialFactory::CreatePBR(dbgSolidShader,
            ZNVector4(col.x, col.y, col.z, 1.f), 0.f, 1.f);
        e.marker = new ZNGameObject();
        e.marker->SetMesh(ZNMeshFactory::CreateCube(0.1f));
        e.marker->GetMesh()->SetMaterial(e.markerMat);
        e.marker->SetMaterial(e.markerMat);
        e.marker->GetTransform().position = pos;
        e.marker->SetCastShadow(false);

        e.coneMat = ZNMaterialFactory::CreatePBR(dbgAlphaShader,
            ZNVector4(col.x, col.y, col.z, 0.2f), 0.f, 1.f);
        e.cone = new ZNGameObject();
        e.cone->SetMesh(ZNMeshFactory::CreateConeFromApex(outerAngle, 5.f, 32));
        e.cone->GetMesh()->SetMaterial(e.coneMat);
        e.cone->SetMaterial(e.coneMat);
        e.cone->GetTransform().position = pos;
        float zRot = atan2f(-dir.x, -dir.y) * 180.f / kPI;
        float xRot = asinf((std::max)(-1.f, (std::min)(1.f, dir.z))) * 180.f / kPI;
        e.cone->GetTransform().rotation = ZNVector3(xRot, 0.f, zRot);
        e.cone->SetCastShadow(false);

        spotEntries.push_back(std::move(e));
    }

    // Camera indicators
    static const ZNVector4 kCamCol(0.f, 0.9f, 1.f, 1.f); // cyan
    for (const auto& dc : scene->GetDebugCameras())
    {
        ZNCamera* cam = dc.cam;
        CamEntry e;
        e.cam  = cam;
        e.name = dc.name;

        e.mat = ZNMaterialFactory::CreatePBR(dbgSolidShader, kCamCol, 0.f, 1.f);

        e.marker = new ZNGameObject();
        e.marker->SetMesh(ZNMeshFactory::CreateCube(0.12f));
        e.marker->GetMesh()->SetMaterial(e.mat);
        e.marker->SetMaterial(e.mat);
        e.marker->GetTransform().position = cam->GetPosition();
        e.marker->SetCastShadow(false);

        e.lens = new ZNGameObject();
        e.lens->SetMesh(ZNMeshFactory::CreateCube(0.06f));
        e.lens->GetMesh()->SetMaterial(e.mat);
        e.lens->SetMaterial(e.mat);
        e.lens->GetTransform().position = cam->GetPosition() + cam->GetForward() * 0.3f;
        e.lens->SetCastShadow(false);

        camEntries.push_back(std::move(e));
    }
}

void SceneDebugUI::UpdateDebugEntries()
{
    for (auto& e : spotEntries)
    {
        if (!e.light || !e.marker) continue;
        ZNVector3 pos = e.light->GetPosition();
        ZNVector3 dir = e.light->GetDirection();

        e.marker->GetTransform().position = pos;

        if (e.cone)
        {
            e.cone->GetTransform().position = pos;

            // Direction → cone rotation (same formula as manual setup)
            float zRot = atan2f(-dir.x, -dir.y) * 180.f / kPI;
            float xRot = asinf((std::max)(-1.f, (std::min)(1.f, dir.z))) * 180.f / kPI;
            e.cone->GetTransform().rotation = ZNVector3(xRot, 0.f, zRot);

            // Scale cone XZ to reflect current outer angle change (no mesh rebuild needed)
            float currOuter = e.light->GetOuterCutoffAngle();
            if (e.initOuterAngle > 0.01f && currOuter > 0.01f)
            {
                float scaleXZ = tanf(currOuter * kPI / 180.f) /
                                tanf(e.initOuterAngle * kPI / 180.f);
                e.cone->GetTransform().scale = ZNVector3(scaleXZ, 1.f, scaleXZ);
            }
        }
    }

    for (auto& e : camEntries)
    {
        if (!e.cam || !e.marker) continue;
        ZNVector3 pos = e.cam->GetPosition();
        ZNVector3 fwd = e.cam->GetForward();
        e.marker->GetTransform().position = pos;
        if (e.lens)
            e.lens->GetTransform().position = pos + fwd * 0.3f;
    }
}

void SceneDebugUI::RenderDebugEntries()
{
    if (showSpotIndicators)
    {
        for (auto& e : spotEntries)
        {
            if (e.marker) e.marker->Render();
            if (e.cone)   e.cone->Render();
        }
    }
    if (showCamIndicators)
    {
        for (auto& e : camEntries)
        {
            if (e.marker) e.marker->Render();
            if (e.lens)   e.lens->Render();
        }
    }
}

void SceneDebugUI::RenderDebugPanel(ZNScene* scene)
{
    if (!visible) return;

    ZNCommandQueue* cq = ZNGraphicsContext::GetInstance().GetCommandQueue();
    // Top bar, right of the Scenes panel. Width fixed to the shared panel width; auto-fit height
    // so added rows (camera info/sliders, scene extras) are never clipped by a stale imgui.ini size.
    ImGui::SetNextWindowPos(ImVec2(UILayout::DebugX, UILayout::DebugY), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize(ImVec2(UILayout::PanelWidth, 0.f), ImGuiCond_FirstUseEver);
    ImGui::Begin("Debug");

    // Wireframe (common to all scenes)
    bool wireframe = (cq->GetViewMode() == ViewMode::Wireframe);
    if (ImGui::Checkbox("Wireframe", &wireframe))
        cq->SetViewMode(wireframe ? ViewMode::Wireframe : ViewMode::Lit);

    // Needed to measure how fast a frame can be: without tearing the monitor limits the frame rate.
    ImGui::SameLine();
    bool tearing = ZNGraphicsContext::GetInstance().IsTearingAllowed();
    if (ImGui::Checkbox("Allow Tearing", &tearing))
        ZNGraphicsContext::GetInstance().SetTearingAllowed(tearing);

    // Instanced draws (common to all scenes). Off = every object issues its own draw, i.e. the
    // pre-instancing behaviour, so the Stats panel's Draw Calls / frame time can be read before and
    // after on an otherwise identical frame. Forced off in wireframe, which needs per-object
    // material overrides for the selection highlight (see ZNScene::InstancingUsable).
    ZNGraphicsContext& gctx = ZNGraphicsContext::GetInstance();
    bool instanced = gctx.IsInstancingEnabled();
    ImGui::BeginDisabled(wireframe);
    if (ImGui::Checkbox("Instanced Draws", &instanced))
        gctx.SetInstancingEnabled(instanced);
    ImGui::EndDisabled();

    // Spotlight indicators (shown only when scene has spotlights)
    if (!spotEntries.empty())
        ImGui::Checkbox("Spotlight Indicators", &showSpotIndicators);

    // Camera indicators (shown only when scene has registered debug cameras)
    if (!camEntries.empty())
        ImGui::Checkbox("Camera Indicators", &showCamIndicators);

    // Bloom — bright-pass cutoff + how much of the chain is added back before ACES. Edited on
    // the scene, not the CommandQueue, since the grade is per-scene (see ZNScene::SetBloom).
    if (scene && cq->HasBloomControls())
    {
        ImGui::Separator();
        ImGui::Text("Bloom");
        float threshold = scene->GetBloomThreshold();
        float intensity = scene->GetBloomIntensity();
        bool  changed   = false;
        if (ImGui::SliderFloat("Thresh.", &threshold, 0.f, 5.f)) changed = true;
        if (ImGui::SliderFloat("Amount",  &intensity, 0.f, 2.f)) changed = true;
        if (changed)
            scene->SetBloom(threshold, intensity);
    }

    // Camera — read-out (Pos/Rot moved here from Stats) + runtime tuning of the frame-based movement.
    if (scene && scene->GetCamera())
    {
        ZNCamera* cam = scene->GetCamera();
        ImGui::Separator();
        ImGui::Text("Camera");

        ZNVector3 camPos = cam->GetPosition();
        const float RAD_TO_DEG = 180.0f / 3.14159265f;
        float pitchDeg = cam->GetPitch() * RAD_TO_DEG;
        float yawDeg   = cam->GetYaw()   * RAD_TO_DEG;
        ImGui::Text("Pos  %.2f, %.2f, %.2f", camPos.x, camPos.y, camPos.z);
        ImGui::Text("Rot  pitch %.1f, yaw %.1f", pitchDeg, yawDeg);
        if (ImGui::Button("Copy as code", ImVec2(-1, 0)))
        {
            char buf[256];
            snprintf(buf, sizeof(buf),
                "cam->SetPosition(ZNVector3(%.3ff, %.3ff, %.3ff));\ncam->SetRotation(%.2ff, %.2ff);",
                camPos.x, camPos.y, camPos.z, pitchDeg, yawDeg);
            ImGui::SetClipboardText(buf);
        }

        CameraControlConfig& cfg = cam->ControlConfig();
        // Short labels so they aren't clipped at the uniform panel width.
        ImGui::SliderFloat("Speed", &cfg.moveSpeed,   0.1f, 20.0f);
        ImGui::SliderFloat("Sens.", &cfg.sensitivity, 0.0005f, 0.01f, "%.4f");
    }

    // Scene-specific extras (grid toggle, turntable, etc.)
    if (onDebugExtras)
    {
        ImGui::Separator();
        onDebugExtras();
    }

    ImGui::End();
}

void SceneDebugUI::RenderLogPanel()
{
    ZNLog& log = ZNLog::Get();

    // Default: bottom-left, wide + short (a console strip). Movable/resizable afterwards.
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(
        ImVec2(vp->WorkPos.x + UILayout::Margin,
               vp->WorkPos.y + vp->WorkSize.y - 210.f - UILayout::Margin), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize(ImVec2(UILayout::PanelWidth * 2.6f, 210.f), ImGuiCond_FirstUseEver);
    ImGui::Begin("Log");

    // Level threshold (channels below it are dropped at the source).
    const char* levels[] = { "Trace", "Info", "Warn", "Error" };
    int lvl = static_cast<int>(log.GetMinLevel());
    ImGui::SetNextItemWidth(80.f);
    if (ImGui::Combo("##level", &lvl, levels, IM_ARRAYSIZE(levels)))
        log.SetMinLevel(static_cast<LogLevel>(lvl));

    // Per-channel on/off.
    for (int i = 0; i < ZNLog::ChannelCount; ++i)
    {
        LogChannel ch = static_cast<LogChannel>(i);
        bool on = log.IsChannelEnabled(ch);
        ImGui::SameLine();
        if (ImGui::Checkbox(ZNLog::ChannelName(ch), &on))
            log.SetChannelEnabled(ch, on);
    }

    ImGui::SameLine(); if (ImGui::Button("Clear")) log.Clear();
    ImGui::SameLine(); const bool doCopy = ImGui::Button("Copy");
    ImGui::SameLine(); ImGui::Checkbox("Auto", &logAutoScroll);
    ImGui::Separator();

    ImGui::BeginChild("log_scroll", ImVec2(0, 0), false, ImGuiWindowFlags_HorizontalScrollbar);
    if (doCopy) ImGui::LogToClipboard();
    for (const auto& e : log.Entries())
    {
        ImVec4 col;
        switch (e.level)
        {
        case LogLevel::Trace: col = ImVec4(0.55f, 0.55f, 0.55f, 1.f); break;
        case LogLevel::Warn:  col = ImVec4(0.95f, 0.80f, 0.20f, 1.f); break;
        case LogLevel::Error: col = ImVec4(0.96f, 0.35f, 0.30f, 1.f); break;
        default:              col = ImVec4(0.85f, 0.85f, 0.85f, 1.f); break;
        }
        char buf[1280];
        snprintf(buf, sizeof(buf), "[%llu][%s][%s] %s",
            static_cast<unsigned long long>(e.frame), ZNLog::ChannelName(e.channel),
            ZNLog::LevelName(e.level), e.text.c_str());
        ImGui::PushStyleColor(ImGuiCol_Text, col);
        ImGui::TextUnformatted(buf);
        ImGui::PopStyleColor();
    }
    if (doCopy) ImGui::LogFinish();
    if (logAutoScroll && ImGui::GetScrollY() >= ImGui::GetScrollMaxY())
        ImGui::SetScrollHereY(1.0f);
    ImGui::EndChild();

    ImGui::End();
}

// ---------------------------------------------------------------------------
// Main render
// ---------------------------------------------------------------------------

void SceneDebugUI::Render(ZNScene* scene)
{
    // Tick timing (always, so FPS stays accurate even when UI is hidden)
    auto now = Clock::now();
    float dt = std::chrono::duration<float>(now - lastTime).count();
    lastTime = now;

    fpsAccum  += dt;
    fpsFrames += 1;
    if (fpsAccum >= 0.5f)
    {
        fpsDisplay = fpsFrames / fpsAccum;
        fpsAccum   = 0.0f;
        fpsFrames  = 0;

        FILETIME idle, kernel, user;
        if (GetSystemTimes(&idle, &kernel, &user))
        {
            auto toU64 = [](const FILETIME& ft) -> unsigned long long {
                return (static_cast<unsigned long long>(ft.dwHighDateTime) << 32) | ft.dwLowDateTime;
            };
            unsigned long long idleU   = toU64(idle);
            unsigned long long kernelU = toU64(kernel);
            unsigned long long userU   = toU64(user);
            unsigned long long idleDelta  = idleU   - prevIdle;
            unsigned long long totalDelta = (kernelU - prevKernel) + (userU - prevUser);
            if (totalDelta > 0)
                cpuUsage = (1.f - float(idleDelta) / totalDelta) * 100.f;
            prevIdle   = idleU;
            prevKernel = kernelU;
            prevUser   = userU;
        }
    }

    // Detect scene change → rebuild debug overlay entries
    if (scene != trackedScene)
        OnSceneChanged(scene);

    // Update indicator positions/rotations/scales every frame
    UpdateDebugEntries();

    // Render indicator game objects directly (forward pass context is active)
    RenderDebugEntries();

    // Mirror visibility onto ZNGraphicsContext so the engine-drawn GBuffer preview hides with us.
    ZNGraphicsContext::GetInstance().SetDebugOverlayVisible(visible);

    if (!visible) return;

    // --- Stats ---
    const float cpuMs        = fpsDisplay > 0.f ? 1000.f / fpsDisplay : 0.f;
    const float gpuMs        = ZNGraphicsContext::GetInstance().GetCommandQueue()
                             ? ZNGraphicsContext::GetInstance().GetCommandQueue()->GetGpuFrameTimeMs()
                             : 0.f;
    const float gpuMemUsedMB = ZNGraphicsContext::GetInstance().GetDevice()
                             ? ZNGraphicsContext::GetInstance().GetDevice()->GetGpuMemoryUsageMB()
                             : 0.f;
    const float gpuMemBudgMB = ZNGraphicsContext::GetInstance().GetDevice()
                             ? ZNGraphicsContext::GetInstance().GetDevice()->GetGpuMemoryBudgetMB()
                             : 0.f;

    int totalObjs = 0, visibleObjs = 0;
    if (scene)
    {
        for (auto* o : scene->GetGameObjects())
        {
            ++totalObjs;
            if (o->IsVisible()) ++visibleObjs;
        }
    }

    // --- Stats (left column, top) ---
    ImGui::SetNextWindowPos(ImVec2(UILayout::StatsX, UILayout::StatsY), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize(ImVec2(UILayout::PanelWidth, 0.f), ImGuiCond_FirstUseEver);
    ImGui::Begin("Stats");

    ImGui::Text("FPS        %.1f",  fpsDisplay);
    ImGui::Text("CPU        %.2f ms", cpuMs);
    ImGui::Text("CPU Use    %.1f%%", cpuUsage);
    ImGui::Text("GPU        %.2f ms", gpuMs);
    if (ImGui::TreeNode("GPU Passes"))
    {
        ZNCommandQueue* cmdQueue = ZNGraphicsContext::GetInstance().GetCommandQueue();
        if (cmdQueue)
        {
            for (const GpuPassTiming& pass : cmdQueue->GetGpuPassTimings())
                ImGui::Text("%-22s %.3f ms", pass.name.c_str(), pass.ms);
        }
        ImGui::TreePop();
    }
    ImGui::Separator();
    ImGui::Text("Draw Calls %d",    ZNGameObject::GetLastFrameDrawCalls());
    ImGui::Text("Objects    %d / %d", visibleObjs, totalObjs);
    ImGui::Separator();
    ImGui::Text("GPU Mem    %.0f / %.0f MB", gpuMemUsedMB, gpuMemBudgMB);
    ImGui::Text("Triangles  %d",    ZNGameObject::GetLastFrameTriangles());
    ImGui::Text("Vertices   %d",    ZNGameObject::GetLastFrameVertices());
    // (Cam Pos/Rot moved to the Debug panel's Camera section.)

    ImGui::End();

    // --- Outliner + Inspector (left column, below Stats; merged into one panel) ---
    ImGui::SetNextWindowPos(ImVec2(UILayout::OutlinerX, UILayout::OutlinerY), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize(ImVec2(UILayout::PanelWidth, UILayout::OutlinerHeight), ImGuiCond_FirstUseEver);
    ImGui::Begin("Outliner");

    // Hierarchy lives in a fixed-height scrollable region so the Inspector below it stays visible
    // no matter how many objects the scene has.
    ImGui::BeginChild("Hierarchy", ImVec2(0.f, UILayout::HierarchyHeight), true /*border*/);

    if (ImGui::TreeNodeEx("GameObjects", ImGuiTreeNodeFlags_DefaultOpen))
    {
        if (scene)
        {
            auto selectObj = [&](ZNGameObject* obj) {
                selection.type = SelectionType::GameObject;
                selection.ptr  = obj;
            };

            // Recursive node drawer: parents become collapsible tree nodes, leaves are selectable.
            std::function<void(ZNGameObject*)> drawNode = [&](ZNGameObject* obj) {
                if (obj->GetTag() == "Debug") return;
                bool isSelected = (selection.type == SelectionType::GameObject && selection.ptr == obj);

                // Distinct ImGui id per object so same-named objects don't collide (label = id).
                ImGui::PushID(obj);
                if (obj->HasChildren())
                {
                    ImGuiTreeNodeFlags flags = ImGuiTreeNodeFlags_OpenOnArrow
                                             | ImGuiTreeNodeFlags_SpanAvailWidth;
                    if (isSelected) flags |= ImGuiTreeNodeFlags_Selected;
                    bool open = ImGui::TreeNodeEx(obj->GetName().c_str(), flags);
                    if (ImGui::IsItemClicked() && !ImGui::IsItemToggledOpen())
                        selectObj(obj);
                    if (open)
                    {
                        for (auto* child : obj->GetChildren())
                            drawNode(child);
                        ImGui::TreePop();
                    }
                }
                else
                {
                    if (ImGui::Selectable(obj->GetName().c_str(), isSelected))
                        selectObj(obj);
                }
                ImGui::PopID();
            };

            // Enter only from root-level nodes; children are reached via recursion, so nothing
            // is listed twice even though child parts also live in the flat render lists.
            // Legacy hide of flat "Room" parts stays at the TOP level only — un-converted scenes
            // (e.g. CCTVScene, which groups Room via its own Outliner extra) keep their behavior,
            // while a converted model root is untagged and shows its parts under the tree.
            auto drawTop = [&](ZNGameObject* obj) {
                if (!obj->IsRootLevel()) return;
                const auto& tag = obj->GetTag();
                if (tag == "Debug" || tag == "Room" || tag == "Lane") return;  // decorative scenery
                drawNode(obj);
            };
            for (auto* obj : scene->GetGameObjects())        drawTop(obj);
            for (auto* obj : scene->GetForwardGameObjects()) drawTop(obj);
        }
        ImGui::TreePop();
    }

    if (onOutlinerExtras)
        onOutlinerExtras();

    if (ImGui::TreeNodeEx("Lights", ImGuiTreeNodeFlags_DefaultOpen))
    {
        if (scene)
        {
            const auto& spots = scene->GetSpotLights();
            for (int i = 0; i < (int)spots.size(); ++i)
            {
                std::string label = "SpotLight " + std::to_string(i);
                bool isSelected = (selection.type == SelectionType::SpotLight && selection.ptr == spots[i]);
                if (ImGui::Selectable(label.c_str(), isSelected))
                {
                    selection.type = SelectionType::SpotLight;
                    selection.ptr  = spots[i];
                }
            }
            const auto& points = scene->GetPointLights();
            for (int i = 0; i < (int)points.size(); ++i)
            {
                std::string label = "PointLight " + std::to_string(i);
                bool isSelected = (selection.type == SelectionType::PointLight && selection.ptr == points[i]);
                if (ImGui::Selectable(label.c_str(), isSelected))
                {
                    selection.type = SelectionType::PointLight;
                    selection.ptr  = points[i];
                }
            }
            ZNDirectionalLight* dl = scene->GetDirectionalLight();
            if (dl)
            {
                bool isSelected = (selection.type == SelectionType::DirectionalLight && selection.ptr == dl);
                if (ImGui::Selectable("DirectionalLight", isSelected))
                {
                    selection.type = SelectionType::DirectionalLight;
                    selection.ptr  = dl;
                }
            }
        }
        ImGui::TreePop();
    }

    ImGui::EndChild(); // end the Hierarchy scroll region

    // Inspector section — details of the current Outliner selection, in the same panel.
    ImGui::Separator();
    ImGui::TextDisabled("INSPECTOR");
    ImGui::Separator();

    switch (selection.type)
    {
    case SelectionType::GameObject:
    {
        ZNGameObject* obj = static_cast<ZNGameObject*>(selection.ptr);
        ImGui::Text("GameObject: %s", obj->GetName().c_str());
        ImGui::Separator();
        ImGui::Text("Transform");
        Transform& t = obj->GetTransform();
        float pos[3] = { t.position.x, t.position.y, t.position.z };
        if (ImGui::DragFloat3("Position", pos, 0.01f))
            t.position = ZNVector3(pos[0], pos[1], pos[2]);
        float rot[3] = { t.rotation.x, t.rotation.y, t.rotation.z };
        if (ImGui::DragFloat3("Rotation", rot, 0.5f))
            t.rotation = ZNVector3(rot[0], rot[1], rot[2]);
        float sc[3] = { t.scale.x, t.scale.y, t.scale.z };
        if (ImGui::DragFloat3("Scale", sc, 0.001f, 0.001f, 100.f))
            t.scale = ZNVector3(sc[0], sc[1], sc[2]);
        ZNMaterial* mat = obj->GetMaterial();
        if (mat)
        {
            ImGui::Separator();
            ImGui::Text("Material");
            MaterialParams p = mat->GetParams();
            bool changed = false;
            float col[4] = { p.albedoColor.x, p.albedoColor.y, p.albedoColor.z, p.albedoColor.w };
            if (ImGui::ColorEdit4("Albedo", col))
            {
                p.albedoColor = ZNVector4(col[0], col[1], col[2], col[3]);
                changed = true;
            }
            // Base values — ignored on any material that has an ARM texture (see gbuffer.hlsli).
            if (ImGui::SliderFloat("Metallic",  &p.metallic,  0.f, 1.f)) changed = true;
            if (ImGui::SliderFloat("Roughness", &p.roughness, 0.f, 1.f)) changed = true;
            // Multipliers on the final value — the working controls on a textured model.
            // Short labels to fit the uniform panel width.
            if (ImGui::SliderFloat("Rough x", &p.roughnessScale, 0.f, 4.f)) changed = true;
            if (ImGui::SliderFloat("Metal x", &p.metallicScale,  0.f, 2.f)) changed = true;
            // glTF emissiveFactor — multiplies the emissive map, so only materials with one respond.
            float emi[3] = { p.emissiveColor.x, p.emissiveColor.y, p.emissiveColor.z };
            if (ImGui::ColorEdit3("Emissive", emi))
            {
                p.emissiveColor = ZNVector4(emi[0], emi[1], emi[2], 1.f);
                changed = true;
            }
            if (changed) mat->SetParams(p);
        }
        break;
    }
    case SelectionType::SpotLight:
    {
        ZNSpotLight* light = static_cast<ZNSpotLight*>(selection.ptr);
        ImGui::Text("SpotLight");
        ImGui::Separator();
        ZNVector3 col = light->GetColor();
        float color[3] = { col.x, col.y, col.z };
        if (ImGui::ColorEdit3("Color", color))
            light->SetColor(ZNVector3(color[0], color[1], color[2]));
        float intensity = light->GetIntensity();
        if (ImGui::SliderFloat("Intensity", &intensity, 0.f, 10.f))
            light->SetIntensity(intensity);
        ZNVector3 pos = light->GetPosition();
        float posArr[3] = { pos.x, pos.y, pos.z };
        if (ImGui::DragFloat3("Position", posArr, 0.05f))
            light->SetPosition(ZNVector3(posArr[0], posArr[1], posArr[2]));
        ZNVector3 dir = light->GetDirection();
        float dirArr[3] = { dir.x, dir.y, dir.z };
        if (ImGui::DragFloat3("Direction", dirArr, 0.01f, -1.f, 1.f))
        {
            ZNVector3 newDir(dirArr[0], dirArr[1], dirArr[2]);
            newDir.Normalize();
            light->SetDirection(newDir);
        }
        float innerAngle = light->GetInnerCutoffAngle();
        float outerAngle = light->GetOuterCutoffAngle();
        bool cutoffChanged = false;
        if (ImGui::SliderFloat("Inner Angle", &innerAngle, 0.f, 89.f)) cutoffChanged = true;
        if (ImGui::SliderFloat("Outer Angle", &outerAngle, 0.f, 89.f)) cutoffChanged = true;
        if (cutoffChanged) light->SetCutoffAngle(innerAngle, outerAngle);
        break;
    }
    case SelectionType::PointLight:
    {
        ZNPointLight* light = static_cast<ZNPointLight*>(selection.ptr);
        ImGui::Text("PointLight");
        ImGui::Separator();
        ZNVector3 col = light->GetColor();
        float color[3] = { col.x, col.y, col.z };
        if (ImGui::ColorEdit3("Color", color))
            light->SetColor(ZNVector3(color[0], color[1], color[2]));
        float intensity = light->GetIntensity();
        if (ImGui::SliderFloat("Intensity", &intensity, 0.f, 30.f))
            light->SetIntensity(intensity);
        ZNVector3 pos = light->GetPosition();
        float posArr[3] = { pos.x, pos.y, pos.z };
        if (ImGui::DragFloat3("Position", posArr, 0.05f))
            light->SetPosition(ZNVector3(posArr[0], posArr[1], posArr[2]));
        float radius = light->GetRadius();
        if (ImGui::SliderFloat("Radius", &radius, 0.1f, 30.f))
            light->SetRadius(radius);
        break;
    }
    case SelectionType::DirectionalLight:
    {
        ZNDirectionalLight* dl = static_cast<ZNDirectionalLight*>(selection.ptr);
        ImGui::Text("DirectionalLight");
        ImGui::Separator();
        ZNVector3 col = dl->GetColor();
        float color[3] = { col.x, col.y, col.z };
        if (ImGui::ColorEdit3("Color", color))
            dl->SetColor(ZNVector3(color[0], color[1], color[2]));
        float intensity = dl->GetIntensity();
        if (ImGui::SliderFloat("Intensity", &intensity, 0.f, 20.f))
            dl->SetIntensity(intensity);
        ZNVector3 ddir = dl->GetDirection();
        float dirArr[3] = { ddir.x, ddir.y, ddir.z };
        if (ImGui::SliderFloat3("Direction", dirArr, -1.f, 1.f))
            dl->SetDirection(ZNVector3(dirArr[0], dirArr[1], dirArr[2]).Normalize());
        break;
    }
    case SelectionType::Custom:
        if (onInspectorExtras)
            onInspectorExtras(selection.ptr);
        break;
    default:
        ImGui::TextDisabled("Nothing selected.");
        break;
    }

    ImGui::End();

    // --- Scenes (top bar) ---
    ImGui::SetNextWindowPos(ImVec2(UILayout::ScenesX, UILayout::ScenesY), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize(ImVec2(UILayout::PanelWidth, 0.f), ImGuiCond_Always);   // always fits every button
    ImGui::Begin("Scenes");
    const auto& entries = SceneManager::Get().GetEntries();
    int current = SceneManager::Get().GetCurrentIndex();
    for (int i = 0; i < (int)entries.size(); i++)
    {
        bool isActive = (i == current);
        if (isActive)
            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.15f, 0.55f, 0.15f, 1.f));
        if (ImGui::Button(entries[i].name.c_str(), ImVec2(-1, 0)))
            SceneManager::Get().SwitchTo(i);
        if (isActive)
            ImGui::PopStyleColor();
    }
    ImGui::End();

    // --- Debug (common + scene-specific) ---
    RenderDebugPanel(scene);

    // --- Log console (ZNLog) ---
    // RenderLogPanel();
}

void SceneDebugUI::RenderToggle()
{
    if (ImGui::IsKeyPressed(ImGuiKey_F2, false))
        visible = !visible;

    auto& io = ImGui::GetIO();
    ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x - 58.f, 10.f), ImGuiCond_Always);
    ImGui::SetNextWindowSize(ImVec2(48.f, 30.f), ImGuiCond_Always);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(4.f, 4.f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowMinSize, ImVec2(0.f, 0.f));
    ImGui::Begin("##ui_toggle", nullptr,
        ImGuiWindowFlags_NoTitleBar      | ImGuiWindowFlags_NoResize    |
        ImGuiWindowFlags_NoScrollbar     | ImGuiWindowFlags_NoMove      |
        ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBringToFrontOnFocus);

    ImVec4 btnColor = visible
        ? ImVec4(0.15f, 0.50f, 0.15f, 1.f)
        : ImVec4(0.45f, 0.15f, 0.15f, 1.f);
    ImVec4 hoverColor(btnColor.x + 0.1f, btnColor.y + 0.1f, btnColor.z + 0.1f, 1.f);
    ImGui::PushStyleColor(ImGuiCol_Button,        btnColor);
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, hoverColor);
    ImGui::PushStyleColor(ImGuiCol_ButtonActive,  hoverColor);
    if (ImGui::Button(visible ? " UI " : " -- ", ImVec2(40.f, 22.f)))
        visible = !visible;
    ImGui::PopStyleColor(3);

    ImGui::End();
    ImGui::PopStyleVar(2);
}
