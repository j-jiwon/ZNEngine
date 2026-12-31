#include "ZNGlobe.h"
#include "ZNFramework.h"
#include "GlobeConstants.h"
#include "ZNFramework/Globe/GlobePatches.h"
#include "ZNFramework/Graphics/EarthTiles.h"
#include "ZNFramework/Graphics/ZNPipeline.h"
#include "ZNFramework/Graphics/ZNRenderCommands.h"
#include "ZNFramework/Graphics/ZNRenderTexture.h"
#include "ZNFramework/Graphics/Platform/GraphicsAPI.h"
#include <algorithm>
#include <cmath>
#include <vector>

using namespace ZNFramework;

namespace
{
	constexpr size_t kMostPatches = 800;
	constexpr uint64 kFramesToDraw = 4;
	constexpr size_t kReady = 500;          // patches made ahead: a new one takes long to make, to fill it again does not
	constexpr size_t kMostMadeAgain = 24;   // patches in a frame, when better heights came in
	constexpr uint32 kHeightsAbove = 3;     // 256 heights are enough for 8 patches side by side

	// The waves in globe.hlsli are the same again after so many metres and seconds.
	constexpr double kWavePeriod = 4096.0, kWaveSeconds = 600.0;
	constexpr double kNoAir = 2000.0;       // radii of the Earth
	constexpr double kFadeSeconds = 0.25;   // from a coarse picture to a finer one

	// Must match globe.hlsli.
	struct PatchConstants { ZNVector3 offset; float mix; float part[4], coarsePart[4]; ZNVector3 wave; float photo; };
	static_assert(sizeof(PatchConstants) == 64);

	// Must match season.hlsli.
	struct SeasonCell { float snow[4]; float rest[4]; };
	constexpr uint32 kSeasonSize = 512;

	// For the waves: a place in metres that a float can hold.
	ZNVector3 InWaves(const Double3& place)
	{
		return Double3{ std::fmod(place.x, kWavePeriod), std::fmod(place.y, kWavePeriod), std::fmod(place.z, kWavePeriod) }.ToFloat();
	}

	// An eye at (0, 0, 0). It sees from a part of its height above the ground to the horizon, no further.
	ZNMatrix4 ViewProjection(const GlobeView& view)
	{
		const Double3 &r = view.GetRight(), &u = view.GetUp(), &f = view.GetForward();
		const double height = std::max(view.GetAltitude(), 0.0);
		const double nearest = 0.1 * view.GetClearance();   // the surface of the sea is not a mesh while it dives
		const double farthest = 1.05 * std::sqrt(height * (2.0 * kEarthRadius + height)) + height + std::sqrt(2.0 * kEarthRadius * kHighest);
		const double x = 1.0 / view.GetHalfWidth(), y = 1.0 / view.GetHalfHeight(), z = farthest / (farthest - nearest);
		const auto row = [&](double right, double up, double forward, double depth, double w) {
			return ZNVector4(static_cast<float>(right * x), static_cast<float>(up * y), static_cast<float>(forward * z + depth), static_cast<float>(w)); };
		return ZNMatrix4(row(r.x, u.x, f.x, 0.0, f.x), row(r.y, u.y, f.y, 0.0, f.y), row(r.z, u.z, f.z, 0.0, f.z), row(0.0, 0.0, 0.0, -z * nearest, 0.0));
	}

