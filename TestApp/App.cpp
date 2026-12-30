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

using namespace ZNFramework;

class TestApp : public ZNApplication
{
public:
    TestApp() = default;

    void OnInitialize() override;
    void OnTerminate()  override;

private:
    void SwitchToScene(int index);

    ZNWindow*         window    = nullptr;
    ZNGraphicsDevice* device    = nullptr;
    int               activeIdx = -1;

    struct SceneSlot {
        std::string name;
        ZNScene*    instance = nullptr;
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

    // Register each scene before Initialize() so OnTerminate() also owns a scene whose
    // initialization throws partway through.
    const auto initializeScene = [this](const char* name, ZNScene* scene) {
        slots.push_back({ name, scene });
        scene->Initialize();
    };

    // All of them before the first frame, so that switching is immediate.
    initializeScene("Mirror Ball", new MirrorBallScene());
    initializeScene("Vehicle", new VehicleScene());
    initializeScene("Test", new TestGameScene());
    initializeScene("CCTV", new CCTVScene());
    initializeScene("Falling Ball", new FallingBallScene());
    initializeScene("Pinball", new PinballScene());
    initializeScene("Volumes", new VolumeScene());
    initializeScene("Electric Room", new ElectricRoomScene());
    initializeScene("House", new BuildingScene("duplex.json"));
    initializeScene("Pool", new PoolScene());
    initializeScene("Clinic", new BuildingScene("clinic.json"));
    initializeScene("Style Doors", new StyleDoorScene());
    initializeScene("Earth", new EarthScene());
    initializeScene("Snowy Street", new SnowScene());
    for (const std::string& world : IndoorScene::FindLocalWorlds())
        initializeScene(IndoorScene::TitleOf(world).c_str(), new IndoorScene(world));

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

    // Reset scene-specific UI state from the previous scene.
    SceneDebugUI::Get().ClearCallbacks();
    SceneDebugUI::Get().ClearSelection();

    context->SetScene(slots[index].instance);
    activeIdx = index;
    SceneManager::Get().SetCurrentIndex(index);
}
