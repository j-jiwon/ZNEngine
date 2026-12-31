#include "ZNFramework.h"
#include "ZNFramework/Window/Platform/WindowPlatform.h"
#include "ZNFramework/Graphics/Platform/GraphicsAPI.h"
#include "TestApp/Scenes/TestGameScene.h"
#include "TestApp/Scenes/CCTVScene.h"
#include "TestApp/Scenes/MirrorBallScene.h"
#include "TestApp/Scenes/VehicleScene.h"
#include "TestApp/Scenes/FallingBallScene.h"
#include "TestApp/Scenes/VolumeScene.h"
#include "TestApp/Scenes/ElectricRoomScene.h"
#include "TestApp/Scenes/BuildingScene.h"
#include "TestApp/Scenes/PinballScene.h"
#include "TestApp/Scenes/EarthScene.h"
#include "TestApp/Scenes/IndoorScene.h"
#include "TestApp/Scenes/PoolScene.h"
#include "TestApp/Scenes/SnowScene.h"
#include "TestApp/Scenes/StyleDoorScene.h"
#include "TestApp/Scenes/SceneManager.h"
#include "TestApp/UI/SceneDebugUI.h"

#include <imgui.h>
#include <chrono>
#include <functional>
#include <string>
#include <vector>

using namespace ZNFramework;

class TestApp : public ZNApplication
{
public:
    TestApp() = default;

    void OnInitialize() override;
    void OnTerminate()  override;

private:
    void SwitchToScene(int index);
    void OpenScene(int index);
    void DrawOpening() const;

    ZNWindow*         window    = nullptr;
    ZNGraphicsDevice* device    = nullptr;
    int               activeIdx = -1;
    int               openingIdx = -1;   // prepared before the next frame

    struct SceneSlot {
        std::string               name;
        std::function<ZNScene*()> create;
        ZNScene*                  instance = nullptr;   // from when it is first shown
    };
    std::vector<SceneSlot> slots;
};

int main()
{
    TestApp app;
    return app.Run();
}

void TestApp::OnInitialize()
{
    window = ZNFramework::WindowPlatform::Create();
    window->Create(1920, 1080);

    device = ZNFramework::Platform::CreateGraphicsDevice();
    context->Initialize(window, device);

    slots.push_back({ "Mirror Ball", [] { return new MirrorBallScene(); } });
    slots.push_back({ "Vehicle", [] { return new VehicleScene(); } });
    slots.push_back({ "Test", [] { return new TestGameScene(); } });
    slots.push_back({ "CCTV", [] { return new CCTVScene(); } });
    slots.push_back({ "Falling Ball", [] { return new FallingBallScene(); } });
    slots.push_back({ "Pinball", [] { return new PinballScene(); } });
    slots.push_back({ "Volumes", [] { return new VolumeScene(); } });
    slots.push_back({ "Electric Room", [] { return new ElectricRoomScene(); } });
    slots.push_back({ "House", [] { return new BuildingScene("duplex.json"); } });
    slots.push_back({ "Pool", [] { return new PoolScene(); } });
    slots.push_back({ "Clinic", [] { return new BuildingScene("clinic.json"); } });
    slots.push_back({ "Style Doors", [] { return new StyleDoorScene(); } });
    slots.push_back({ "Earth", [] { return new EarthScene(); } });
    slots.push_back({ "Snowy Street", [] { return new SnowScene(); } });
    for (const std::string& world : IndoorScene::FindLocalWorlds())
        slots.push_back({ IndoorScene::TitleOf(world), [world] { return new IndoorScene(world); } });

    // Wire up SceneManager so ImGui buttons can trigger switches
    std::vector<std::string> names;
    for (auto& slot : slots) names.push_back(slot.name);
    SceneManager::Get().RegisterScenes(std::move(names),
        [this](int idx) { SwitchToScene(idx); });

    context->SetUI([this]() {
        if (ZNScene* scene = context->GetScene())
        {
            scene->RenderUI();
            SceneDebugUI::Get().Render(scene);
            SceneDebugUI::Get().RenderToggle();
        }
        if (openingIdx >= 0)
        {
            DrawOpening();
            context->DoBeforeNextFrame([this] { OpenScene(openingIdx); });
        }
    });

    SwitchToScene(0);
}

void TestApp::OnTerminate()
{
    for (auto& slot : slots)
        delete slot.instance;
    slots.clear();
}

void TestApp::SwitchToScene(int index)
{
    if (index == activeIdx || index < 0 || index >= (int)slots.size())
        return;

    openingIdx = index;
    if (slots[index].instance)
        OpenScene(index);
    // Otherwise it takes a moment: this frame says so, and it is done before the next (see OnInitialize).
}

void TestApp::DrawOpening() const
{
    const std::string text = "Opening " + slots[openingIdx].name + " ...";
    const ImVec2 size = ImGui::CalcTextSize(text.c_str()), pad(26.0f, 16.0f);
    const ImVec2 middle = ImGui::GetMainViewport()->GetCenter();
    const ImVec2 from(middle.x - 0.5f * size.x - pad.x, middle.y - 0.5f * size.y - pad.y), to(middle.x + 0.5f * size.x + pad.x, middle.y + 0.5f * size.y + pad.y);
    ImDrawList* draw = ImGui::GetForegroundDrawList();
    draw->AddRectFilled(ImVec2(from.x + 3.0f, from.y + 3.0f), ImVec2(to.x + 3.0f, to.y + 3.0f), IM_COL32(0, 0, 0, 255));
    draw->AddRectFilled(from, to, IM_COL32(255, 255, 255, 255));
    draw->AddRect(from, to, IM_COL32(0, 0, 0, 255));
    draw->AddText(ImVec2(from.x + pad.x, from.y + pad.y), IM_COL32(0, 0, 0, 255), text.c_str());
}

void TestApp::OpenScene(int index)
{
    SceneSlot& slot = slots[index];
    if (!slot.instance)
    {
        const auto start = std::chrono::steady_clock::now();
        slot.instance = slot.create();   // owned before Initialize(), which may throw partway through
        slot.instance->Initialize();
        ZNLOG_INFO(LogChannel::Scene, "%s opened in %.1f s", slot.name.c_str(), std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count());
    }

    // Reset scene-specific UI state from the previous scene.
    SceneDebugUI::Get().ClearCallbacks();
    SceneDebugUI::Get().ClearSelection();

    context->SetScene(slot.instance);
    openingIdx = -1;
    activeIdx = index;
    SceneManager::Get().SetCurrentIndex(index);
}
