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
    constexpr Pace kPaces[] = { { "Stop", 0.0 }, { "x1", 1.0 }, { "10m", 600.0 }, { "3h", 10800.0 }, { "5d", 432000.0 }, { "1mo", 2629800.0 }, { "1y", 31557600.0 } };
    // The planets are not known well enough before and after.
    const double kFirstDay = DaysFromUnix(-5364662400.0), kLastDay = DaysFromUnix(2556143999.0);   // 1800 to 2050

    struct Goal { const char* name; LongitudeLatitude place; double distance; };
    constexpr Goal kGoals[] = {
        { "Whole Earth", { 127.0, 20.0 }, 1.9e7 }, { "Korea", { 127.5, 36.3 }, 1.4e6 }, { "Seoul", { 126.985, 37.54 }, 2.4e4 },
        { "Jeju", { 126.55, 33.37 }, 8.0e4 }, { "Mt. Fuji", { 138.73, 35.36 }, 2.5e4 }, { "Everest", { 86.925, 27.988 }, 3.0e4 }, { "Alps", { 9.5, 46.2 }, 1.2e6 },
        { "Florida", { -80.4, 25.8 }, 2.0e5 }, { "Grand Canyon", { -112.1, 36.1 }, 6.0e4 },
        // To go under water.
        { "Hawaii", { -156.75, 20.84 }, 7.0e4 }, { "Coral reef", { 145.95, -16.75 }, 1.2e4 }, { "Mariana Trench", { 142.2, 11.36 }, 2.0e3 } };

    // How large each is at least, in pixels of a picture 1080 high, and no larger than this part of the way
    // from the Earth to the Sun. So that they can be seen from far away.
    struct NiceSize { double pixels, most; };
    constexpr NiceSize kNiceSizes[kBodyCount] = { { 20.0, 0.12 }, { 4.0, 0.06 }, { 6.0, 0.08 }, { 6.0, 0.08 }, { 3.0, 0.03 }, { 5.0, 0.08 },
        { 12.0, 0.8 }, { 10.0, 0.8 }, { 8.0, 0.8 }, { 8.0, 0.8 }, { 3.5, 0.5 } };
    // From how far each is looked at, in its radii.
    double DistanceTo(Body body)
    {
        return body == Body::Sun ? 1.3e12 : body == Body::Earth ? 1.6e9 : InfoOf(body).radius * (body == Body::Saturn ? 7.0 : 4.2);
    }
    constexpr float kColors[kBodyCount][3] = { { 1.0f, 0.8f, 0.4f }, { 0.55f, 0.5f, 0.45f }, { 0.8f, 0.65f, 0.35f }, { 0.25f, 0.5f, 0.9f }, { 0.5f, 0.5f, 0.5f },
        { 0.8f, 0.35f, 0.2f }, { 0.75f, 0.55f, 0.4f }, { 0.8f, 0.7f, 0.45f }, { 0.4f, 0.75f, 0.8f }, { 0.25f, 0.4f, 0.9f }, { 0.55f, 0.42f, 0.35f } };

    // Must match WarmthColor in globe.hlsli.
    struct Warmth { float degrees; float color[3]; };
    constexpr Warmth kWarmth[] = { { -40.0f, { 0.36f, 0.20f, 0.55f } }, { -20.0f, { 0.20f, 0.36f, 0.78f } }, { -5.0f, { 0.60f, 0.80f, 0.93f } }, { 5.0f, { 0.55f, 0.77f, 0.55f } },
        { 15.0f, { 0.96f, 0.86f, 0.42f } }, { 25.0f, { 0.92f, 0.52f, 0.22f } }, { 35.0f, { 0.70f, 0.12f, 0.12f } } };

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
    FindBalls();
}

void EarthScene::Open()
{
    const std::filesystem::path textures = GetResourcePath() / L"Textures";
    globe = std::make_unique<ZNGlobe>(textures / L"earth_night.jpg", textures / L"earth_clouds.jpg", textures / L"milky_way.jpg");
    const std::filesystem::path downloads = GetResourcePath() / L"Downloads";
    pictures = std::make_unique<GroundPictures>(GroundPictures::Options{ kPictures, downloads / L"s2cloudless-2025", kFinestPicture, 1200 });
    heights = std::make_unique<GroundHeights>(GroundHeights::Options{ kHeights, downloads / L"terrarium", kFinestHeights, 300 });
    view.SetHeights(heights.get());
    calculating = std::async(std::launch::async, [file = GetResourcePath() / L"Globe" / L"ground.json"] { return std::make_unique<ClimateYear>(GroundMap::Read(file)); });
}

