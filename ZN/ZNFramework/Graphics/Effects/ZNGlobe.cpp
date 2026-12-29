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

	// These must match globe.hlsli and globe_sky.hlsli.
	struct GlobeConstants
	{
		ZNMatrix4 viewProjection;
		ZNVector3 eye; float nightLights;
		ZNVector3 sun; float showPatches;
	};
	struct PatchConstants { ZNVector3 offset; float padding; float part[4]; };
	struct SkyConstants
	{
		ZNVector3 forward; float halfWidth;
		ZNVector3 right;   float halfHeight;
		ZNVector3 up;      float starlight;
		ZNVector3 eye;     float padding0;
		ZNVector3 sun;     float padding1;
		float toStars[3][4];
	};
	static_assert(sizeof(GlobeConstants) == 96 && sizeof(PatchConstants) == 32 && sizeof(SkyConstants) == 128);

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
	                               look.sun.ToFloat(), look.showPatches ? 1.0f : 0.0f };
	commands.Begin({}, depth.get(), true);
	commands.End();
	commands.Begin({ &target }, depth.get());
	commands.SetPipeline(*surface);
	const auto draw = [&](const Patch& patch, const TileKey& tile) {
		// The finest picture that is there. Asks for the one it should be.
		PatchConstants constants = { (patch.middle - view.GetEye()).ToFloat(), 0.0f, { 0.0f, 0.0f, 1.0f, 1.0f } };
		TileKey key = tile;
		const ZNTexture* picture = nullptr;
		for (;; key = key.Parent())
		{
			picture = key.zoom <= finest ? ground.Get(key) : nullptr;
			if (picture || key.zoom == 0)
				break;
		}
		const float share = std::ldexp(1.0f, -static_cast<int>(tile.zoom - key.zoom));
		constants.part[0] = static_cast<float>(tile.x - (key.x << (tile.zoom - key.zoom))) * share;
		constants.part[1] = static_cast<float>(tile.y - (key.y << (tile.zoom - key.zoom))) * share;
		constants.part[2] = constants.part[3] = share;

		commands.SetConstants(0, &globe, sizeof(globe));
		commands.SetConstants(1, &constants, sizeof(constants));
		commands.SetTexture(0, picture ? *picture : *nothing);
		commands.SetTexture(1, *night);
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

ZNGlobe::Patch ZNGlobe::Make(const PatchShape& shape)
{
	std::vector<Vertex> vertices;
	vertices.reserve(shape.points.size());
	for (const PatchShape::Point& point : shape.points)
		vertices.emplace_back(point.position, ZNVector4(1.0f, 1.0f, 1.0f, 1.0f), ZNVector2(point.u, point.v), point.normal);
	Patch patch;
	patch.mesh.reset(Platform::CreateMesh());
	patch.mesh->Init(vertices, shape.indices);
	patch.middle = shape.middle;
	return patch;
}

const ZNGlobe::Patch& ZNGlobe::Find(const TileKey& tile)
{
	Patch& patch = patches[tile];
	if (!patch.mesh)
		patch = Make(MakePatch(tile));
	patch.used = frame;
	return patch;
}

void ZNGlobe::Forget()
{
	if (patches.size() <= kMostPatches)
		return;
	// Not one of this frame: the graphics card has not drawn it yet.
	std::vector<uint64> used;
	for (const auto& [tile, patch] : patches)
		used.push_back(patch.used);
	std::nth_element(used.begin(), used.begin() + used.size() / 2, used.end());
	const uint64 oldest = std::min(used[used.size() / 2], frame - 1);
	std::erase_if(patches, [&](const auto& entry) { return entry.second.used <= oldest; });
}