	SkyConstants SkyFor(const GlobeView& view, const ZNGlobe::Look& look)
	{
		// From very far away the air is nothing, and floats are not good enough for it: as if the Earth was behind.
		const Double3 eye = view.GetEye().Length() < kNoAir * kEarthRadius ? view.GetEye() * (1.0 / kEarthRadius) : view.GetForward() * kNoAir;
		SkyConstants constants = {
			view.GetForward().ToFloat(), static_cast<float>(view.GetHalfWidth()),
			view.GetRight().ToFloat(), static_cast<float>(view.GetHalfHeight()),
			view.GetUp().ToFloat(), look.starlight,
			eye.ToFloat(), 0.0f, look.sun.ToFloat(), 0.0f, {} };

		// From the Earth to the sky, which does not turn with it, and on to the Milky Way (J2000).
		const double c = std::cos(look.siderealAngle), s = std::sin(look.siderealAngle);
		const Double3 equator[3] = { { c, 0.0, -s }, { s, 0.0, c }, { 0.0, 1.0, 0.0 } };
		constexpr double kGalaxy[3][3] = {
			{ -0.0548755604, -0.8734370902, -0.4838350155 },
			{  0.4941094279, -0.4448296300,  0.7469822445 },
			{ -0.8676661490, -0.1980763734,  0.4559837762 } };
		Double3 galaxy[3];
		for (int i = 0; i < 3; ++i)
			galaxy[i] = equator[0] * kGalaxy[i][0] + equator[1] * kGalaxy[i][1] + equator[2] * kGalaxy[i][2];
		const Double3 rows[3] = { galaxy[0], galaxy[2] * -1.0, galaxy[1] * -1.0 };
		for (int i = 0; i < 3; ++i)
		{
			const ZNVector3 row = rows[i].ToFloat();
			constants.toStars[i][0] = row.x;
			constants.toStars[i][1] = row.y;
			constants.toStars[i][2] = row.z;
		}
		return constants;
	}
}

ZNGlobe::ZNGlobe(const std::filesystem::path& nightPicture, const std::filesystem::path& cloudPicture, const std::filesystem::path& starPicture)
	: surface(Platform::CreatePipeline({ L"globe.hlsli", TextureFormat::RGBA16F, BlendMode::None, DepthMode::Write }))
	, sky(Platform::CreatePipeline({ L"globe_sky.hlsli", TextureFormat::RGBA16F }))
	, sea(Platform::CreatePipeline({ L"globe_sea.hlsli", TextureFormat::RGBA16F }))
	, season(Platform::CreatePipeline({ L"season.hlsli", TextureFormat::RGBA16F }))
	, night(Platform::LoadCubeTexture(nightPicture, 1024, true))
	, clouds(Platform::LoadCubeTexture(cloudPicture, 1024, true))
	, stars(Platform::LoadCubeTexture(starPicture, 2048, true))
	, nothing(Platform::CreateTexture())
{
	nothing->InitSolidColor(10, 20, 40, 255);
}

ZNGlobe::~ZNGlobe() = default;

