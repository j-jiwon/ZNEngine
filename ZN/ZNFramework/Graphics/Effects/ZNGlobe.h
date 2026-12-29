#pragma once
#include "ZNFramework/Globe/GlobeView.h"
#include <filesystem>
#include <map>
#include <memory>

namespace ZNFramework
{
	class TileStore;
	class ZNCubeTexture;
	class ZNMesh;
	class ZNPipeline;
	class ZNRenderCommands;
	class ZNRenderTexture;
	class ZNTexture;
	struct PatchShape;

	// The Earth with the sky around it, over the whole picture. It has its own depth: on this scale it does
	// not go together with the other things of a scene.
	class ZNGlobe
	{
	public:
		// Both pictures are of everything around: longitude across, latitude down. That of the stars is in
		// galactic coordinates and upside down, as the one from Solar System Scope.
		ZNGlobe(const std::filesystem::path& night, const std::filesystem::path& stars);
		~ZNGlobe();

		struct Look
		{
			Double3 sun;                 // direction
			double  siderealAngle = 0.0;
			float   nightLights = 6.0f, starlight = 1.0f;
			bool    showPatches = false; // their edges
		};
		// The pictures of the ground, and the zoom of the finest.
		void Draw(ZNRenderCommands& commands, const GlobeView& view, const Look& look, TileStore& ground, uint32 finest, ZNRenderTexture& target);

		size_t CountPatches() const { return drawn; }   // in the last picture

	private:
		struct Patch { std::unique_ptr<ZNMesh> mesh; Double3 middle; uint64 used = 0; };

		void DrawSky(ZNRenderCommands& commands, const GlobeView& view, const Look& look, ZNRenderTexture& target);
		static Patch Make(const PatchShape& shape);
		const Patch& Find(const TileKey& tile);
		void Forget();   // patches that were not needed for long

		std::unique_ptr<ZNPipeline>      surface, sky;
		std::shared_ptr<ZNCubeTexture>   night, stars;
		std::unique_ptr<ZNRenderTexture> depth;
		std::unique_ptr<ZNTexture>       nothing;   // until the first picture is there
		std::map<TileKey, Patch>         patches;
		Patch                            caps[2];   // north, south
		uint64                           frame = 0;
		size_t                           drawn = 0;
	};
}