void EarthScene::Update(float deltaTime)
{
    if (!globe)
        Open();
    pictures->Update(deltaTime);
    heights->Update(deltaTime);
    wavesFor += deltaTime;
    // When days go by faster than they can be seen, always the same hour: day and night would only flicker.
    const bool wholeDays = !inSpace && kPaces[pace].seconds > 86400.0;
    waiting = (wholeDays ? waiting : 0.0) + kPaces[pace].seconds * deltaTime / 86400.0;
    const double step = wholeDays ? std::floor(waiting) : waiting;
    waiting -= step;
    days = std::clamp(days + step, kFirstDay, kLastDay);
    UpdateClimate();
    UpdateWeather(deltaTime);

    if (const ZNWindow* window = ZNWindowContext::GetInstance().GetWindow(); window && window->Height() > 0)
    {
        const double aspect = static_cast<double>(window->Width()) / window->Height();
        view.SetAspect(aspect);
        space.SetAspect(aspect);
        eye.SetAspect(aspect);
    }
    const auto axis = [](KEY_TYPE more, KEY_TYPE less) { return (IsDown(more) ? 1.0 : 0.0) - (IsDown(less) ? 1.0 : 0.0); };
    const double sideways = axis(KEY_TYPE::KEY_D, KEY_TYPE::KEY_A), ahead = axis(KEY_TYPE::KEY_W, KEY_TYPE::KEY_S);
    const double closer = axis(KEY_TYPE::KEY_E, KEY_TYPE::KEY_Q);
    if (inSpace)
    {
        if (sideways != 0.0 || ahead != 0.0)
            space.Drag(-0.3 * sideways * deltaTime, 0.3 * ahead * deltaTime);
        if (closer != 0.0)
            space.Zoom(5.0 * closer * deltaTime);
        space.Update(deltaTime, days);
        if (space.IsBackAtEarth())
        {
            inSpace = false;
            const Double3 from = TurnToEarth(space.GetEye() - PositionOf(Body::Earth, days), days);
            view.LookAt(ToLongitudeLatitude(from), from.Length() - kEarthRadius);
            if (landing.distance > 0.0)
                view.FlyTo(landing.place, landing.distance);
            else
                view.Zoom(2.0);
            landing.distance = 0.0;
        }
    }
    else
    {
        if (sideways != 0.0 || ahead != 0.0)
            view.Move(0.6 * sideways * deltaTime, 0.6 * ahead * deltaTime);
        if (closer != 0.0)
            view.Zoom(5.0 * closer * deltaTime);
        // Until a point of the finest picture is 2.5 pixels large.
        const double metres = 2.0 * 3.14159265358979 * kEarthRadius * std::cos(view.GetPlace().latitude * 3.14159265358979 / 180.0) / std::ldexp(256.0, kFinestPicture);
        view.SetNearestToLand(std::max(metres / 2.5 * 1080.0 / (2.0 * view.GetHalfHeight()), GlobeView::kNearest));
        view.Update(deltaTime);
        const bool isOut = view.GetDistance() > 0.97 * GlobeView::kFarthest && !view.IsFlying();
        if (isOut && (chosen >= 0 || closer < 0.0))
            LeaveEarth();
    }
    FindBalls();
    if (showWind && !inSpace)
        wind.Update(air, view, deltaTime);
}

void EarthScene::UpdateClimate()
{
    if (calculating.valid() && calculating.wait_for(std::chrono::seconds(0)) == std::future_status::ready)
    {
        try
        {
            climate = calculating.get();
        }
        catch (const std::exception& error)
        {
            ZNLOG_ERROR(LogChannel::Scene, "No climate: %s", error.what());
        }
    }
    if (climate && std::fabs(days - todayDays) > 0.1)
    {
        today = climate->All(days);
        todayDays = days;
    }
}