void ZNGlobe::Draw(ZNRenderCommands& commands, const GlobeView& view, const Look& look, GroundPictures& pictures, GroundHeights& heights, ZNRenderTexture& target)
{
	++frame;
	DrawSeason(commands, look);
	if (look.hours)
		for (size_t i = 0; i < look.hours->size(); ++i)
			if (look.firstHour + i >= nextHour)
			{
				weather.Step(commands, (*look.hours)[i], *climate);
				nextHour = look.firstHour + i + 1;
			}
	if (!depth)
		depth.reset(Platform::CreateRenderTexture(target.GetWidth(), target.GetHeight(), TextureFormat::Depth));
	else if (depth->GetWidth() != target.GetWidth() || depth->GetHeight() != target.GetHeight())
		depth->Resize(target.GetWidth(), target.GetHeight());

	if (const bool under = view.GetAltitude() < 0.0; under != isUnder)
	{
		isUnder = under;
		wentUnder = look.seconds;
	}
	const GlobeConstants globe = { ViewProjection(view), (view.GetEye() * (1.0 / kEarthRadius)).ToFloat(), look.nightLights,
	                               look.sun.ToFloat(), look.showPatches ? 1.0f : 0.0f, look.closeness,
	                               static_cast<float>(std::fmod(look.seconds, kWaveSeconds)), look.clouds, view.IsDiving() ? 1.0f : 0.0f,
	                               view.GetEye().Normalized().ToFloat(), static_cast<float>(view.GetAltitude()),
	                               InWaves(view.GetEye()), static_cast<float>(look.seconds - wentUnder),
	                               (look.moon * (1.0 / kEarthRadius)).ToFloat(), static_cast<float>(look.moonRadius / kEarthRadius),
	                               static_cast<float>(look.sunRadius), look.sunDisc ? 1.0f : 0.0f,
	                               look.climate && look.showSeasons && !look.showWarmth ? 1.0f : 0.0f, look.climate && look.showWarmth ? 1.0f : 0.0f,
	                               weather.CountHours() > 0 ? look.weather : 0.0f, look.hourShare, static_cast<float>(weather.CountHours() % 8000) + look.hourShare, 0.0f };
	const SkyConstants constants = SkyFor(view, look);
	DrawSky(commands, view, globe, constants, target);

	// The far ones first, and the Earth at its turn.
	std::vector<const ZNPlanets::Ball*> balls;
	for (const ZNPlanets::Ball& ball : look.balls)
		balls.push_back(&ball);
	std::sort(balls.begin(), balls.end(), [](const auto* a, const auto* b) { return a->middle.Length() > b->middle.Length(); });
	const double toEarth = view.GetEye().Length() * look.earthSize;
	const bool hasGround = std::none_of(balls.begin(), balls.end(), [](const auto* ball) { return ball->body == Body::Earth; });
	const auto draw = [&](bool behind) {
		commands.Begin({ &target }, nullptr);
		for (const ZNPlanets::Ball* ball : balls)
			if ((ball->middle.Length() > toEarth) == behind)
				planets.DrawBall(commands, *ball, globe, constants, look.earthSize, look.seconds, target);
		commands.End();
	};
	draw(true);
	if (hasGround)
		DrawGround(commands, view, globe, pictures, heights, target);
	draw(false);
	if (look.wind && hasGround)
		weather.DrawWind(commands, *look.wind, view, target);
	if (!look.orbits.empty())
	{
		std::vector<ZNPlanets::Ball> all = look.balls;
		if (hasGround)   // also hides what is behind it
			all.push_back({ Body::Earth, view.GetEye() * -look.earthSize, kEarthRadius * look.earthSize });
		commands.Begin({ &target }, nullptr);
		planets.DrawOrbits(commands, look.orbits, all, constants, target);
		commands.End();
	}
}

void ZNGlobe::DrawSeason(ZNRenderCommands& commands, const Look& look)
{
	if (!climate)
		climate.reset(Platform::CreateRenderTexture(kSeasonSize, kSeasonSize, TextureFormat::RGBA16F, false));
	if (!look.climate || look.climate->empty() || look.climateDays == climateDays)
		return;
	climateDays = look.climateDays;
	std::vector<SeasonCell> cells;
	cells.reserve(look.climate->size());
	for (size_t i = 0; i < look.climate->size(); ++i)
	{
		const ClimateCell& cell = (*look.climate)[i];
		cells.push_back({ { cell.snow[0], cell.snow[1], cell.snow[2], cell.snow[3] }, { cell.land, cell.sea, cell.Ice(), look.land ? (*look.land)[i] : 0.0f } });
	}
	const float constants[4] = { static_cast<float>(look.climateAcross), static_cast<float>(cells.size() / look.climateAcross), 0.0f, 0.0f };
	commands.Begin({ climate.get() }, nullptr);
	commands.SetPipeline(*season);
	commands.SetConstants(0, constants, sizeof(constants));
	commands.SetBuffer(1, cells.data(), sizeof(SeasonCell), static_cast<uint32>(cells.size()));
	commands.Draw(3);
	commands.End();
}

