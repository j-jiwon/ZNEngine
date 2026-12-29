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

		// Null while it is not there yet: then it is fetched.
		const ZNTexture* Get(const TileKey& tile);
		// Once a frame, before Get: makes textures of what came in, only a few so that no frame takes long.
		void Update(double seconds, uint32 most = 8);

		size_t CountReady() const   { return ready; }
		size_t CountWaiting() const { return tiles.size() - ready; }
		bool   IsOffline() const    { return offline; }

	private:
		struct Tile { std::unique_ptr<ZNTexture> texture; double retry = 0.0; };   // retry: when to ask again
		struct Arrival { TileKey tile; std::vector<uint8> bytes; };

		void Work();
		void Fetch(const TileKey& tile, std::vector<uint8>& bytes) const;

		std::string           address;
		std::filesystem::path folder;
		std::map<TileKey, Tile> tiles;       // only for the thread that draws
		size_t                ready = 0;
		double                time = 0.0;
		bool                  offline = false;

		std::mutex              mutex;       // for what is below
		std::condition_variable news;
		std::deque<TileKey>     wanted;
		std::vector<Arrival>    arrived;
		bool                    stop = false;
		std::vector<std::thread> threads;
	};
}
