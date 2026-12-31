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
			std::vector<TileSource> sources;   // see SourceOf
			size_t                  most;      // to keep in memory
		};
		// Throws when the bytes are of no use. Nothing: a part of the square is missing in it.
		using Make = std::function<std::unique_ptr<Content>(const TileSource&, const TileKey&, const std::vector<uint8>&)>;

		TileStore(const Options& inOptions, Make inMake)
			: sources(inOptions.sources), most(inOptions.most), make(std::move(inMake)), loader(inOptions.sources)
		{
			for (const TileSource& source : sources)
				finest = std::max(finest, source.finest);
		}

		struct Found { const Content* content = nullptr; double age = 0.0; };   // seconds it has been there

		// Without content while it is not there yet.
		Found Find(const TileKey& tile);
		// Fetches it, as long as it is asked for every frame. The most urgent first.
		void Ask(const TileKey& tile, uint32 urgency);
		// Asks for the best one for this square, and for some between it and the zoom that is there, so that
		// there is something soon and also when the view moves away.
		void AskFor(const TileKey& tile, bool isAny, uint32 zoomThere);
		// Asks for one that will be needed soon, after all others.
		void AskAhead(const TileKey& tile);
		// Once a frame, before Find: takes a few of what came in, so that no frame takes long, and forgets
		// what is no longer looked at. The graphics card must be done with the last frame.
		void Update(double seconds);

		uint32 GetFinest() const    { return finest; }
		uint32 GetFinestEverywhere() const { return sources.front().finest; }
		// How fine it gets at this place, as far as is known.
		uint32 GetFinestAt(const LongitudeLatitude& place) const;
		// Of those whose tiles were found in the last frame.
		std::vector<std::string> GetCredits() const;
		size_t CountReady() const   { return ready; }
		size_t CountWaiting() const
		{
			return std::count_if(tiles.begin(), tiles.end(), [](const auto& entry) { return entry.second.state == State::Waiting || entry.second.state == State::Failed; });
		}
		bool   IsOffline() const    { return offline; }

	private:
		static constexpr double kRetrySeconds = 15.0;
		static constexpr double kSecondsPerFrame = 0.003;

		enum class State { Waiting, Failed, Ready, Incomplete, NotThere };
		struct Tile
		{
			std::unique_ptr<Content> content;
			const TileSource* source = nullptr;
			State  state = State::Waiting;
			double since = 0.0;      // when it came
			double retry = 0.0;      // when to ask again after it failed
			uint64 asked = 0;        // the last frame
			uint32 urgency = 0;
		};
		void Take(const TileLoader::Arrival& arrival);
		void Forget();
		// The finest one there is for this square. While it is not known whether a source has anything here,
		// asks for its coarsest one first: outside of a country none of the many finer ones is there.
		TileKey Best(const TileKey& tile);

		std::vector<TileSource> sources;
		uint32 finest = 0;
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
		if (!found->second.source)
			found->second.source = &SourceOf(sources, key);
		return { found->second.content.get(), time - found->second.since };
	}

	template <typename Content>
	void TileStore<Content>::Ask(const TileKey& key, uint32 urgency)
	{
		const auto [found, isNew] = tiles.try_emplace(key);
		Tile& tile = found->second;
		tile.urgency = tile.asked == frame ? std::max(tile.urgency, urgency) : urgency;
		tile.asked = frame;
		if (isNew || (tile.state == State::Failed && time >= tile.retry))
		{
			tile.state = State::Waiting;
			loader.Want(key);
		}
	}

	template <typename Content>
	TileKey TileStore<Content>::Best(const TileKey& tile)
	{
		const TileSource& source = SourceOf(sources, tile);
		if (source.first == 0)
			return tile.Above(source.finest);
		const TileKey first = tile.Above(source.first);
		const auto state = [this](const TileKey& key) {
			const auto found = tiles.find(key);
			return found == tiles.end() ? State::Waiting : found->second.state;
		};
		if (const State there = state(first); there == State::Ready || there == State::Incomplete)
			for (TileKey key = tile.Above(source.finest); key.zoom >= source.first; key = key.Parent())
				if (const State of = state(key); of != State::NotThere && of != State::Incomplete)
					return key;
		Ask(first, 1);   // also so that it is not forgotten
		return tile.Above(std::min(sources.front().finest, source.first - 1));
	}

	template <typename Content>
	void TileStore<Content>::AskAhead(const TileKey& tile)
	{
		if (Best(tile) == tile)
			Ask(tile, 0);
	}

	template <typename Content>
	uint32 TileStore<Content>::GetFinestAt(const LongitudeLatitude& place) const
	{
		double x, y;
		const TileKey tile = TileAt(place, finest, x, y);
		const TileSource& source = SourceOf(sources, tile);
		const auto found = source.first == 0 ? tiles.end() : tiles.find(tile.Above(source.first));
		const bool isNone = found != tiles.end() && (found->second.state == State::NotThere || found->second.state == State::Failed);
		return isNone ? sources.front().finest : source.finest;
	}

	template <typename Content>
	std::vector<std::string> TileStore<Content>::GetCredits() const
	{
		std::vector<std::string> credits;
		for (const TileSource& source : sources)
			if (std::any_of(tiles.begin(), tiles.end(), [&](const auto& entry) {
				return entry.second.source == &source && entry.second.content && entry.second.asked + 1 >= frame; }))
				credits.push_back(source.credit);
		return credits;
	}

	template <typename Content>
	void TileStore<Content>::AskFor(const TileKey& tile, bool isAny, uint32 zoomThere)
	{
		const TileKey best = Best(tile);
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
		offline = arrival.result == DownloadResult::Failed;
		if (arrival.result == DownloadResult::NotThere)
		{
			tile.state = State::NotThere;
			return;
		}
		if (!offline && tile.asked + 1 < frame)   // looked past already, but it is in the folder now
		{
			tiles.erase(found);
			return;
		}
		if (!offline)
			try
			{
				tile.content = make(SourceOf(sources, arrival.tile), arrival.tile, arrival.bytes);
				tile.since = time;
				tile.state = tile.content ? State::Ready : State::Incomplete;
				ready += tile.content ? 1 : 0;
				return;
			}
			catch (const std::exception&) {}
		tile.state = State::Failed;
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