void EarthScene::UpdateWeather(float deltaTime)
{
    newHours.clear();
    if (!climate || !globe)
        return;
    if (!weather)
        weather = std::make_unique<WeatherAhead>(*climate, days);
    weather->SetDay(days);

    const auto take = [&] {
        std::vector<AirCell> hour;
        if (!weather->Take(hour))
            return false;
        air = hour;
        newHours.push_back(std::move(hour));
        ++hoursTaken;
        return true;
    };
    constexpr int kMostInFrame = 8;
    if (hoursTaken < WeatherAhead::kHoursFirst)
    {
        for (int i = 0; i < kMostInFrame && hoursTaken < WeatherAhead::kHoursFirst && take(); ++i) {}
        return;
    }
    weatherShown = std::clamp(weatherShown + (clouds == 2 ? 0.5f : -1.0f) * deltaTime, 0.0f, 1.0f);
    // At most a day in a second: faster it would only flicker.
    hourShare += std::min(kPaces[pace].seconds, 86400.0) * deltaTime / WeatherAhead::kHour;
    for (int i = 0; hourShare >= 1.0 && i < kMostInFrame && take(); ++i)
        hourShare -= 1.0;
    hourShare = std::min(hourShare, 1.0);   // waits for the next hour
}

// From here on around the whole solar system.
void EarthScene::LeaveEarth()
{
    space.Start(TurnFromEarth(view.GetEye(), days), TurnFromEarth(view.GetUp(), days), days);
    inSpace = true;
    if (chosen >= 0)
        space.GoTo(static_cast<Body>(chosen), DistanceTo(static_cast<Body>(chosen)), days);
    else
        space.Zoom(-1.0);
    chosen = -1;
}

void EarthScene::GoTo(Body body)
{
    landing.distance = 0.0;
    if (inSpace)
        space.GoTo(body, DistanceTo(body), days);
    else
    {
        chosen = static_cast<int>(body);
        view.FlyTo(view.GetPlace(), GlobeView::kFarthest);
    }
}

void EarthScene::GoTo(const LongitudeLatitude& place, double distance)
{
    chosen = -1;
    if (inSpace)
    {
        landing = { place, distance };
        space.GoTo(Body::Earth, 0.95 * SpaceView::kBackAt, TurnFromEarth(ToPosition(place), days));
    }
    else
    {
        view.FaceNorth();
        view.FlyTo(place, distance);
    }
}

void EarthScene::FindBalls()
{
    const Double3 earth = PositionOf(Body::Earth, days);
    // From the middle of the Earth, on its axes. The view of it is the picture as it is, unless it is shown larger.
    Double3 at = view.GetEye();
    earthSize = 1.0;
    const auto shownRadius = [&](Body body, double away) {
        const NiceSize& nice = kNiceSizes[static_cast<uint32>(body)];
        const double pixel = 2.0 * view.GetHalfHeight() / 1080.0 * away, radius = InfoOf(body).radius;
        const double least = (body == Body::Sun ? 1.6 : 0.8) * pixel;   // a dot, or nothing would be left
        const double size = inSpace && niceSizes ? std::min(nice.pixels * pixel, std::max(nice.most * kAstronomicalUnit, radius)) : 0.0;
        return std::max({ radius, least, size });
    };
    if (inSpace)
    {
        at = TurnToEarth(space.GetEye() - earth, days);
        earthSize = shownRadius(Body::Earth, at.Length()) / kEarthRadius;
        eye.SetEye(at * (1.0 / earthSize), TurnToEarth(space.GetRight(), days), TurnToEarth(space.GetUp(), days), TurnToEarth(space.GetForward(), days));
    }
    else
        eye = view;

    balls.clear();
    const Double3 up = at.Normalized();
    for (uint32 i = 0; i < kBodyCount; ++i)
    {
        const Body body = static_cast<Body>(i);
        const Double3 position = PositionOf(body, days);
        ZNPlanets::Ball ball;
        ball.body = body;
        ball.middle = TurnToEarth(position - earth, days) - at;
        const double away = ball.middle.Length();
        ball.radius = shownRadius(body, away);
        if (!inSpace && (body == Body::Sun || body == Body::Earth))   // the sky and the ground are these
            continue;
        // The ground is drawn when it is more than a dot.
        if (body == Body::Earth && ball.radius > 7.0 * 2.0 * view.GetHalfHeight() / 1080.0 * away)
            continue;
        // Below the sea there is no sky, and its surface is drawn with it.
        if (!inSpace && view.IsDiving() && (view.GetAltitude() < 2.0 || Double3::Dot(ball.middle, up) < 0.01 * away))
            continue;
        // Not inside the Earth that is shown larger.
        if (inSpace && body == Body::Moon && (position - earth).Length() < 2.0 * (kEarthRadius * earthSize + ball.radius))
            continue;
        const BodyAxes axes = AxesOf(body, days);
        ball.axes = { TurnToEarth(axes.x, days), TurnToEarth(axes.y, days), TurnToEarth(axes.z, days) };
        ball.toSun = TurnToEarth(position * -1.0, days).Normalized();
        if (body == Body::Moon)
        {
            ball.shade = TurnToEarth(earth - position, days);
            ball.shadeRadius = 1.01 * kEarthRadius;   // with its air
        }
        if (body == Body::Sun)   // too bright for its surface, until it is large
            ball.brightness = static_cast<float>(1.0 + 30.0 * std::clamp(1.0 - std::log(ball.radius / away / 0.004) / std::log(20.0), 0.0, 1.0));
        else
            ball.brightness = 0.95f;
        balls.push_back(ball);
    }
}

