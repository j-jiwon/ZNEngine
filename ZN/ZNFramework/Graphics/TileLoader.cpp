#include "TileLoader.h"
#include <algorithm>
#include <chrono>
#include <fstream>
#include <iterator>

using namespace ZNFramework;

namespace
{
	constexpr size_t kThreads = 8;          // also how many the server is asked for at once

	void Replace(std::string& text, const std::string& what, uint32 number)
	{
		if (const size_t at = text.find(what); at != std::string::npos)
			text.replace(at, what.size(), std::to_string(number));
	}
}

TileLoader::TileLoader(std::vector<TileSource> inSources)
	: sources(std::move(inSources))
{
	for (size_t i = 0; i < kThreads; ++i)
		threads.emplace_back([this] { Work(); });
}

TileLoader::~TileLoader()
{
	{
		std::lock_guard lock(mutex);
		stop = true;
	}
	news.notify_all();
	for (std::thread& thread : threads)
		thread.join();
}

void TileLoader::Want(const TileKey& tile)
{
	std::lock_guard lock(mutex);
	wanted.push_back(tile);
	news.notify_one();
}

void TileLoader::Sort(const std::function<bool(const TileKey&)>& isWanted, const std::function<uint32(const TileKey&)>& urgency)
{
	std::lock_guard lock(mutex);
	std::erase_if(wanted, [&](const TileKey& tile) { return !isWanted(tile); });
	std::stable_sort(wanted.begin(), wanted.end(), [&](const TileKey& a, const TileKey& b) { return urgency(a) > urgency(b); });
}

bool TileLoader::Take(Arrival& arrival)
{
	std::lock_guard lock(mutex);
	if (arrived.empty())
		return false;
	arrival = std::move(arrived.front());
	arrived.pop_front();
	return true;
}

void TileLoader::Work()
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
		Arrival arrival = { tile, {}, DownloadResult::Failed };
		arrival.result = Fetch(tile, arrival.bytes);
		std::lock_guard lock(mutex);
		arrived.push_back(std::move(arrival));
	}
}

DownloadResult TileLoader::Fetch(const TileKey& tile, std::vector<uint8>& bytes) const
{
	const TileSource& source = SourceOf(sources, tile);
	const std::filesystem::path file = source.folder / std::to_string(tile.zoom) / (std::to_string(tile.x) + "_" + std::to_string(tile.y));
	if (std::ifstream stored(file, std::ios::binary); stored)
		bytes.assign(std::istreambuf_iterator<char>(stored), {});
	std::error_code error;
	const auto isOld = [&] {
		const auto written = std::filesystem::last_write_time(file, error);
		return !error && std::filesystem::file_time_type::clock::now() - written > std::chrono::hours(24 * source.days);
	};
	if (!bytes.empty() && (source.days == 0 || !isOld()))
		return DownloadResult::Done;

	std::string url = source.address;
	Replace(url, "{z}", tile.zoom);
	Replace(url, "{x}", tile.x);
	Replace(url, "{y}", tile.y);
	std::vector<uint8> fresh;
	if (const DownloadResult result = Download(url, fresh); result != DownloadResult::Done)
		return bytes.empty() ? result : DownloadResult::Done;   // an old one is better than none
	bytes = std::move(fresh);

	// Under another name until it is complete, so that a stop in between leaves no half picture.
	std::filesystem::create_directories(file.parent_path(), error);
	std::filesystem::path part = file;
	part += ".part";
	std::ofstream(part, std::ios::binary).write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
	std::filesystem::rename(part, file, error);
	return DownloadResult::Done;
}
