#include "SceneDebugUI.h"
#include "TestApp/Scenes/SceneManager.h"
#include "UILayout.h"
#include <ZNFramework.h>
#include <ZNFramework/Core/ZNLog.h>
#include <ZNFramework/Graphics/ZNLight.h>
#include <imgui.h>
#include <imgui_internal.h>
#ifdef _WIN32
#include <Windows.h>
#endif
#include <algorithm>
#include <cmath>
#include <functional>
#include <utility>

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

    if (!dbgSolidShader) {
        dbgSolidShader = Platform::CreateShader();
        dbgSolidShader->Load(GetResourcePath() / L"Shaders" / L"forward_unlit.hlsli");
        dbgSolidShader->TargetSceneColor();
    }
    if (!dbgAlphaShader) {
        dbgAlphaShader = Platform::CreateShader();
        dbgAlphaShader->Load(GetResourcePath() / L"Shaders" / L"forward_unlit.hlsli");
        dbgAlphaShader->TargetSceneColor();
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
    if (!ZNGraphicsContext::GetInstance().GetCommandQueue())   // only the D3D12 renderer draws these
        return;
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

// The scene, how it plays, and at the right end what is there in every scene.
void SceneDebugUI::RenderTopBar()
{
    // A white menu bar with a black line below it. What is in it has no outlines.
    ImGui::PushStyleColor(ImGuiCol_WindowBg, IM_COL32(255, 255, 255, 255));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
    const bool shown = ImGui::BeginViewportSideBar("##bar", ImGui::GetMainViewport(), ImGuiDir_Up, UILayout::BarHeight,
                                    ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse | ImGuiWindowFlags_NoSavedSettings);
    ImGui::PopStyleVar();
    ImGui::PopStyleColor();
    if (shown)
    {
        const ImVec2 corner = ImGui::GetWindowPos();
        const float below = corner.y + ImGui::GetWindowHeight();
        ImGui::GetWindowDrawList()->AddRectFilled(ImVec2(corner.x, below - 1.0f), ImVec2(corner.x + ImGui::GetWindowWidth(), below), IM_COL32(0, 0, 0, 255));
        ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 0.0f);
        const auto gap = [] {
            ImGui::SameLine(0.0f, 14.0f);
            ImGui::SeparatorEx(ImGuiSeparatorFlags_Vertical);
            ImGui::SameLine(0.0f, 14.0f);
        };
        ImGui::SetCursorPosY(0.5f * (UILayout::BarHeight - ImGui::GetFrameHeight()));

        const auto& entries = SceneManager::Get().GetEntries();
        const int current = SceneManager::Get().GetCurrentIndex();
        ImGui::SetNextItemWidth(140.0f);
        if (ImGui::BeginCombo("##scene", current >= 0 ? entries[current].name.c_str() : "", ImGuiComboFlags_HeightLargest))
        {
            for (int i = 0; i < static_cast<int>(entries.size()); ++i)
                if (ImGui::Selectable(entries[i].name.c_str(), i == current))
                    wantedScene = i;
            ImGui::EndCombo();
        }
        if (onTopBar)
        {
            gap();
            onTopBar();
        }

        // From the right edge: the frame rate keeps its width, so that nothing moves with it.
        const ImGuiStyle& style = ImGui::GetStyle();
        const auto wide = [&](const char* text) { return ImGui::CalcTextSize(text).x + 2.0f * style.FramePadding.x; };
        char rate[32];
        snprintf(rate, sizeof(rate), "%.0f FPS", fpsDisplay);
        const float right = ImGui::GetWindowWidth() - style.WindowPadding.x - wide("Tools") - wide("Hide UI") - style.ItemSpacing.x;
        ImGui::SameLine(right - 12.0f - ImGui::CalcTextSize(rate).x);
        ImGui::AlignTextToFramePadding();
        ImGui::TextDisabled("%s", rate);
        ImGui::SameLine(right);
        if (UILayout::Toggle("Tools", showObjects || showStatistics || showRendering || showGBuffer))
            ImGui::OpenPopup("tools");
        const float left = ImGui::GetItemRectMin().x;
        ImGui::SameLine();
        if (ImGui::Button("Hide UI"))
            visible = false;
        ImGui::SetItemTooltip("F2");

        ImGui::PopStyleVar();
        ImGui::SetNextWindowPos(ImVec2(left, UILayout::Top() - UILayout::Margin - 1.0f));
        if (ImGui::BeginPopup("tools"))
        {
            UILayout::Checkbox("Objects", &showObjects);
            UILayout::Checkbox("Statistics", &showStatistics);
            UILayout::Checkbox("Rendering", &showRendering);
            if (ZNGraphicsContext::GetInstance().GetCommandQueue())   // not on the Mac
                UILayout::Checkbox("G-buffer", &showGBuffer);
            if (onToolsExtras)
            {
                ImGui::Separator();
                onToolsExtras();
            }
            ImGui::EndPopup();
        }
    }
    ImGui::End();
}