bool EarthScene::FindOnScreen(const Double3& fromEye, float& x, float& y) const
{
    const double ahead = Double3::Dot(fromEye, eye.GetForward());
    if (ahead <= 0.0)
        return false;
    x = static_cast<float>(0.5 + 0.5 * Double3::Dot(fromEye, eye.GetRight()) / (ahead * eye.GetHalfWidth()));
    y = static_cast<float>(0.5 - 0.5 * Double3::Dot(fromEye, eye.GetUp()) / (ahead * eye.GetHalfHeight()));
    return x > 0.0f && x < 1.0f && y > 0.0f && y < 1.0f;
}

void EarthScene::DrawScenery(ZNRenderCommands& commands, ZNRenderTexture& target) const
{
    if (!globe)
        return;
    ZNGlobe::Look look;
    const Double3 earth = PositionOf(Body::Earth, days);
    look.sun = SunDirection(days);
    if (!dayAndNight)
    {
        // Out in space it is where it is.
        const double share = inSpace ? std::clamp(std::log(eye.GetEye().Length() / 6.0e7) / std::log(4.0), 0.0, 1.0) : 0.0;
        look.sun = (AlwaysDay(eye) * (1.0 - share) + look.sun * share).Normalized();
    }
    else
    {
        look.moon = TurnToEarth(PositionOf(Body::Moon, days) - earth, days);
        look.moonRadius = InfoOf(Body::Moon).radius;
    }
    look.hours = &newHours;
    look.firstHour = hoursTaken - newHours.size();
    look.weather = weatherShown;
    look.hourShare = static_cast<float>(hourShare);
    look.wind = showWind && !inSpace && !air.empty() ? &wind : nullptr;
    if (climate)
    {
        look.showSeasons = showSeasons;
        look.land = &climate->GetGround().land;
        look.climate = &today;
        look.climateAcross = climate->GetGround().across;
        look.climateDays = todayDays;
        look.showWarmth = showWarmth && !inSpace;
    }
    look.sunRadius = InfoOf(Body::Sun).radius / earth.Length();
    look.sunDisc = !inSpace;
    look.earthSize = earthSize;
    look.balls = balls;
    look.siderealAngle = SiderealAngle(days);
    look.showPatches = showPatches;
    look.seconds = wavesFor;
    // One picture of them is too coarse from close by.
    look.clouds = clouds > 0 && !(showWarmth && !inSpace) ? static_cast<float>(std::clamp((eye.GetAltitude() - 1.5e6) / 3.0e6, 0.0, 1.0)) : 0.0f;
    if (look.wind)   // or it could not be seen in front of them
        look.clouds *= 0.3f;
    const double height = std::max(eye.GetAltitude(), 1.0);
    // From close by a town is many pixels and needs less.
    look.closeness = static_cast<float>(1.0 - std::clamp(std::log(height / 3e4) / std::log(30.0), 0.0, 1.0));
    // No stars by day, as soon as there is air above the eye.
    if (dayAndNight && !nightClose && !inSpace)
    {
        const double close = 1.0 - std::clamp(std::log(height / 1.5e5) / std::log(8.0), 0.0, 1.0);
        look.sun = (look.sun * (1.0 - close) + AlwaysDay(eye) * close).Normalized();
        look.nightLights *= static_cast<float>(1.0 - close);
    }
    const double daylight = std::clamp(0.5 + 4.0 * Double3::Dot(look.sun, eye.GetEye().Normalized()), 0.0, 1.0);
    look.starlight *= static_cast<float>(1.0 - daylight * std::clamp(1.0 - std::log(height / 3e4) / std::log(10.0), 0.0, 1.0));
    look.nightLights *= static_cast<float>(std::clamp(eye.GetAltitude() / 8e6, 0.2, 1.0));
    for (ZNPlanets::Ball& ball : look.balls)
        if (ball.body != Body::Moon && !inSpace)
            ball.brightness *= look.starlight;
    if (inSpace && showOrbits)
        for (uint32 i = 1; i < kBodyCount; ++i)
        {
            const Body body = static_cast<Body>(i);
            const bool isMoon = body == Body::Moon;
            // Not from close by, where it is a line through the picture.
            const Double3 middle = TurnToEarth(PositionOf(isMoon ? Body::Earth : body, days) - earth, days) - eye.GetEye() * earthSize;
            const double radius = isMoon ? kEarthRadius : InfoOf(body).radius, away = middle.Length();
            ZNPlanets::Orbit orbit;
            orbit.strength = static_cast<float>(0.55 * std::clamp((away / radius - 12.0) / 40.0, 0.0, 1.0));
            if (isMoon)   // and not when it is a dot
                orbit.strength *= static_cast<float>(std::clamp(3.0 - away / 2.5e10, 0.0, 1.0));
            if (orbit.strength <= 0.0f)
                continue;
            orbit.points = OrbitOf(body, days, 361);
            for (Double3& point : orbit.points)
                point = isMoon ? TurnToEarth(point, days) + middle : TurnToEarth(point - earth, days) - eye.GetEye() * earthSize;
            orbit.color = ZNVector3(kColors[i][0], kColors[i][1], kColors[i][2]);
            look.orbits.push_back(std::move(orbit));
        }
    globe->Draw(commands, eye, look, *pictures, *heights, target);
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
        pressedX = event.x;
        pressedY = event.y;
        if (dragging && !inSpace)
            view.Grab(x, y);
    }
    else if (event.state == MOUSE_STATE::UP)
    {
        // A click on a planet goes there.
        if (dragging && inSpace && std::abs(event.x - pressedX) + std::abs(event.y - pressedY) < 5)
        {
            const ZNPlanets::Ball* nearest = nullptr;
            float least = 0.03f, atX, atY;
            for (const ZNPlanets::Ball& ball : balls)
                if (FindOnScreen(ball.middle, atX, atY))
                    if (const float off = std::hypot(atX - static_cast<float>(x), atY - static_cast<float>(y)) - static_cast<float>(ball.radius / ball.middle.Length()); off < least)
                    {
                        least = off;
                        nearest = &ball;
                    }
            if (nearest && nearest->body != space.GetTarget())
                GoTo(nearest->body);
        }
        dragging = turning = false;
        view.Release();
    }
    else if (inSpace && (dragging || turning))
        space.Drag(static_cast<double>(event.x - lastX) / window->Width(), static_cast<double>(event.y - lastY) / window->Height());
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
    {
        if (inSpace)
            space.Zoom(io.MouseWheel);
        else if (io.MouseWheel < 0.0f && view.GetDistance() > 0.97 * GlobeView::kFarthest)
            LeaveEarth();
        else
            view.Zoom(io.MouseWheel, io.MousePos.x / io.DisplaySize.x, io.MousePos.y / io.DisplaySize.y);
    }

    // A click on a panel: letting go does not arrive here.
    if (io.WantCaptureMouse && (dragging || turning))
    {
        dragging = turning = false;
        view.Release();
    }

    UILayout::BeginScenePanel("Earth");
    RenderPlace();
    ImGui::Dummy(ImVec2(0.0f, 4.0f));
    UILayout::Choose("tab", { "Go to", "Time", "View" }, tab);
    if (tab == 0)
        RenderGoals();
    else if (tab == 1)
    {
        RenderTime();
        if (!inSpace && climate)
            RenderClimate();
        if (!inSpace && !air.empty())
            RenderAir();
    }
    else
        RenderView();
    ImGui::End();
    if (!inSpace && climate && showWarmth)
        RenderWarmth();
    if (inSpace && showNames)
        RenderNames();
    RenderSources();
}

