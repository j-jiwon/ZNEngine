#pragma once
#include "ZNFramework/Globe/Climate.h"
#include "ZNFramework/Globe/GlobeView.h"
#include "ZNPlanets.h"
#include "ZNWeather.h"
#include <filesystem>
#include <map>
#include <memory>
#include <vector>

namespace ZNFramework
{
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

			// What else is there. The Earth is among the balls only when it is a dot, and then the ground
			// is not drawn. From closer by the sky has the Sun, in the given direction.
			std::vector<ZNPlanets::Ball>  balls;
			std::vector<ZNPlanets::Orbit> orbits;
			bool    sunDisc = true;      // drawn by the sky
			double  sunRadius = 0.00465; // as an angle, seen from the Earth
			Double3 moon;                // from the middle of the Earth, for its shadow
			double  moonRadius = 0.0;    // 0: without
			// Of this day, and its number: the picture of it is only made again when that changes. Null: without.
			const std::vector<ClimateCell>* climate = nullptr;
			const std::vector<float>* land = nullptr;   // how much of each square of it is land
			uint32  climateAcross = 0;
			double  climateDays = 0.0;
			bool    showSeasons = true;
			// Hours of the weather that are new, and the number of the first. Those with a number that was given
			// before are left out.
			const std::vector<std::vector<AirCell>>* hours = nullptr;
			uint64  firstHour = 0;
			float   weather = 0.0f;      // 1: clouds of the weather, 0: those of the picture
			float   hourShare = 0.0f;    // how much of the last hour is over
			const WindLines* wind = nullptr;   // null: not shown
			bool    showWarmth = false;  // colors for the temperature, in place of the snow
			double  earthSize = 1.0;     // how much larger the Earth is shown. The view is then as much closer to it
		};
		void Draw(ZNRenderCommands& commands, const GlobeView& view, const Look& look, GroundPictures& pictures, GroundHeights& heights, ZNRenderTexture& target);

		uint32 CountHours() const { return weather.CountHours(); }   // of the weather, so far
		size_t CountPatches() const { return drawn; }   // in the last picture

	private:
		// heights: how fine those are that it was made with, -1 without any.
		struct Patch { std::unique_ptr<ZNMesh> mesh; Double3 middle; uint64 used = 0; int heights = -1; bool bottomOfSea = false; float highest = 0.0f; };

		// Behind everything. While it dives, with the sea.
		void DrawSky(ZNRenderCommands& commands, const GlobeView& view, const GlobeConstants& globe, const SkyConstants& constants, ZNRenderTexture& target);
		void DrawSeason(ZNRenderCommands& commands, const Look& look);
		void DrawGround(ZNRenderCommands& commands, const GlobeView& view, const GlobeConstants& globe, GroundPictures& pictures, GroundHeights& heights, ZNRenderTexture& target);
		// Into this mesh, if there is one: patches all have the same number of points.
		static Patch Make(const PatchShape& shape, std::unique_ptr<ZNMesh> mesh = nullptr);
		const Patch& Find(const TileKey& tile, GroundHeights& heights, bool bottomOfSea);
		void Forget();   // patches that were not needed for long. Their meshes are used again.

		std::unique_ptr<ZNPipeline>      surface, sky, sea, season;
		ZNPlanets                        planets;
		ZNWeather                        weather;
		uint64                           nextHour = 0;
		std::shared_ptr<ZNCubeTexture>   night, clouds, stars;
		std::unique_ptr<ZNRenderTexture> depth, climate;
		double                           climateDays = -1e9;   // of what is in it
		std::unique_ptr<ZNTexture>       nothing;   // until the first picture is there
		std::map<TileKey, Patch>         patches;
		std::vector<std::unique_ptr<ZNMesh>> spare;
		Patch                            caps[2];   // north, south
		uint64                           frame = 0;
		double                           lastDistance = 0.0;   // of the view, in the last picture
		double                           wentUnder = 0.0;   // when, for the bubbles
		bool                             isUnder = false;
		size_t                           drawn = 0;
		size_t                           madeAgain = 0;   // in this frame
	};
}
