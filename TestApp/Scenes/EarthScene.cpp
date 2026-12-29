#include "EarthScene.h"
#include "TestApp/UI/UILayout.h"
#include "ZNFramework/Graphics/Effects/ZNGlobe.h"
#include "ZNFramework/Graphics/EarthTiles.h"
#include "ZNFramework/Graphics/ZNRenderTexture.h"
#include <imgui.h>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>

using namespace ZNFramework;

namespace
{
    // Free for anything but business, with the credit on the screen (see RenderSources). About 10 m a pixel
    // at zoom 14, as fine as the satellite sees.
    constexpr const char* kPictures = "https://tiles.maps.eox.at/wmts/1.0.0/s2cloudless-2025_3857/default/g/{z}/{y}/{x}.jpg";
    constexpr uint32 kFinestPicture = 14;
    // Of the ground and of the bottom of the sea. In most countries 30 m a value, which is zoom 12.
    constexpr const char* kHeights = "https://s3.amazonaws.com/elevation-tiles-prod/terrarium/{z}/{x}/{y}.png";
    constexpr uint32 kFinestHeights = 12;

    struct Pace { const char* name; double seconds; };   // of the world in one second
    constexpr Pace kPaces[] = { { "Stop", 0.0 }, { "x1", 1.0 }, { "10m", 600.0 }, { "3h", 10800.0 }, { "5d", 432000.0 } };

    struct Goal { const char* name; LongitudeLatitude place; double distance; };
    constexpr Goal kGoals[] = {
        { "Whole Earth", { 127.0, 20.0 }, 1.9e7 }, { "Korea", { 127.5, 36.3 }, 1.4e6 }, { "Seoul", { 126.985, 37.54 }, 2.4e4 },
        { "Jeju", { 126.55, 33.37 }, 8.0e4 }, { "Mt. Fuji", { 138.73, 35.36 }, 2.5e4 }, { "Everest", { 86.925, 27.988 }, 3.0e4 }, { "Alps", { 9.5, 46.2 }, 1.2e6 },
        { "Florida", { -80.4, 25.8 }, 2.0e5 }, { "Grand Canyon", { -112.1, 36.1 }, 6.0e4 },
        // To go under water.
        { "Hawaii", { -156.75, 20.84 }, 7.0e4 }, { "Coral reef", { 145.95, -16.75 }, 1.2e4 }, { "Mariana Trench", { 142.2, 11.36 }, 2.0e3 } };

    double Now()
    {
        return DaysFromUnix(std::chrono::duration<double>(std::chrono::system_clock::now().time_since_epoch()).count());
    }

    // Almost behind the eye when it is far. Close to the ground from the south-east, where it was when the
    // pictures were taken, so that the shadows in them fit.
    Double3 AlwaysDay(const GlobeView& view)
    {
        const Double3 out = view.GetEye().Normalized();
        const Double3 east = Double3{ -out.z, 0.0, out.x }.Normalized(), north = Double3::Cross(east, out);
        const double close = 1.0 - std::clamp(std::log(std::max(view.GetAltitude(), 1.0) / 3e5) / std::log(30.0), 0.0, 1.0);
        return (out + east * (0.45 + 0.15 * close) + north * (0.35 - 0.85 * close)).Normalized();
    }

    bool IsDown(KEY_TYPE key)
    {
        const ZNWindow* window = ZNWindowContext::GetInstance().GetWindow();
        return window && !ImGui::GetIO().WantTextInput && window->IsKeyDown(static_cast<int>(key));
    }
}

EarthScene::EarthScene() = default;
EarthScene::~EarthScene() = default;

void EarthScene::Initialize()
{
    SetCamera(new ZNCamera());   // only so that there is one: the globe has its own view
    SetBloom(1.2f, 0.25f);
    days = Now();
    view.LookAt(kGoals[0].place, kGoals[0].distance);
}

void EarthScene::Open()
{
    const std::filesystem::path textures = GetResourcePath() / L"Textures";
    globe = std::make_unique<ZNGlobe>(textures / L"earth_night.jpg", textures / L"earth_clouds.jpg", textures / L"milky_way.jpg");
    const std::filesystem::path downloads = GetResourcePath() / L"Downloads";
    pictures = std::make_unique<GroundPictures>(GroundPictures::Options{ kPictures, downloads / L"s2cloudless-2025", kFinestPicture, 1200 });
    heights = std::make_unique<GroundHeights>(GroundHeights::Options{ kHeights, downloads / L"terrarium", kFinestHeights, 300 });
    view.SetHeights(heights.get());
}

