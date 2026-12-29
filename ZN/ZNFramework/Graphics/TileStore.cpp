#include "TileStore.h"
#include "ZNTexture.h"
#include "ZNFramework/Core/ZNDownload.h"
#include "ZNFramework/Core/ZNLog.h"
#include "ZNFramework/Graphics/Platform/GraphicsAPI.h"
#include <algorithm>
#include <fstream>
#include <functional>
#include <iterator>

using namespace ZNFramework;

namespace
{
	constexpr size_t kThreads = 4;          // also how many the server is asked for at once
	constexpr double kRetrySeconds = 15.0;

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

const ZNTexture* TileStore::Get(const TileKey& key)
{
	const auto [found, isNew] = tiles.try_emplace(key);
	Tile& tile = found->second;
	if (isNew || (!tile.texture && tile.retry > 0.0 && time >= tile.retry))
	{
		tile.retry = 0.0;
		std::lock_guard lock(mutex);
		wanted.push_back(key);
		news.notify_one();
	}
	return tile.texture.get();
}

void TileStore::Update(double seconds, uint32 most)
{
	time += seconds;
	std::vector<Arrival> now;
	{
		std::lock_guard lock(mutex);
		const auto end = arrived.begin() + std::min<size_t>(arrived.size(), most);
		now.assign(std::make_move_iterator(arrived.begin()), std::make_move_iterator(end));
		arrived.erase(arrived.begin(), end);
	}
	for (const Arrival& arrival : now)
	{
		Tile& tile = tiles[arrival.tile];
		offline = arrival.bytes.empty();
		if (!offline)
			try
			{
				std::unique_ptr<ZNTexture> texture(Platform::CreateTexture());
				texture->InitFromMemory(arrival.bytes.data(), arrival.bytes.size(), true);
				tile.texture = std::move(texture);
				++ready;
				continue;
			}
			catch (const std::exception&) {}   // not a picture
		tile.retry = time + kRetrySeconds;
	}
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
			// Coarse ones first: they cover the most.
			const auto next = std::min_element(wanted.begin(), wanted.end(), [](const TileKey& a, const TileKey& b) { return a.zoom < b.zoom; });
			tile = *next;
			wanted.erase(next);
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