// How things are drawn, in every scene.
void SceneDebugUI::RenderRendering(ZNScene* scene)
{
    ZNGraphicsContext& gctx = ZNGraphicsContext::GetInstance();
    ZNCommandQueue* cq = gctx.GetCommandQueue();
    UILayout::BeginTool("Rendering", &showRendering);

    if (cq)   // not on the Mac
    {
        bool wireframe = (cq->GetViewMode() == ViewMode::Wireframe);
        if (UILayout::Checkbox("Wireframe", &wireframe))
            cq->SetViewMode(wireframe ? ViewMode::Wireframe : ViewMode::Lit);

        // Needed to measure how fast a frame can be: without tearing the monitor limits the frame rate.
        bool tearing = gctx.IsTearingAllowed();
        if (UILayout::Checkbox("Allow Tearing", &tearing))
            gctx.SetTearingAllowed(tearing);

        // Off = every object issues its own draw, so that Statistics can be read before and after on an
        // otherwise identical frame. Forced off in wireframe, which needs per-object material overrides
        // for the selection highlight (see ZNScene::InstancingUsable).
        bool instanced = gctx.IsInstancingEnabled();
        ImGui::BeginDisabled(wireframe);
        if (UILayout::Checkbox("Instanced Draws", &instanced))
            gctx.SetInstancingEnabled(instanced);
        ImGui::EndDisabled();

        // Only where the scene has any.
        if (!spotEntries.empty())
            UILayout::Checkbox("Spotlight Indicators", &showSpotIndicators);
        if (!camEntries.empty())
            UILayout::Checkbox("Camera Indicators", &showCamIndicators);
    }
    if (onDebugExtras)
        onDebugExtras();

    // Bright-pass cutoff + how much of the chain is added back before ACES. Edited on the scene,
    // not the CommandQueue, since the grade is per-scene (see ZNScene::SetBloom).
    if (scene && (!cq || cq->HasBloomControls()))
    {
        UILayout::Section("Bloom");
        float threshold = scene->GetBloomThreshold();
        float intensity = scene->GetBloomIntensity();
        bool changed = UILayout::Slider("Threshold", &threshold, 0.0f, 5.0f);
        changed |= UILayout::Slider("Amount", &intensity, 0.0f, 2.0f);
        if (changed)
            scene->SetBloom(threshold, intensity);
    }

    if (ZNCamera* cam = scene ? scene->GetCamera() : nullptr)
    {
        UILayout::Section("Camera");
        const ZNVector3 camPos = cam->GetPosition();
        const float pitchDeg = cam->GetPitch() * 180.0f / kPI;
        const float yawDeg   = cam->GetYaw()   * 180.0f / kPI;
        UILayout::Value("Position", "%.1f, %.1f, %.1f", camPos.x, camPos.y, camPos.z);
        UILayout::Value("Pitch, yaw", "%.1f, %.1f", pitchDeg, yawDeg);
        CameraControlConfig& cfg = cam->ControlConfig();
        UILayout::Slider("Speed", &cfg.moveSpeed, 0.1f, 20.0f, "%.1f");
        UILayout::Slider("Turning", &cfg.sensitivity, 0.0005f, 0.01f, "%.4f");
        if (ImGui::Button("Copy as code", ImVec2(-1, 0)))
        {
            char buf[256];
            snprintf(buf, sizeof(buf),
                "cam->SetPosition(ZNVector3(%.3ff, %.3ff, %.3ff));\ncam->SetRotation(%.2ff, %.2ff);",
                camPos.x, camPos.y, camPos.z, pitchDeg, yawDeg);
            ImGui::SetClipboardText(buf);
        }
    }
    UILayout::EndTool();
}

