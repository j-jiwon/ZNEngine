#include "TileStore.h"
#include "ZNTexture.h"
#include "ZNFramework/Core/ZNDownload.h"
#include "ZNFramework/Core/ZNLog.h"
#include "ZNFramework/Graphics/Platform/GraphicsAPI.h"
#include <algorithm>
#include <chrono>
#include <fstream>
#include <functional>
#include <iterator>

using namespace ZNFramework;

namespace
{
	constexpr size_t kThreads = 10;          // also how many the server is asked for at once
	constexpr double kRetrySeconds = 15.0;
	constexpr double kSecondsPerFrame = 0.003;   // for making textures
	constexpr size_t kMostTextures = 1200;       // 256 x 256 each: about 300 MB

	void Replace(std::string& text, const std::string& what, uint32 number)
	{
		if (const size_t at = text.find(what); at != std::string::npos)
			text.replace(at, what.size(), std::to_string(number));
	}
}

TileStore::TileStore(std::string inAddress, std::filesystem::path inFolder)
	: address(std::move(inAddress)), folder(std::move(inFolder))
{
	for (size_t i = 0; i < kThreads; ++i)
		threads.emplace_back([this] { Work(); });
}

TileStore::~TileStore()
{
	{
		std::lock_guard lock(mutex);
		stop = true;
	}
	news.notify_all();
	for (std::thread& thread : threads)
		thread.join();
}

TileStore::Picture TileStore::Find(const TileKey& key)
{
	const auto found = tiles.find(key);
	if (found == tiles.end() || !found->second.texture)
		return {};
	found->second.asked = frame;
	return { found->second.texture.get(), time - found->second.since };
}

void TileStore::Ask(const TileKey& key, uint32 urgency)
{
	const auto [found, isNew] = tiles.try_emplace(key);
	Tile& tile = found->second;
	tile.urgency = tile.asked == frame ? std::max(tile.urgency, urgency) : urgency;
	tile.asked = frame;
	if (isNew || (!tile.texture && tile.retry > 0.0 && time >= tile.retry))
	{
		tile.retry = 0.0;
		std::lock_guard lock(mutex);
		wanted.push_back(key);
		news.notify_one();
	}
}

void TileStore::Update(double seconds)
{
	using Clock = std::chrono::steady_clock;
	time += seconds;
	SortWanted();
	Forget();
	++frame;

	const Clock::time_point start = Clock::now();
	while (std::chrono::duration<double>(Clock::now() - start).count() < kSecondsPerFrame)
	{
		Arrival arrival;
		{
			std::lock_guard lock(mutex);
			if (arrived.empty())
				return;
			arrival = std::move(arrived.front());
			arrived.pop_front();
		}
		const auto found = tiles.find(arrival.tile);
		if (found == tiles.end())
			continue;
		Tile& tile = found->second;
		offline = arrival.bytes.empty();
		if (!offline && tile.asked + 1 < frame)   // looked past already, but it is in the folder now
		{
			tiles.erase(found);
			continue;
		}
		if (!offline)
			try
			{
				std::unique_ptr<ZNTexture> texture(Platform::CreateTexture());
				texture->InitFromMemory(arrival.bytes.data(), arrival.bytes.size(), true);
				tile.texture = std::move(texture);
				tile.since = time;
				++ready;
				continue;
			}
			catch (const std::exception&) {}   // not a picture
		tile.retry = time + kRetrySeconds;
	}
}

// Also drops what is no longer asked for: on the way down to a town many are only wanted for a moment.
void TileStore::SortWanted()
{
	std::lock_guard lock(mutex);
	std::erase_if(wanted, [this](const TileKey& key) {
		const auto found = tiles.find(key);
		if (found != tiles.end() && found->second.asked == frame)
			return false;
		if (found != tiles.end())
			tiles.erase(found);
		return true;
	});
	std::stable_sort(wanted.begin(), wanted.end(), [this](const TileKey& a, const TileKey& b) { return tiles[a].urgency > tiles[b].urgency; });
}

void TileStore::Forget()
{
	if (ready <= kMostTextures)
		return;
	std::vector<uint64> asked;
	for (const auto& [key, tile] : tiles)
		if (tile.texture)
			asked.push_back(tile.asked);
	// A quarter at once, but nothing that was in the last picture.
	std::nth_element(asked.begin(), asked.begin() + asked.size() / 4, asked.end());
	const uint64 oldest = asked[asked.size() / 4];
	ready -= std::erase_if(tiles, [&](const auto& entry) {
		return entry.second.texture && entry.second.asked <= oldest && entry.second.asked < frame; });
}

void TileStore::Work()
{
	for (;;)
	{
		TileKey tile;
		{
			std::unique_lock lock(mutex);
			news.wait(lock, [this] { return stop || !wanted.empty(); });
			if (stop)
				return;
			tile = wanted.front();
			wanted.pop_front();
		}
		Arrival arrival = { tile, {} };
		Fetch(tile, arrival.bytes);
		std::lock_guard lock(mutex);
		arrived.push_back(std::move(arrival));
	}
}

void TileStore::Fetch(const TileKey& tile, std::vector<uint8>& bytes) const
{
	const std::filesystem::path file = folder / std::to_string(tile.zoom) / (std::to_string(tile.x) + "_" + std::to_string(tile.y));
	if (std::ifstream stored(file, std::ios::binary); stored)
		bytes.assign(std::istreambuf_iterator<char>(stored), {});
	if (!bytes.empty())
		return;

	std::string url = address;
	Replace(url, "{z}", tile.zoom);
	Replace(url, "{x}", tile.x);
	Replace(url, "{y}", tile.y);
	if (!Download(url, bytes))
	{
		bytes.clear();
		return;
	}

	// Under another name until it is complete, so that a stop in between leaves no half picture.
	std::error_code error;
	std::filesystem::create_directories(file.parent_path(), error);
	std::filesystem::path part = file;
	part += ".part";
	std::ofstream(part, std::ios::binary).write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
	std::filesystem::rename(part, file, error);
}