void EarthScene::RenderPlace()
{
    if (inSpace)
    {
        const Body body = space.GetTarget();
        const auto length = [](const char* label, double metres) {
            if (metres > 0.05 * kAstronomicalUnit)
                UILayout::Value(label, "%.2f AU", metres / kAstronomicalUnit);
            else
                UILayout::Value(label, metres > 1e10 ? "%.1f million km" : "%.0f km", metres > 1e10 ? metres / 1e9 : metres / 1000.0);
        };
        UILayout::Value("Looks at", "%s", InfoOf(body).name);
        length("From", space.GetDistance());
        if (body == Body::Earth || body == Body::Sun)
            length("Sun to Earth", PositionOf(Body::Earth, days).Length());
        else
        {
            length("To the Sun", PositionOf(body, days).Length());
            length("To the Earth", (PositionOf(body, days) - PositionOf(Body::Earth, days)).Length());
        }
        return;
    }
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
}

void EarthScene::RenderGoals()
{
    const auto button = [](const char* name, int column, int columns) {
        if (column % columns != 0)
            ImGui::SameLine();
        const ImGuiStyle& style = ImGui::GetStyle();
        return ImGui::Button(name, ImVec2((ImGui::GetContentRegionMax().x - style.WindowPadding.x - (columns - 1) * style.ItemSpacing.x) / columns, 0.0f));
    };
    UILayout::Section("Planets");
    for (uint32 i = 0; i < kBodyCount; ++i)
        if (button(InfoOf(static_cast<Body>(i)).name, static_cast<int>(i), 4))
            GoTo(static_cast<Body>(i));

    UILayout::Section("Eclipses");
    // One or a few hours before, ten minutes in a second.
    if (button("Sun, 2 Aug 2027", 0, 2))
    {
        days = DaysFromUnix(1817197800.0);
        dayAndNight = true;
        pace = 2;
        GoTo({ 30.0, 27.0 }, 9.0e6);
    }
    if (button("Moon, 14 Mar 2025", 1, 2))
    {
        days = DaysFromUnix(1741924800.0);
        pace = 2;
        GoTo(Body::Moon);
    }

    UILayout::Section("On the Earth");
    for (int i = 0; i < IM_ARRAYSIZE(kGoals); ++i)
    {
        if (button(kGoals[i].name, i, 3))
            GoTo(kGoals[i].place, kGoals[i].distance);
    }
}