void SceneDebugUI::RenderLogPanel()
{
    ZNLog& log = ZNLog::Get();

    // Default: bottom-left, wide + short (a console strip). Movable/resizable afterwards.
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(
        ImVec2(vp->WorkPos.x + UILayout::Margin,
               vp->WorkPos.y + vp->WorkSize.y - 210.f - UILayout::Margin), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize(ImVec2(620.f, 210.f), ImGuiCond_FirstUseEver);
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
        if (UILayout::Checkbox(ZNLog::ChannelName(ch), &on))
            log.SetChannelEnabled(ch, on);
    }

    ImGui::SameLine(); if (ImGui::Button("Clear")) log.Clear();
    ImGui::SameLine(); const bool doCopy = ImGui::Button("Copy");
    ImGui::SameLine(); UILayout::Checkbox("Auto", &logAutoScroll);
    ImGui::Separator();

    ImGui::BeginChild("log_scroll", ImVec2(0, 0), false, ImGuiWindowFlags_HorizontalScrollbar);
    if (doCopy) ImGui::LogToClipboard();
    for (const auto& e : log.Entries())
    {
        ImVec4 col;
        switch (e.level)
        {
        case LogLevel::Trace: col = ImVec4(0.40f, 0.40f, 0.40f, 1.f); break;
        case LogLevel::Warn:  col = ImVec4(0.55f, 0.35f, 0.00f, 1.f); break;
        case LogLevel::Error: col = ImVec4(0.75f, 0.05f, 0.05f, 1.f); break;
        default:              col = ImVec4(0.00f, 0.00f, 0.00f, 1.f); break;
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

#ifdef _WIN32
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
#endif
    }

    // Detect scene change → rebuild debug overlay entries
    if (scene != trackedScene)
        OnSceneChanged(scene);

    // Update indicator positions/rotations/scales every frame
    UpdateDebugEntries();

    // Render indicator game objects directly (forward pass context is active)
    RenderDebugEntries();

    // The G-buffer strip is drawn by the engine.
    ZNGraphicsContext::GetInstance().SetGBufferShown(visible && showGBuffer);

    if (!visible) return;

    RenderTopBar();
    UILayout::StartTools();
    if (showStatistics)
        RenderStatistics(scene);
    if (showRendering)
        RenderRendering(scene);
    if (showObjects)
        RenderObjects(scene);

    // --- Log console (ZNLog) ---
    // RenderLogPanel();

    // Last: from here on `scene` is not the current one.
    if (wantedScene >= 0)
        SceneManager::Get().SwitchTo(std::exchange(wantedScene, -1));
}

void SceneDebugUI::RenderStatistics(ZNScene* scene)
{
    const float cpuMs        = fpsDisplay > 0.f ? 1000.f / fpsDisplay : 0.f;
    const ZNCommandQueue* queue = ZNGraphicsContext::GetInstance().GetCommandQueue();   // none on the Mac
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

    UILayout::BeginTool("Statistics", &showStatistics);
    UILayout::Value("Frame", "%.2f ms", cpuMs);
    if (queue)
    {
        UILayout::Value("GPU", "%.2f ms", queue->GetGpuFrameTimeMs());
        UILayout::Value("CPU load", "%.0f %%", cpuUsage);
    }
    UILayout::Value("GPU memory", "%.0f of %.0f MB", gpuMemUsedMB, gpuMemBudgMB);
    UILayout::Value("Draw calls", "%d", ZNGameObject::GetLastFrameDrawCalls());
    UILayout::Value("Objects", "%d of %d", visibleObjs, totalObjs);
    UILayout::Value("Triangles", "%d", ZNGameObject::GetLastFrameTriangles());
    UILayout::Value("Vertices", "%d", ZNGameObject::GetLastFrameVertices());
    if (queue && ImGui::TreeNode("GPU Passes"))
    {
        for (const GpuPassTiming& pass : queue->GetGpuPassTimings())
        {
            ImGui::TextUnformatted(pass.name.c_str());
            ImGui::SameLine(UILayout::ToolWidth - 85.0f);
            ImGui::Text("%.2f ms", pass.ms);
        }
        ImGui::TreePop();
    }
    UILayout::EndTool();
}

// What is in the scene, and below it the values of what is selected there.
void SceneDebugUI::RenderObjects(ZNScene* scene)
{
    // The list scrolls by itself, so that what is selected stays in view below it.
    const float space = std::clamp(UILayout::ToolSpace(500.0f), 260.0f, 760.0f);
    UILayout::BeginTool("Objects", &showObjects, space);
    ImGui::SetNextItemWidth(-1.0f);
    if (ImGui::InputTextWithHint("##search", "Search", objectFilter.InputBuf, IM_ARRAYSIZE(objectFilter.InputBuf)))
        objectFilter.Build();
    ImGui::BeginChild("Hierarchy", ImVec2(0.f, 0.45f * space));

    if (objectFilter.IsActive())
    {
        // Everything that fits, without the tree around it.
        const auto offer = [&](ZNGameObject* obj) {
            if (obj->GetTag() == "Debug" || !objectFilter.PassFilter(obj->GetName().c_str()))
                return;
            ImGui::PushID(obj);
            if (ImGui::Selectable(obj->GetName().c_str(), selection.type == SelectionType::GameObject && selection.ptr == obj))
                selection = { SelectionType::GameObject, obj };
            ImGui::PopID();
        };
        if (scene)
        {
            for (auto* obj : scene->GetGameObjects())        offer(obj);
            for (auto* obj : scene->GetForwardGameObjects()) offer(obj);
        }
    }
    else
    {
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
    }
    ImGui::EndChild();
    ImGui::Separator();

    switch (selection.type)
    {
    case SelectionType::GameObject:
    {
        ZNGameObject* obj = static_cast<ZNGameObject*>(selection.ptr);
        ImGui::TextUnformatted(obj->GetName().c_str());
        Transform& t = obj->GetTransform();
        float pos[3] = { t.position.x, t.position.y, t.position.z };
        UILayout::Label("Position");
        if (ImGui::DragFloat3("##Position", pos, 0.01f, 0.0f, 0.0f, "%.2f"))
            t.position = ZNVector3(pos[0], pos[1], pos[2]);
        float rot[3] = { t.rotation.x, t.rotation.y, t.rotation.z };
        UILayout::Label("Rotation");
        if (ImGui::DragFloat3("##Rotation", rot, 0.5f, 0.0f, 0.0f, "%.2f"))
            t.rotation = ZNVector3(rot[0], rot[1], rot[2]);
        float sc[3] = { t.scale.x, t.scale.y, t.scale.z };
        UILayout::Label("Scale");
        if (ImGui::DragFloat3("##Scale", sc, 0.001f, 0.001f, 100.f))
            t.scale = ZNVector3(sc[0], sc[1], sc[2]);
        ZNMaterial* mat = obj->GetMaterial();
        if (mat)
        {
            UILayout::Section("Material");
            MaterialParams p = mat->GetParams();
            bool changed = false;
            float col[4] = { p.albedoColor.x, p.albedoColor.y, p.albedoColor.z, p.albedoColor.w };
            UILayout::Label("Albedo");
            if (ImGui::ColorEdit4("##Albedo", col, ImGuiColorEditFlags_NoInputs))
            {
                p.albedoColor = ZNVector4(col[0], col[1], col[2], col[3]);
                changed = true;
            }
            // Base values — ignored on any material that has an ARM texture (see gbuffer.hlsli).
            if (UILayout::Slider("Metallic", &p.metallic, 0.f, 1.f)) changed = true;
            if (UILayout::Slider("Roughness", &p.roughness, 0.f, 1.f)) changed = true;
            // Multipliers on the final value — the working controls on a textured model.
            // Short labels to fit the uniform panel width.
            if (UILayout::Slider("Rough x", &p.roughnessScale, 0.f, 4.f)) changed = true;
            if (UILayout::Slider("Metal x", &p.metallicScale, 0.f, 2.f)) changed = true;
            // glTF emissiveFactor — multiplies the emissive map, so only materials with one respond.
            float emi[3] = { p.emissiveColor.x, p.emissiveColor.y, p.emissiveColor.z };
            UILayout::Label("Emissive");
            if (ImGui::ColorEdit3("##Emissive", emi, ImGuiColorEditFlags_NoInputs))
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
        ImGui::TextUnformatted("SpotLight");
        ZNVector3 col = light->GetColor();
        float color[3] = { col.x, col.y, col.z };
        UILayout::Label("Color");
        if (ImGui::ColorEdit3("##Color", color, ImGuiColorEditFlags_NoInputs))
            light->SetColor(ZNVector3(color[0], color[1], color[2]));
        float intensity = light->GetIntensity();
        if (UILayout::Slider("Intensity", &intensity, 0.f, 10.f))
            light->SetIntensity(intensity);
        ZNVector3 pos = light->GetPosition();
        float posArr[3] = { pos.x, pos.y, pos.z };
        UILayout::Label("Position");
        if (ImGui::DragFloat3("##Position", posArr, 0.05f, 0.0f, 0.0f, "%.2f"))
            light->SetPosition(ZNVector3(posArr[0], posArr[1], posArr[2]));
        ZNVector3 dir = light->GetDirection();
        float dirArr[3] = { dir.x, dir.y, dir.z };
        UILayout::Label("Direction");
        if (ImGui::DragFloat3("##Direction", dirArr, 0.01f, -1.f, 1.f))
        {
            ZNVector3 newDir(dirArr[0], dirArr[1], dirArr[2]);
            newDir.Normalize();
            light->SetDirection(newDir);
        }
        float innerAngle = light->GetInnerCutoffAngle();
        float outerAngle = light->GetOuterCutoffAngle();
        bool cutoffChanged = false;
        if (UILayout::Slider("Inner Angle", &innerAngle, 0.f, 89.f)) cutoffChanged = true;
        if (UILayout::Slider("Outer Angle", &outerAngle, 0.f, 89.f)) cutoffChanged = true;
        if (cutoffChanged) light->SetCutoffAngle(innerAngle, outerAngle);
        break;
    }
    case SelectionType::PointLight:
    {
        ZNPointLight* light = static_cast<ZNPointLight*>(selection.ptr);
        ImGui::TextUnformatted("PointLight");
        ZNVector3 col = light->GetColor();
        float color[3] = { col.x, col.y, col.z };
        UILayout::Label("Color");
        if (ImGui::ColorEdit3("##Color", color, ImGuiColorEditFlags_NoInputs))
            light->SetColor(ZNVector3(color[0], color[1], color[2]));
        float intensity = light->GetIntensity();
        if (UILayout::Slider("Intensity", &intensity, 0.f, 30.f))
            light->SetIntensity(intensity);
        ZNVector3 pos = light->GetPosition();
        float posArr[3] = { pos.x, pos.y, pos.z };
        UILayout::Label("Position");
        if (ImGui::DragFloat3("##Position", posArr, 0.05f, 0.0f, 0.0f, "%.2f"))
            light->SetPosition(ZNVector3(posArr[0], posArr[1], posArr[2]));
        float radius = light->GetRadius();
        if (UILayout::Slider("Radius", &radius, 0.1f, 30.f))
            light->SetRadius(radius);
        break;
    }
    case SelectionType::DirectionalLight:
    {
        ZNDirectionalLight* dl = static_cast<ZNDirectionalLight*>(selection.ptr);
        ImGui::TextUnformatted("DirectionalLight");
        ZNVector3 col = dl->GetColor();
        float color[3] = { col.x, col.y, col.z };
        UILayout::Label("Color");
        if (ImGui::ColorEdit3("##Color", color, ImGuiColorEditFlags_NoInputs))
            dl->SetColor(ZNVector3(color[0], color[1], color[2]));
        float intensity = dl->GetIntensity();
        if (UILayout::Slider("Intensity", &intensity, 0.f, 20.f))
            dl->SetIntensity(intensity);
        ZNVector3 ddir = dl->GetDirection();
        float dirArr[3] = { ddir.x, ddir.y, ddir.z };
        UILayout::Label("Direction");
        if (ImGui::SliderFloat3("##Direction", dirArr, -1.f, 1.f))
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

    UILayout::EndTool();
}

void SceneDebugUI::RenderToggle()
{
    if (ImGui::IsKeyPressed(ImGuiKey_F2, false))
        visible = !visible;
    if (visible)
        return;   // the bar has a button for it

    const ImGuiViewport* viewport = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(ImVec2(viewport->Pos.x + viewport->Size.x - UILayout::Margin, viewport->Pos.y + UILayout::Margin), ImGuiCond_Always, ImVec2(1.0f, 0.0f));
    ImGui::SetNextWindowBgAlpha(0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
    ImGui::Begin("##ui_toggle", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);
    if (ImGui::Button("Show UI"))
        visible = true;
    ImGui::SetItemTooltip("F2");
    ImGui::End();
    ImGui::PopStyleVar(2);
}