void ZNGlobe::DrawGround(ZNRenderCommands& commands, const GlobeView& view, const GlobeConstants& globe, GroundPictures& pictures, GroundHeights& heights, ZNRenderTexture& target)
{
	commands.Begin({}, depth.get(), true);
	commands.End();
	commands.Begin({ &target }, depth.get());
	commands.SetPipeline(*surface);
	const auto draw = [&](const Patch& patch, const TileKey& tile) {
		// The finest picture that is there, over the next coarser one while it is new.
		PatchConstants constants = { (patch.middle - view.GetEye()).ToFloat(), 1.0f, { 0.0f, 0.0f, 1.0f, 1.0f }, { 0.0f, 0.0f, 1.0f, 1.0f },
		                             InWaves(patch.middle), 0.0f };
		const ZNTexture *picture = nullptr, *coarse = nullptr;
		uint32 shown = 0;   // zoom
		for (TileKey key = tile;; key = key.Parent())
		{
			const GroundPictures::Found here = key.zoom <= pictures.GetFinest() ? pictures.Find(key) : GroundPictures::Found{};
			if (here.content && !coarse)
			{
				const uint32 above = tile.zoom - key.zoom;
				const float share = std::ldexp(1.0f, -static_cast<int>(above));
				float* part = picture ? constants.coarsePart : constants.part;
				part[0] = static_cast<float>(tile.x - (key.x << above)) * share;
				part[1] = static_cast<float>(tile.y - (key.y << above)) * share;
				part[2] = part[3] = share;
				if (picture)
					coarse = here.content;
				else
				{
					picture = here.content;
					shown = key.zoom;
					constants.photo = shown > pictures.GetFinestEverywhere() ? 1.0f : 0.0f;
					constants.mix = static_cast<float>(std::min(here.age / kFadeSeconds, 1.0));
				}
			}
			if (key.zoom == 0)
				break;
		}

		pictures.AskFor(tile, picture != nullptr, shown);   // first where the ground is most blurred

		commands.SetConstants(0, &globe, sizeof(globe));
		commands.SetConstants(1, &constants, sizeof(constants));
		commands.SetTexture(0, picture ? *picture : *nothing);
		commands.SetTexture(1, *night);
		commands.SetTexture(2, coarse ? *coarse : *nothing);
		commands.SetTexture(3, *clouds);
		commands.SetTexture(4, *climate);
		weather.SetTextures(commands);
		commands.Draw(*patch.mesh);
		ZNGameObject::RecordDrawCall(patch.mesh->GetIndexCount() / 3, patch.mesh->GetVertexCount());
	};

	const std::vector<TileKey> seen = SelectPatches(view, target.GetHeight());
	madeAgain = 0;
	// The near ones first: a mountain hides much of what is behind it.
	struct Shown { const Patch* patch; TileKey tile; double away; };
	std::vector<Shown> shown;
	for (const TileKey& tile : seen)
	{
		const Patch& patch = Find(tile, heights, view.IsDiving());
		shown.push_back({ &patch, tile, (patch.middle - view.GetEye()).Length() });
	}
	std::sort(shown.begin(), shown.end(), [](const Shown& a, const Shown& b) { return a.away < b.away; });
	// Close to the sea its surface is drawn already, and through it only the bottom nearby can be seen.
	const double farthest = !view.IsDiving() || view.GetAltitude() > 150.0 ? 1e9 : view.GetAltitude() > 2.5 ? 0.0 : 1500.0;
	drawn = 0;
	for (const Shown& one : shown)
		if (one.patch->highest > -60.0f || one.away - std::ldexp(4.1e7, -static_cast<int>(one.tile.zoom)) < farthest)
		{
			draw(*one.patch, one.tile);
			++drawn;
		}
	// On the way down: what will be in the middle of the picture next, before it is needed.
	if (view.GetDistance() < lastDistance * 0.9999)
	{
		constexpr size_t kAhead = 6;   // pieces
		const auto aside = [&](const Shown& one) {
			return -Double3::Dot((one.patch->middle - view.GetEye()).Normalized(), view.GetForward()); };
		const size_t count = std::min(kAhead, shown.size());
		std::partial_sort(shown.begin(), shown.begin() + count, shown.end(), [&](const Shown& a, const Shown& b) { return aside(a) < aside(b); });
		for (size_t i = 0; i < count; ++i)
			if (const TileKey& tile = shown[i].tile; tile.zoom < pictures.GetFinest())
				for (uint32 child = 0; child < 4; ++child)
					pictures.AskAhead({ tile.zoom + 1, tile.x * 2 + child % 2, tile.y * 2 + child / 2 });
	}
	lastDistance = view.GetDistance();
	for (int i = 0; i < 2 && patches.size() + spare.size() < kReady; ++i)
		spare.push_back(Make(MakePatch({ 0, 0, 0 })).mesh);
	for (int i = 0; i < 2; ++i)
	{
		Patch& cap = caps[i];
		const HeightTile* best = heights.FindBest({ 3, 0, i == 0 ? 0u : 7u });
		if (const int zoom = best ? static_cast<int>(best->key.zoom) : -1; !cap.mesh || zoom > cap.heights)
		{
			cap = Make(MakeCap(i == 0, &heights), std::move(cap.mesh));
			cap.heights = zoom;
		}
		draw(cap, { 0, 0, 0 });
	}
	commands.End();
	Forget();
}