void EarthScene::RenderView()
{
    if (inSpace)
    {
        UILayout::Checkbox("Nice sizes", &niceSizes);
        UILayout::Checkbox("Paths", &showOrbits);
        UILayout::Checkbox("Names", &showNames);
        UILayout::Section("Clouds");
        UILayout::Choose("clouds", { "None", "Picture", "Weather" }, clouds);
        UILayout::Hint("Click a planet: go there. Drag: around it.\nWheel, Q and E: closer or further.\nNice sizes: from far away larger than they are.");
        return;
    }
    UILayout::Checkbox("Day and night (L)", &dayAndNight);
    if (dayAndNight)
        UILayout::Checkbox("Night close to the ground", &nightClose);
    UILayout::Checkbox("Snow, ice and leaves", &showSeasons);
    UILayout::Checkbox("Temperature", &showWarmth);
    UILayout::Checkbox("Wind", &showWind);
    UILayout::Checkbox("Edges of the pieces", &showPatches);
    UILayout::Section("Clouds, from far away");
    UILayout::Choose("clouds", { "None", "Picture", "Weather" }, clouds);
    if (globe)
        UILayout::Value("Pieces", "%zu", globe->CountPatches());
    if (pictures)
        UILayout::Value("Pictures", pictures->IsOffline() ? "%zu, no connection" : pictures->CountWaiting() > 0 ? "%zu, loading" : "%zu", pictures->CountReady());
    UILayout::Hint("Drag: turn the globe. Wheel, two fingers, Q and E: closer or further.\nRight button: turn and slant the view. R: north is up.\nCloser to the sea, and on through it: down to the bottom.\nFurther out: the Moon and the planets.");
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

    float year = static_cast<float>(static_cast<int>(date.year()));
    if (UILayout::Slider("Year", &year, 1800.0f, 2050.0f, "%.0f"))
        days += (sys_days(std::chrono::year(static_cast<int>(std::round(year))) / date.month() / std::min(date.day(), std::chrono::day(28))) - today).count();
    float hour = static_cast<float>(inDay * 24.0), day = static_cast<float>((today - newYear).count() + 1);
    if (UILayout::Slider("Hour", &hour, 0.0f, 23.99f, "%.1f"))
        days += hour / 24.0 - inDay;
    const float before = day;
    if (UILayout::Slider("Day", &day, 1.0f, 365.0f, "%.0f"))
        days += std::round(day) - before;

    std::vector<const char*> names;
    for (const Pace& each : kPaces)
        names.push_back(each.name);
    UILayout::Section("In a second");
    UILayout::Choose("pace", names, pace);
    if (ImGui::Button("Now"))
        days = Now();
}

