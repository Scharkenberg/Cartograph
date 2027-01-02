// Keeps the names of the tiles that were loaded in one file, for the search. Nothing else is written there, and it stays on
// the device.
#pragma once
#include "core/Index.h"
#include <atomic>
#include <mutex>
#include <string>
#include <unordered_map>

namespace carto
{
	struct NameStore
	{
		explicit NameStore(std::wstring path) : m_path(std::move(path)) {}

		void Add(TileId id, TileMesh const& mesh); // from the thread that read the tile
		std::vector<Found> Find(std::string const& query, Point center, size_t most); // empty when a newer search has begun
		void Flush();

		std::vector<Found> Near(Wanted category, Point center, double meters, size_t most);

	private:
		std::vector<Found> Find(Finder finder, size_t most);
		static constexpr size_t Limit = 8 << 20, Kept = 6 << 20, Batch = 128 << 10;
		static constexpr uint32_t Days = 30; // CARTO lets its data be kept no longer
		void Open();
		void Write();

		std::wstring m_path;
		std::mutex m_lock;
		bool m_open{};
		size_t m_size{};
		std::vector<uint8_t> m_new; // not yet in the file
		std::unordered_map<uint64_t, uint32_t> m_known; // tiles, and the day they were read
		std::atomic<uint32_t> m_search{};
	};
}
