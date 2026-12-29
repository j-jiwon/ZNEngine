#pragma once
#include "TileLoader.h"
#include <algorithm>
#include <chrono>
#include <functional>
#include <map>
#include <memory>

namespace ZNFramework
{
	// What is known of the squares of the map: pictures, heights. Fetched when asked for, and until one is
	// there, whoever draws has to do with a coarser one.
	template <typename Content>
	class TileStore
	{
	public:
		struct Options
		{
			std::string           address;       // see TileLoader
			std::filesystem::path folder;
			uint32                finest;        // zoom
			size_t                most;          // to keep in memory
		};
		// Throws when the bytes are of no use.
		using Make = std::function<std::unique_ptr<Content>(const TileKey&, const std::vector<uint8>&)>;

		TileStore(const Options& inOptions, Make inMake)
			: finest(inOptions.finest), most(inOptions.most), make(std::move(inMake)), loader(inOptions.address, inOptions.folder)
		{
		}

		struct Found { const Content* content = nullptr; double age = 0.0; };   // seconds it has been there

		// Without content while it is not there yet.
		Found Find(const TileKey& tile);
		// Fetches it, as long as it is asked for every frame. The most urgent first.
		void Ask(const TileKey& tile, uint32 urgency);
		// Asks for the best one for this square, and for some between it and the zoom that is there, so that
		// there is something soon and also when the view moves away.
		void AskFor(const TileKey& tile, bool isAny, uint32 zoomThere);
		// Once a frame, before Find: takes a few of what came in, so that no frame takes long, and forgets
		// what is no longer looked at. The graphics card must be done with the last frame.
		void Update(double seconds);

		uint32 GetFinest() const    { return finest; }
		size_t CountReady() const   { return ready; }
		size_t CountWaiting() const { return tiles.size() - ready; }
		bool   IsOffline() const    { return offline; }

	private:
		static constexpr double kRetrySeconds = 15.0;
		static constexpr double kSecondsPerFrame = 0.003;

		struct Tile
		{
			std::unique_ptr<Content> content;
			double since = 0.0;      // when it came
			double retry = 0.0;      // when to ask again after it failed
			uint64 asked = 0;        // the last frame
			uint32 urgency = 0;
		};
		void Take(const TileLoader::Arrival& arrival);
		void Forget();

		uint32 finest;
		size_t most;
		Make   make;
		std::map<TileKey, Tile> tiles;
		size_t ready = 0;
		double time = 0.0;
		uint64 frame = 0;
		bool   offline = false;
		TileLoader loader;
	};

	template <typename Content>
	typename TileStore<Content>::Found TileStore<Content>::Find(const TileKey& key)
	{
		const auto found = tiles.find(key);
		if (found == tiles.end() || !found->second.content)
			return {};
		found->second.asked = frame;
		return { found->second.content.get(), time - found->second.since };
	}

	template <typename Content>
	void TileStore<Content>::Ask(const TileKey& key, uint32 urgency)
	{
		const auto [found, isNew] = tiles.try_emplace(key);
		Tile& tile = found->second;
		tile.urgency = tile.asked == frame ? std::max(tile.urgency, urgency) : urgency;
		tile.asked = frame;
		if (isNew || (!tile.content && tile.retry > 0.0 && time >= tile.retry))
		{
			tile.retry = 0.0;
			loader.Want(key);
		}
	}

	template <typename Content>
	void TileStore<Content>::AskFor(const TileKey& tile, bool isAny, uint32 zoomThere)
	{
		TileKey best = tile;
		while (best.zoom > finest)
			best = best.Parent();
		for (TileKey key = best; !isAny || key.zoom > zoomThere; key = key.Parent())
		{
			if (key.zoom == best.zoom || key.zoom % 3 == 0)
				Ask(key, best.zoom - (isAny ? zoomThere : 0) + (key.zoom < best.zoom ? 1 : 0));
			if (key.zoom == 0)
				break;
		}
	}

	template <typename Content>
	void TileStore<Content>::Update(double seconds)
	{
		using Clock = std::chrono::steady_clock;
		time += seconds;
		// Drops what is no longer asked for: on the way down to a town many are only wanted for a moment.
		loader.Sort([this](const TileKey& key) {
			const auto found = tiles.find(key);
			if (found != tiles.end() && found->second.asked == frame)
				return true;
			if (found != tiles.end())
				tiles.erase(found);
			return false;
		}, [this](const TileKey& key) { return tiles[key].urgency; });
		Forget();
		++frame;

		const Clock::time_point start = Clock::now();
		TileLoader::Arrival arrival;
		while (std::chrono::duration<double>(Clock::now() - start).count() < kSecondsPerFrame && loader.Take(arrival))
			Take(arrival);
	}

	template <typename Content>
	void TileStore<Content>::Take(const TileLoader::Arrival& arrival)
	{
		const auto found = tiles.find(arrival.tile);
		if (found == tiles.end())
			return;
		Tile& tile = found->second;
		offline = arrival.bytes.empty();
		if (!offline && tile.asked + 1 < frame)   // looked past already, but it is in the folder now
		{
			tiles.erase(found);
			return;
		}
		if (!offline)
			try
			{
				tile.content = make(arrival.tile, arrival.bytes);
				tile.since = time;
				++ready;
				return;
			}
			catch (const std::exception&) {}
		tile.retry = time + kRetrySeconds;
	}

	template <typename Content>
	void TileStore<Content>::Forget()
	{
		if (ready <= most)
			return;
		std::vector<uint64> asked;
		for (const auto& [key, tile] : tiles)
			if (tile.content)
				asked.push_back(tile.asked);
		// A quarter at once, but nothing that was in the last picture.
		std::nth_element(asked.begin(), asked.begin() + asked.size() / 4, asked.end());
		const uint64 oldest = asked[asked.size() / 4];
		ready -= std::erase_if(tiles, [&](const auto& entry) {
			return entry.second.content && entry.second.asked <= oldest && entry.second.asked < frame; });
	}
}