void EarthScene::Update(float deltaTime)
{
    if (!globe)
        Open();
    pictures->Update(deltaTime);
    heights->Update(deltaTime);
    wavesFor += deltaTime;
    days += kPaces[pace].seconds * deltaTime / 86400.0;

    if (const ZNWindow* window = ZNWindowContext::GetInstance().GetWindow(); window && window->Height() > 0)
        view.SetAspect(static_cast<double>(window->Width()) / window->Height());
    const auto axis = [](KEY_TYPE more, KEY_TYPE less) { return (IsDown(more) ? 1.0 : 0.0) - (IsDown(less) ? 1.0 : 0.0); };
    const double sideways = axis(KEY_TYPE::KEY_D, KEY_TYPE::KEY_A), ahead = axis(KEY_TYPE::KEY_W, KEY_TYPE::KEY_S);
    const double closer = axis(KEY_TYPE::KEY_E, KEY_TYPE::KEY_Q);
    if (sideways != 0.0 || ahead != 0.0)
        view.Move(0.6 * sideways * deltaTime, 0.6 * ahead * deltaTime);
    if (closer != 0.0)
        view.Zoom(5.0 * closer * deltaTime);
    view.Update(deltaTime);
}

void EarthScene::DrawScenery(ZNRenderCommands& commands, ZNRenderTexture& target) const
{
    if (!globe)
        return;
    ZNGlobe::Look look;
    look.sun = dayAndNight ? SunDirection(days) : AlwaysDay(view);
    look.siderealAngle = SiderealAngle(days);
    look.showPatches = showPatches;
    look.seconds = wavesFor;
    // One picture of them is too coarse from close by.
    look.clouds = showClouds ? static_cast<float>(std::clamp((view.GetAltitude() - 1.5e6) / 3.0e6, 0.0, 1.0)) : 0.0f;
    const double height = std::max(view.GetAltitude(), 1.0);
    // From close by a town is many pixels and needs less.
    look.closeness = static_cast<float>(1.0 - std::clamp(std::log(height / 3e4) / std::log(30.0), 0.0, 1.0));
    // No stars by day, as soon as there is air above the eye.
    const double daylight = std::clamp(0.5 + 4.0 * Double3::Dot(look.sun, view.GetEye().Normalized()), 0.0, 1.0);
    look.starlight *= static_cast<float>(1.0 - daylight * std::clamp(1.0 - std::log(height / 3e4) / std::log(10.0), 0.0, 1.0));
    look.nightLights *= static_cast<float>(std::clamp(view.GetAltitude() / 8e6, 0.2, 1.0));
    globe->Draw(commands, view, look, *pictures, *heights, target);
}

void EarthScene::OnMouseEvent(const MouseEvent& event)
{
    const ZNWindow* window = ZNWindowContext::GetInstance().GetWindow();
    if (!window || window->Width() == 0 || window->Height() == 0)
        return;
    const double x = static_cast<double>(event.x) / window->Width(), y = static_cast<double>(event.y) / window->Height();
    if (event.state == MOUSE_STATE::DOWN)
    {
        dragging = event.type == MOUSE_TYPE::LBUTTON;
        turning = !dragging;
        if (dragging)
            view.Grab(x, y);
    }
    else if (event.state == MOUSE_STATE::UP)
    {
        dragging = turning = false;
        view.Release();
    }
    else if (dragging)
        view.Drag(x, y);
    else if (turning)
        view.Turn(0.2 * (event.x - lastX), 0.2 * (lastY - event.y));
    lastX = event.x;
    lastY = event.y;
}

void EarthScene::OnKeyboardEvent(const KeyboardEvent& event)
{
    if (event.state != KEY_STATE::DOWN)
        return;
    if (event.type == KEY_TYPE::KEY_R)
        view.FaceNorth();
    else if (event.type == KEY_TYPE::KEY_L)
        dayAndNight = !dayAndNight;
}

void EarthScene::RenderUI()
{
    // Only known between the start and the end of a frame of ImGui.
    const ImGuiIO& io = ImGui::GetIO();
    if (io.MouseWheel != 0.0f && !io.WantCaptureMouse && io.DisplaySize.x > 0.0f && io.DisplaySize.y > 0.0f)
        view.Zoom(io.MouseWheel, io.MousePos.x / io.DisplaySize.x, io.MousePos.y / io.DisplaySize.y);

    // A click on a panel: letting go does not arrive here.
    if (io.WantCaptureMouse && (dragging || turning))
    {
        dragging = turning = false;
        view.Release();
    }

    UILayout::BeginScenePanel("Earth");
    RenderPlace();
    RenderTime();
    ImGui::End();
    RenderSources();
}

