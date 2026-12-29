#pragma once
#include "ZNFramework/Globe/Earth.h"
#include <condition_variable>
#include <deque>
#include <filesystem>
#include <functional>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace ZNFramework
{
	// Gets files of squares of the map from a server, on other threads, and keeps them in a folder for the
	// next time. For TileStore.
	class TileLoader
	{
	public:
		struct Arrival { TileKey tile; std::vector<uint8> bytes; };   // no bytes: it failed

		// The address holds {z}, {x} and {y}.
		TileLoader(std::string address, std::filesystem::path folder);
		~TileLoader();

		void Want(const TileKey& tile);
		// Of those that are not begun yet: drops some, and puts the most urgent first.
		void Sort(const std::function<bool(const TileKey&)>& isWanted, const std::function<uint32(const TileKey&)>& urgency);
		bool Take(Arrival& arrival);

	private:
		void Work();
		void Fetch(const TileKey& tile, std::vector<uint8>& bytes) const;

		std::string              address;
		std::filesystem::path    folder;
		std::mutex               mutex;       // for what is below
		std::condition_variable  news;
		std::deque<TileKey>      wanted;
		std::deque<Arrival>      arrived;
		bool                     stop = false;
		std::vector<std::thread> threads;
	};
}
