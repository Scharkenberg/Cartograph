// The regions that the user keeps on the device: loads them, one after the other, and hands out their tiles. A download that
// was cut off goes on where it stopped.
#pragma once
#include "Source.h"
#include "core/Region.h"
#include <chrono>
#include <map>

namespace carto
{
	enum class RegionState { Loading, Paused, Ready, Failed };

	struct RegionInfo { uint32_t id{}, tiles{}, ready{}; uint64_t bytes{}; RegionState state{}; bool fromCarto{}; Area area; std::string name; };

	struct Regions : std::enable_shared_from_this<Regions>
	{
		// OpenFreeMap's terms allow 3,000 tiles and 50 MB in one download. CARTO's own limit is its monthly quota.
		static constexpr uint32_t FreeTiles = 3000, CartoTiles = 100'000;
		static constexpr uint64_t FreeBytes = 50'000'000;

		explicit Regions(std::wstring folder) : m_folder(std::move(folder)) {}
		std::function<void()> changed; // from any thread, now and then while loading; must not call back into this

		void Open(); // reads what is there, once
		void Close(); // stops loading for good
		void Wake(); // the network has changed
		void SetKey(winrt::hstring key, bool allowsOffline);
		bool UsesCarto() const { std::lock_guard const lock(m_lock); return CanUseCarto(); }

		winrt::Windows::Foundation::IAsyncAction Add(std::string name, Area area);
		void Pause(uint32_t id);
		void Resume(uint32_t id);
		void Remove(uint32_t id);
		std::vector<RegionInfo> List() const;

		bool Has(TileId t) const { return Depth(t) > 0; }
		int Depth(TileId t) const; // the highest zoom of the region that holds this tile, or 0
		std::optional<std::vector<uint8_t>> Read(TileId t) const; // unzipped; nothing when it is not here or damaged

	private:
		struct Region
		{
			RegionHead head;
			RegionPlan plan;
			std::vector<Stored> tiles;
			uint32_t ready{};
			uint64_t end{};
			RegionState state{};
			winrt::file_handle file;
			bool Read(uint64_t at, void* to, size_t size) const;
			bool Write(uint64_t at, void const* from, size_t size) const;
		};

		// All of these are called with the lock held.
		bool CanUseCarto() const { return m_keyAllows && !m_key.empty(); }
		std::shared_ptr<Region> Load(std::wstring const& path) const;
		void Continue(); // what was interrupted goes on by itself, but not at the user's cost
		void Pump();
		void Arrived(uint32_t run, uint32_t index, Source::Result result, std::span<uint8_t const> data);
		void Stop(Region& region, RegionState state, wchar_t const* why);
		void Tell(bool now);
		std::wstring Path(uint32_t id) const { return m_folder + L"\\" + std::to_wstring(id) + L".region"; }

		std::wstring m_folder;
		mutable std::mutex m_lock;
		bool m_open{}, m_closed{};
		winrt::hstring m_key;
		bool m_keyAllows{};
		std::map<uint32_t, std::shared_ptr<Region>> m_regions;

		// The download that runs now. Answers to an earlier one are not for it.
		uint32_t m_active{}, m_run{}, m_next{}, m_flying{}, m_errors{};
		bool m_waiting{};
		std::vector<uint32_t> m_again;
		std::shared_ptr<Source> m_source;
		std::chrono::steady_clock::time_point m_told{};
	};
}