void EarthScene::RenderPlace()
{
    const LongitudeLatitude place = view.GetPlace();
    UILayout::Value("Place", "%.3f %c, %.3f %c", std::fabs(place.latitude), place.latitude < 0.0 ? 'S' : 'N',
                    std::fabs(place.longitude), place.longitude < 0.0 ? 'W' : 'E');
    const double height = view.GetAltitude();
    if (height < 0.0)
        UILayout::Value("Depth", "%.0f m", -height);
    else if (view.IsDiving())
        UILayout::Value("Height", "%.0f m", height);
    else
        UILayout::Value("Height", height < 1e5 ? "%.1f km" : "%.0f km", height / 1000.0);
    UILayout::Value("Ground", "%.0f m", view.IsDiving() ? height - view.GetClearance() : view.GetGroundHeight());

    UILayout::Section("Go to");
    for (int i = 0; i < IM_ARRAYSIZE(kGoals); ++i)
    {
        if (i % 3 != 0)
            ImGui::SameLine();
        if (ImGui::Button(kGoals[i].name, ImVec2((ImGui::GetContentRegionMax().x - ImGui::GetStyle().WindowPadding.x - 2.0f * ImGui::GetStyle().ItemSpacing.x) / 3.0f, 0.0f)))
        {
            view.FaceNorth();
            view.FlyTo(kGoals[i].place, kGoals[i].distance);
        }
    }

    UILayout::Section("View");
    UILayout::Checkbox("Day and night (L)", &dayAndNight);
    UILayout::Checkbox("Clouds (from far away)", &showClouds);
    UILayout::Checkbox("Edges of the pieces", &showPatches);
    if (globe)
        UILayout::Value("Pieces", "%zu", globe->CountPatches());
    if (pictures)
        UILayout::Value("Pictures", pictures->IsOffline() ? "%zu, no connection" : pictures->CountWaiting() > 0 ? "%zu, loading" : "%zu", pictures->CountReady());
    UILayout::Hint("Drag: turn the globe. Wheel, Q and E: closer or further.\nRight button: turn and slant the view. R: north is up.\nCloser to the sea, and on through it: down to the bottom.");
}

void EarthScene::RenderTime()
{
    using namespace std::chrono;
    UILayout::Section("Time");
    const double unix = (days + 10957.5) * 86400.0;
    const sys_seconds at{ seconds(static_cast<long long>(std::floor(unix))) };
    const sys_days today = floor<std::chrono::days>(at);
    const year_month_day date(today);
    const sys_days newYear = date.year() / January / 1;
    const double inDay = unix / 86400.0 - today.time_since_epoch().count();
    const int minutes = static_cast<int>(inDay * 1440.0);
    UILayout::Value("Date (UTC)", "%d-%02u-%02u  %02d:%02d", static_cast<int>(date.year()), static_cast<unsigned>(date.month()),
                    static_cast<unsigned>(date.day()), minutes / 60, minutes % 60);

    float hour = static_cast<float>(inDay * 24.0), day = static_cast<float>((today - newYear).count() + 1);
    if (UILayout::Slider("Hour", &hour, 0.0f, 23.99f, "%.1f"))
        days += hour / 24.0 - inDay;
    const float before = day;
    if (UILayout::Slider("Day", &day, 1.0f, 365.0f, "%.0f"))
        days += std::round(day) - before;

    std::vector<const char*> names;
    for (const Pace& each : kPaces)
        names.push_back(each.name);
    UILayout::Label("In a second");
    UILayout::Choose("pace", names, pace);
    if (ImGui::Button("Now"))
        days = Now();
}

// Asked for by those who made the pictures. Also shown without the panels.
void EarthScene::RenderSources()
{
    constexpr const char* kText =
        "Ground: EOxCloudless https://cloudless.eox.at by EOX IT Services GmbH (Contains modified Copernicus Sentinel data 2025), CC BY-NC-SA 4.0\n"
        "Heights: Mapzen Terrain Tiles (SRTM, GMTED2010, 3DEP: U.S. Geological Survey; ETOPO1: U.S. NOAA; and others, see Docs/THIRD_PARTY_LICENSES.md)\n"
        "Night lights, clouds and stars: Solar System Scope https://www.solarsystemscope.com, CC BY 4.0";
    ImDrawList* draw = ImGui::GetBackgroundDrawList();
    const ImGuiViewport* viewport = ImGui::GetMainViewport();
    ImFont* font = ImGui::GetFont();
    const float size = ImGui::GetFontSize() * 0.75f;
    const ImVec2 extent = font->CalcTextSizeA(size, FLT_MAX, 0.0f, kText);
    const ImVec2 at(viewport->Pos.x + 10.0f, viewport->Pos.y + viewport->Size.y - extent.y - 8.0f);
    draw->AddRectFilled(ImVec2(at.x - 4.0f, at.y - 2.0f), ImVec2(at.x + extent.x + 4.0f, at.y + extent.y + 2.0f), IM_COL32(0, 0, 0, 110));
    draw->AddText(font, size, at, IM_COL32(230, 230, 230, 255), kText);
}