// The mean of the day, as it is every year.
void EarthScene::RenderClimate()
{
    const LongitudeLatitude place = view.GetPlace();
    // The fine heights end before the poles.
    const GroundMap& ground = climate->GetGround();
    const bool isPole = std::fabs(place.latitude) > 85.0;
    const float height = isPole ? ground.height[ground.Find(place)] : static_cast<float>(view.GetGroundHeight());
    const bool isSea = isPole ? ground.land[ground.Find(place)] < 0.5f : height <= 0.0f;
    const auto degrees = [&](const ClimateCell& cell) { return isSea ? cell.sea : cell.LandAt(height); };
    const ClimateCell now = climate->At(place, days);

    UILayout::Section("Mean of the day here");
    UILayout::Value(isSea ? "Sea" : "Temperature", "%.0f \xC2\xB0""C", degrees(now));
    if (isSea)
        UILayout::Value("Ice", "%.0f %%", 100.0f * now.Ice());
    else
        UILayout::Value("Snow", "%.0f mm of water", now.SnowAt(height));
    UILayout::Value("Whole Earth", "%.1f \xC2\xB0""C", climate->Sum(days).temperature);

    // From January to December, and today.
    constexpr int kPoints = 73;
    constexpr double kFirst = 9496.5, kYear = 365.2422;   // 1 January 2026
    float values[kPoints], low = 0.0f, high = 0.0f;
    for (int i = 0; i < kPoints; ++i)
    {
        values[i] = degrees(climate->At(place, kFirst + i * kYear / (kPoints - 1)));
        low = (std::min)(low, values[i]);
        high = (std::max)(high, values[i]);
    }
    const ImVec2 size(ImGui::GetContentRegionAvail().x, 70.0f), corner = ImGui::GetCursorScreenPos(), end(corner.x + size.x, corner.y + size.y);
    const auto at = [&](float share, float value) { return ImVec2(corner.x + size.x * share, end.y - 4.0f - (size.y - 8.0f) * (value - low) / (std::max)(high - low, 1.0f)); };
    ImDrawList* draw = ImGui::GetWindowDrawList();
    draw->AddRectFilled(corner, end, IM_COL32(255, 255, 255, 255));
    draw->AddLine(at(0.0f, 0.0f), at(1.0f, 0.0f), IM_COL32(170, 170, 170, 255));
    for (int i = 0; i < kPoints; ++i)
        draw->PathLineTo(at(static_cast<float>(i) / (kPoints - 1), values[i]));
    draw->PathStroke(IM_COL32(0, 70, 190, 255), 0, 2.0f);
    const float today01 = static_cast<float>((days - kFirst) / kYear - std::floor((days - kFirst) / kYear));
    draw->AddCircleFilled(at(today01, degrees(now)), 4.5f, IM_COL32(200, 70, 0, 255));
    draw->AddRect(corner, end, IM_COL32(0, 0, 0, 255));
    ImGui::Dummy(size);
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("January to December, %.0f to %.0f \xC2\xB0""C", *std::min_element(values, values + kPoints), *std::max_element(values, values + kPoints));
}

void EarthScene::RenderAir()
{
    const Double3 at = ToPosition(view.GetPlace()).Normalized();
    const ZNVector3 flow = WindLines::WindAt(air, at);
    const Double3 east = Double3{ -at.z, 0.0, at.x }.Normalized(), north = Double3::Cross(east, at), blows = { flow.x, flow.y, flow.z };
    const double toEast = Double3::Dot(blows, east), toNorth = Double3::Dot(blows, north);
    constexpr const char* kFrom[] = { "N", "NE", "E", "SE", "S", "SW", "W", "NW" };
    const double turn = std::atan2(-toEast, -toNorth) / (2.0 * 3.14159265358979) * 8.0;
    UILayout::Section("Wind here, calculated");
    UILayout::Value("From", "%s, %.0f m/s", kFrom[static_cast<int>(std::floor(turn + 8.5)) % 8], std::hypot(toEast, toNorth));
    UILayout::Hint("A weather like it could be on this day,\nnot that of the real one.");
}

