#include "ZNGlobe.h"
#include "ZNFramework.h"
#include "ZNFramework/Globe/GlobePatches.h"
#include "ZNFramework/Graphics/TileStore.h"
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
	constexpr double kFadeSeconds = 0.35;   // from a coarse picture to a finer one

	// These must match globe.hlsli and globe_sky.hlsli.
	struct GlobeConstants
	{
		ZNMatrix4 viewProjection;
		ZNVector3 eye; float nightLights;
		ZNVector3 sun; float showPatches;
		float closeness, padding[3];
	};
	struct PatchConstants { ZNVector3 offset; float mix; float part[4], coarsePart[4]; };
	struct SkyConstants
	{
		ZNVector3 forward; float halfWidth;
		ZNVector3 right;   float halfHeight;
		ZNVector3 up;      float starlight;
		ZNVector3 eye;     float padding0;
		ZNVector3 sun;     float padding1;
		float toStars[3][4];
	};
	static_assert(sizeof(GlobeConstants) == 112 && sizeof(PatchConstants) == 48 && sizeof(SkyConstants) == 128);

	// An eye at (0, 0, 0). It sees from a part of its height above the ground to the horizon, no further.
	ZNMatrix4 ViewProjection(const GlobeView& view)
	{
		const Double3 &r = view.GetRight(), &u = view.GetUp(), &f = view.GetForward();
		const double height = view.GetAltitude();
		const double nearest = 0.3 * height, farthest = 1.05 * std::sqrt(height * (2.0 * kEarthRadius + height)) + height;
		const double x = 1.0 / view.GetHalfWidth(), y = 1.0 / view.GetHalfHeight(), z = farthest / (farthest - nearest);
		const auto row = [&](double right, double up, double forward, double depth, double w) {
			return ZNVector4(static_cast<float>(right * x), static_cast<float>(up * y), static_cast<float>(forward * z + depth), static_cast<float>(w)); };
		return ZNMatrix4(row(r.x, u.x, f.x, 0.0, f.x), row(r.y, u.y, f.y, 0.0, f.y), row(r.z, u.z, f.z, 0.0, f.z), row(0.0, 0.0, 0.0, -z * nearest, 0.0));
	}
}

ZNGlobe::ZNGlobe(const std::filesystem::path& nightPicture, const std::filesystem::path& starPicture)
	: surface(Platform::CreatePipeline({ L"globe.hlsli", TextureFormat::RGBA16F, BlendMode::None, DepthMode::Write }))
	, sky(Platform::CreatePipeline({ L"globe_sky.hlsli", TextureFormat::RGBA16F }))
	, night(Platform::LoadCubeTexture(nightPicture, 1024, true))
	, stars(Platform::LoadCubeTexture(starPicture, 2048, true))
	, nothing(Platform::CreateTexture())
{
	nothing->InitSolidColor(10, 20, 40, 255);
}

ZNGlobe::~ZNGlobe() = default;