void ZNGlobe::DrawSky(ZNRenderCommands& commands, const GlobeView& view, const GlobeConstants& globe, const SkyConstants& constants, ZNRenderTexture& target)
{
	commands.Begin({ &target }, nullptr);
	commands.SetPipeline(view.IsDiving() ? *sea : *sky);
	commands.SetConstants(0, &globe, sizeof(globe));
	commands.SetConstants(1, &constants, sizeof(constants));
	commands.SetTexture(0, *stars);
	commands.Draw(3);
	commands.End();
}

ZNGlobe::Patch ZNGlobe::Make(const PatchShape& shape, std::unique_ptr<ZNMesh> mesh)
{
	std::vector<Vertex> vertices;
	vertices.reserve(shape.points.size());
	for (const PatchShape::Point& point : shape.points)
		vertices.emplace_back(point.position, ZNVector4(point.height, 0.0f, 0.0f, 1.0f), ZNVector2(point.u, point.v), point.normal);
	Patch patch;
	patch.mesh = std::move(mesh);
	if (patch.mesh)
		patch.mesh->UpdateVertices(vertices);
	else
	{
		patch.mesh.reset(Platform::CreateMesh());
		patch.mesh->Init(vertices, shape.indices);
	}
	patch.middle = shape.middle;
	patch.highest = std::max_element(shape.points.begin(), shape.points.end(), [](const auto& a, const auto& b) { return a.height < b.height; })->height;
	return patch;
}

const ZNGlobe::Patch& ZNGlobe::Find(const TileKey& tile, GroundHeights& heights, bool bottomOfSea)
{
	TileKey of = tile;
	for (uint32 i = 0; (i < kHeightsAbove || of.zoom > heights.GetFinest()) && of.zoom > 0; ++i)
		of = of.Parent();
	const HeightTile* best = heights.FindBest(of);
	heights.AskFor(of, best != nullptr, best ? best->key.zoom : 0);
	const HeightTile* depths = nullptr;
	if (best && best->key.zoom > kSeaZoom)
	{
		depths = heights.FindBest(of.Above(kSeaZoom));
		heights.AskFor(of.Above(kSeaZoom), depths != nullptr, depths ? depths->key.zoom : 0);
	}
	const int zoom = best ? static_cast<int>(best->key.zoom * 100 + (depths ? depths->key.zoom : 0)) : -1;

	Patch& patch = patches[tile];
	const bool isBetter = patch.mesh && (zoom > patch.heights || bottomOfSea != patch.bottomOfSea) && madeAgain < kMostMadeAgain;
	if (!patch.mesh || isBetter)
	{
		std::unique_ptr<ZNMesh> mesh = std::move(patch.mesh);
		if (isBetter)
			++madeAgain;
		else if (!spare.empty())
		{
			mesh = std::move(spare.back());
			spare.pop_back();
		}
		patch = Make(MakePatch(tile, best, bottomOfSea, depths), std::move(mesh));
		patch.heights = zoom;
		patch.bottomOfSea = bottomOfSea;
	}
	patch.used = frame;
	return patch;
}

void ZNGlobe::Forget()
{
	if (patches.size() <= kMostPatches || frame < kFramesToDraw)
		return;
	// Not one the graphics card may still be drawing.
	std::vector<uint64> used;
	for (const auto& [tile, patch] : patches)
		used.push_back(patch.used);
	std::nth_element(used.begin(), used.begin() + used.size() / 2, used.end());
	const uint64 oldest = std::min(used[used.size() / 2], frame - kFramesToDraw);
	std::erase_if(patches, [&](auto& entry) {
		if (entry.second.used > oldest)
			return false;
		spare.push_back(std::move(entry.second.mesh));
		return true;
	});
}