void EarthScene::RenderWarmth()
{
    ImDrawList* draw = ImGui::GetBackgroundDrawList();
    const ImGuiViewport* viewport = ImGui::GetMainViewport();
    constexpr int kCount = IM_ARRAYSIZE(kWarmth);
    constexpr float kWide = 56.0f, kHigh = 14.0f;
    const ImVec2 from(std::round(viewport->Pos.x + 0.5f * (viewport->Size.x - kWide * (kCount - 1))), viewport->Pos.y + 44.0f);
    const auto color = [](const Warmth& one) { return ImGui::ColorConvertFloat4ToU32(ImVec4(one.color[0], one.color[1], one.color[2], 1.0f)); };
    draw->AddRectFilled(ImVec2(from.x - 24.0f, from.y - 8.0f), ImVec2(from.x + kWide * (kCount - 1) + 24.0f, from.y + kHigh + ImGui::GetTextLineHeight() + 8.0f), IM_COL32(0, 0, 0, 130));
    for (int i = 0; i < kCount; ++i)
    {
        const float x = from.x + kWide * i;
        if (i + 1 < kCount)
            draw->AddRectFilledMultiColor(ImVec2(x, from.y), ImVec2(x + kWide, from.y + kHigh), color(kWarmth[i]), color(kWarmth[i + 1]), color(kWarmth[i + 1]), color(kWarmth[i]));
        char text[16];
        snprintf(text, sizeof(text), "%.0f\xC2\xB0", kWarmth[i].degrees);
        draw->AddText(ImVec2(std::round(x - 0.5f * ImGui::CalcTextSize(text).x), from.y + kHigh + 3.0f), IM_COL32(230, 230, 230, 255), text);
    }
}

void EarthScene::RenderNames()
{
    ImDrawList* draw = ImGui::GetBackgroundDrawList();
    const ImGuiViewport* viewport = ImGui::GetMainViewport();
    const double pixel = 2.0 * eye.GetHalfHeight() / viewport->Size.y;
    std::vector<ImVec2> taken;
    // The Sun first, then from the outside in: names on top of each other are left out.
    const auto show = [&](Body body, const Double3& middle, double radius) {
        float x, y;
        const double away = middle.Length();
        if (!FindOnScreen(middle, x, y) || radius > 0.25 * away)
            return;
        // Not for one behind another.
        for (const ZNPlanets::Ball& other : balls)
            if (const double nearer = other.middle.Length(); other.body != body && nearer < away
                && Double3::Cross(other.middle, middle).Length() < other.radius * away && Double3::Dot(other.middle, middle) > 0.0)
                return;
        const ImVec2 size = ImGui::CalcTextSize(InfoOf(body).name);
        const ImVec2 at(std::round(viewport->Pos.x + x * viewport->Size.x + static_cast<float>(radius / away / pixel) + 6.0f),
                        std::round(viewport->Pos.y + y * viewport->Size.y - 0.5f * size.y));
        for (const ImVec2& other : taken)
            if (std::fabs(other.x - at.x) < 60.0f && std::fabs(other.y - at.y) < size.y)
                return;
        taken.push_back(at);
        draw->AddText(ImVec2(at.x + 1.0f, at.y + 1.0f), IM_COL32(0, 0, 0, 200), InfoOf(body).name);
        draw->AddText(at, IM_COL32(225, 225, 235, 230), InfoOf(body).name);
    };
    const auto find = [&](Body body) {
        for (const ZNPlanets::Ball& ball : balls)
            if (ball.body == body)
                show(body, ball.middle, ball.radius);
    };
    find(space.GetTarget());
    find(Body::Sun);
    if (std::none_of(balls.begin(), balls.end(), [](const auto& ball) { return ball.body == Body::Earth; }))
        show(Body::Earth, eye.GetEye() * -earthSize, kEarthRadius * earthSize);
    for (int i = kBodyCount - 1; i > 0; --i)
        if (static_cast<Body>(i) != space.GetTarget())
            find(static_cast<Body>(i));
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
