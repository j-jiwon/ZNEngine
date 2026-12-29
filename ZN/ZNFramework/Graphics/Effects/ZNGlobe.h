#pragma once
#include "ZNFramework/Globe/GlobeView.h"
#include <filesystem>
#include <map>
#include <memory>
#include <vector>

namespace ZNFramework
{
	struct GlobeConstants;
	class GroundHeights;
	class GroundPictures;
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
		// The pictures are of everything around: longitude across, latitude down. That of the stars is in
		// galactic coordinates and upside down, as the one from Solar System Scope.
		ZNGlobe(const std::filesystem::path& night, const std::filesystem::path& clouds, const std::filesystem::path& stars);
		~ZNGlobe();

		struct Look
		{
			Double3 sun;                 // direction
			double  siderealAngle = 0.0;
			float   nightLights = 6.0f, starlight = 1.0f;
			bool    showPatches = false; // their edges
			float   closeness = 0.0f;    // 1 near the ground: then the night is bright enough to see it
			float   clouds = 1.0f;       // 0 without
			double  seconds = 0.0;       // for the waves
		};
		void Draw(ZNRenderCommands& commands, const GlobeView& view, const Look& look, GroundPictures& pictures, GroundHeights& heights, ZNRenderTexture& target);

		size_t CountPatches() const { return drawn; }   // in the last picture

	private:
		// heights: how fine those are that it was made with, -1 without any.
		struct Patch { std::unique_ptr<ZNMesh> mesh; Double3 middle; uint64 used = 0; int heights = -1; bool bottomOfSea = false; float highest = 0.0f; };

		// Behind everything. While it dives, with the sea.
		void DrawSky(ZNRenderCommands& commands, const GlobeView& view, const Look& look, const GlobeConstants& globe, ZNRenderTexture& target);
		// Into this mesh, if there is one: patches all have the same number of points.
		static Patch Make(const PatchShape& shape, std::unique_ptr<ZNMesh> mesh = nullptr);
		const Patch& Find(const TileKey& tile, GroundHeights& heights, bool bottomOfSea);
		void Forget();   // patches that were not needed for long. Their meshes are used again.

		std::unique_ptr<ZNPipeline>      surface, sky, sea;
		std::shared_ptr<ZNCubeTexture>   night, clouds, stars;
		std::unique_ptr<ZNRenderTexture> depth;
		std::unique_ptr<ZNTexture>       nothing;   // until the first picture is there
		std::map<TileKey, Patch>         patches;
		std::vector<std::unique_ptr<ZNMesh>> spare;
		Patch                            caps[2];   // north, south
		uint64                           frame = 0;
		double                           wentUnder = 0.0;   // when, for the bubbles
		bool                             isUnder = false;
		size_t                           drawn = 0;
		size_t                           madeAgain = 0;   // in this frame
	};
}