void ZNGlobe::Draw(ZNRenderCommands& commands, const GlobeView& view, const Look& look, TileStore& ground, uint32 finest, ZNRenderTexture& target)
{
	++frame;
	if (!depth)
		depth.reset(Platform::CreateRenderTexture(target.GetWidth(), target.GetHeight(), TextureFormat::Depth));
	else if (depth->GetWidth() != target.GetWidth() || depth->GetHeight() != target.GetHeight())
		depth->Resize(target.GetWidth(), target.GetHeight());

	DrawSky(commands, view, look, target);

	const GlobeConstants globe = { ViewProjection(view), (view.GetEye() * (1.0 / kEarthRadius)).ToFloat(), look.nightLights,
	                               look.sun.ToFloat(), look.showPatches ? 1.0f : 0.0f, look.closeness, {} };
	commands.Begin({}, depth.get(), true);
	commands.End();
	commands.Begin({ &target }, depth.get());
	commands.SetPipeline(*surface);
	const auto draw = [&](const Patch& patch, const TileKey& tile) {
		// The finest picture that is there, over the next coarser one while it is new.
		PatchConstants constants = { (patch.middle - view.GetEye()).ToFloat(), 1.0f, { 0.0f, 0.0f, 1.0f, 1.0f }, { 0.0f, 0.0f, 1.0f, 1.0f } };
		const ZNTexture *picture = nullptr, *coarse = nullptr;
		uint32 shown = 0;   // zoom
		for (TileKey key = tile;; key = key.Parent())
		{
			const TileStore::Picture here = key.zoom <= finest ? ground.Find(key) : TileStore::Picture{};
			if (here.texture && !coarse)
			{
				const uint32 above = tile.zoom - key.zoom;
				const float share = std::ldexp(1.0f, -static_cast<int>(above));
				float* part = picture ? constants.coarsePart : constants.part;
				part[0] = static_cast<float>(tile.x - (key.x << above)) * share;
				part[1] = static_cast<float>(tile.y - (key.y << above)) * share;
				part[2] = part[3] = share;
				if (picture)
					coarse = here.texture;
				else
				{
					picture = here.texture;
					shown = key.zoom;
					constants.mix = static_cast<float>(std::min(here.age / kFadeSeconds, 1.0));
				}
			}
			if (key.zoom == 0)
				break;
		}

		// The one it should be, and some between, so that there is something soon and also when the view
		// moves away. First where the ground is most blurred.
		TileKey best = tile;
		while (best.zoom > finest)
			best = best.Parent();
		for (TileKey key = best; !picture || key.zoom > shown; key = key.Parent())
		{
			if (key.zoom == best.zoom || key.zoom % 3 == 0)
				ground.Ask(key, best.zoom - shown + (key.zoom < best.zoom ? 1 : 0));
			if (key.zoom == 0)
				break;
		}

		commands.SetConstants(0, &globe, sizeof(globe));
		commands.SetConstants(1, &constants, sizeof(constants));
		commands.SetTexture(0, picture ? *picture : *nothing);
		commands.SetTexture(1, *night);
		commands.SetTexture(2, coarse ? *coarse : *nothing);
		commands.Draw(*patch.mesh);
		ZNGameObject::RecordDrawCall(patch.mesh->GetIndexCount() / 3, patch.mesh->GetVertexCount());
	};

	const std::vector<TileKey> seen = SelectPatches(view, target.GetHeight());
	for (const TileKey& tile : seen)
		draw(Find(tile), tile);
	for (int i = 0; i < 2; ++i)
	{
		Patch& cap = caps[i];
		if (!cap.mesh)
			cap = Make(MakeCap(i == 0));
		draw(cap, { 0, 0, 0 });
	}
	commands.End();
	drawn = seen.size();
	Forget();
}

void ZNGlobe::DrawSky(ZNRenderCommands& commands, const GlobeView& view, const Look& look, ZNRenderTexture& target)
{
	SkyConstants constants = {
		view.GetForward().ToFloat(), static_cast<float>(view.GetHalfWidth()),
		view.GetRight().ToFloat(), static_cast<float>(view.GetHalfHeight()),
		view.GetUp().ToFloat(), look.starlight,
		(view.GetEye() * (1.0 / kEarthRadius)).ToFloat(), 0.0f, look.sun.ToFloat(), 0.0f, {} };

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

	commands.Begin({ &target }, nullptr);
	commands.SetPipeline(*sky);
	commands.SetConstants(0, &constants, sizeof(constants));
	commands.SetTexture(0, *stars);
	commands.Draw(3);
	commands.End();
}

ZNGlobe::Patch ZNGlobe::Make(const PatchShape& shape, std::unique_ptr<ZNMesh> mesh)
{
	std::vector<Vertex> vertices;
	vertices.reserve(shape.points.size());
	for (const PatchShape::Point& point : shape.points)
		vertices.emplace_back(point.position, ZNVector4(1.0f, 1.0f, 1.0f, 1.0f), ZNVector2(point.u, point.v), point.normal);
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
	return patch;
}

const ZNGlobe::Patch& ZNGlobe::Find(const TileKey& tile)
{
	Patch& patch = patches[tile];
	if (!patch.mesh)
	{
		std::unique_ptr<ZNMesh> mesh;
		if (!spare.empty())
		{
			mesh = std::move(spare.back());
			spare.pop_back();
		}
		patch = Make(MakePatch(tile), std::move(mesh));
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
