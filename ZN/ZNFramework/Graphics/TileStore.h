#pragma once
#include "ZNFramework/Globe/Earth.h"
#include <condition_variable>
#include <deque>
#include <filesystem>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace ZNFramework
{
	class ZNTexture;

	// Pictures of squares of the map from a server, kept in a folder for the next time. Other threads fetch
	// them; until one is there, whoever draws has to do with a coarser one.
	class TileStore
	{
	public:
		// The address holds {z}, {x} and {y}.
		TileStore(std::string address, std::filesystem::path folder);
		~TileStore();

		struct Picture { const ZNTexture* texture = nullptr; double age = 0.0; };   // seconds it has been there

		// Without a texture while it is not there yet.
		Picture Find(const TileKey& tile);
		// Fetches it, as long as it is asked for every frame. The most urgent first.
		void Ask(const TileKey& tile, uint32 urgency);
		// Once a frame, before Find: makes textures of what came in, a few so that no frame takes long, and
		// forgets what is no longer looked at. The graphics card must be done with the last frame.
		void Update(double seconds);

		size_t CountReady() const   { return ready; }
		size_t CountWaiting() const { return tiles.size() - ready; }
		bool   IsOffline() const    { return offline; }

	private:
		struct Tile
		{
			std::unique_ptr<ZNTexture> texture;
			double since = 0.0;      // when it came
			double retry = 0.0;      // when to ask again after it failed
			uint64 asked = 0;        // the last frame
			uint32 urgency = 0;
		};
		struct Arrival { TileKey tile; std::vector<uint8> bytes; };

		void Work();
		void Fetch(const TileKey& tile, std::vector<uint8>& bytes) const;
		void SortWanted();
		void Forget();

		std::string           address;
		std::filesystem::path folder;
		std::map<TileKey, Tile> tiles;       // only for the thread that draws
		size_t                ready = 0;
		double                time = 0.0;
		uint64                frame = 0;
		bool                  offline = false;

		std::mutex              mutex;       // for what is below
		std::condition_variable news;
		std::deque<TileKey>     wanted;
		std::deque<Arrival>     arrived;
		bool                    stop = false;
		std::vector<std::thread> threads;
	};
}
