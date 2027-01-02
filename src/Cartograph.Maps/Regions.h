// The regions that the user keeps on the device: loads them, one after the other, and hands out their tiles. A download that
// was cut off goes on where it stopped.
#pragma once
#include "Source.h"
#include "core/Guide.h"
#include "core/Region.h"
#include "core/Roads.h"
#include <atomic>
#include <chrono>
#include <map>

namespace carto
{
	enum class RegionState { Loading, Paused, Ready, Failed };

	struct RegionInfo { uint32_t id{}, tiles{}, ready{}; uint64_t bytes{}; RegionState state{}; bool fromCarto{}; Area area; std::string name; bool hasGuide{}; uint64_t guideBytes{}; std::string source; };

	// A ready-made region: the map along its border, and its towns, addresses and places.
	struct Offer { winrt::hstring id, name, group; uint32_t day{}; uint64_t bytes{}; bool installed{}, newer{}; };

	// What the connection to the network costs the user.
	enum class Cost { None, Free, Metered }; // None: there is no connection
	Cost CostNow();
	winrt::Windows::Foundation::IAsyncOperation<winrt::Windows::Storage::Streams::IBuffer> GetPublished(winrt::hstring file); // from the release with the regions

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
		winrt::Windows::Foundation::IAsyncAction Offers(std::shared_ptr<std::vector<Offer>> offers); // what is published, into `offers`
		winrt::Windows::Foundation::IAsyncAction Install(winrt::hstring id); // or brings its places up to date
		void Pause(uint32_t id);
		void Resume(uint32_t id);
		void Remove(uint32_t id);
		std::vector<RegionInfo> List() const;

		// Among the towns, addresses and places of all regions.
		std::vector<Found> Find(std::string const& query, Point center, size_t most);
		std::vector<std::pair<std::string, Point>> Numbers(Point from, Point to); // of houses
		std::shared_ptr<TileMesh const> Places(TileId tile, Wanted only = {}); // nothing but these
		std::vector<Found> Near(Wanted category, Point center, double meters, size_t most); // the nearest first, for each region; their score is the distance
		uint32_t GuideChanges() const { return m_guideChanges; } // another number once there is something new to read
		std::optional<Guide::Close> Closest(Point at);
		std::vector<std::pair<std::string, Point>> NumbersOf(Point at, std::string const& street, std::string const& town);
		std::optional<Details> Lookup(Point at, std::string const& name, std::string const& kind);
		// On the roads of all regions. Takes its time; a later call ends it with nothing.
		std::optional<Route> Way(std::vector<Point> const& through, Travel by, double heading = std::numeric_limits<double>::quiet_NaN(), Avoid avoid = {}); // the heading: see FindRoute
		std::vector<Route> OtherWays(Route const& route); // ended by the next Way
		void GiveUp() { ++m_ways; ++m_alongs; }

		// Places of a category, or with these words, along a route; see FindAlong. A later call ends it with nothing.
		std::vector<Detour> Along(Route const& route, Wanted wanted, std::string const& query, double most);

		void HideCarto(bool hide) { m_hidesCarto = hide; } // as if its tiles were not here
		bool Has(TileId t) const { return Depth(t) > 0; }
		int Depth(TileId t) const; // the highest zoom of the region that holds this tile, or 0
		std::optional<std::vector<uint8_t>> Read(TileId t, bool& fromCarto) const; // unzipped; nothing when it is not here or damaged

	private:
		struct Region
		{
			RegionHead head;
			RegionPlan plan;
			std::vector<Stored> tiles;
			uint32_t wanted{}, ready{}; // tiles: inside the region, and loaded
			uint64_t end{};
			RegionState state{};
			winrt::file_handle file;
			std::shared_ptr<Guide> guide; // once it is needed
			bool hasGuide{};
			bool paid{}; // the user wants it on this metered connection, too
			bool Read(uint64_t at, void* to, size_t size) const;
			bool Write(uint64_t at, void const* from, size_t size) const;
		};

		// All of these are called with the lock held.
		bool CanUseCarto() const { return m_keyAllows && !m_key.empty(); }
		std::shared_ptr<Region> Load(uint32_t id, bool& useless) const; // useless: no app could ever read this file
		uint32_t Create(std::shared_ptr<Region> region, std::string const& name, Area const& area, bool carto);
		std::vector<std::shared_ptr<Guide>> Guides();
		void Continue(); // what was interrupted goes on by itself, but not at the user's cost
		void Pump();
		void Arrived(uint32_t run, uint32_t index, Source::Result result, std::span<uint8_t const> data);
		void Stop(Region& region, RegionState state, wchar_t const* why);
		void Tell(bool now);
		std::wstring Path(uint32_t id) const { return m_folder + L"\\" + std::to_wstring(id) + L".region"; }
		std::wstring GuidePath(uint32_t id) const { return m_folder + L"\\" + std::to_wstring(id) + L".guide"; }

		std::wstring m_folder;
		mutable std::mutex m_lock;
		bool m_open{}, m_closed{};
		winrt::hstring m_key;
		bool m_keyAllows{};
		std::vector<std::shared_ptr<Roads>> OpenRoads();
		std::atomic<uint32_t> m_ways{}, m_alongs{}, m_finds{}, m_guideChanges{};
		std::mutex m_finding;
		std::atomic<bool> m_hidesCarto{};
		std::map<uint32_t, std::shared_ptr<Region>> m_regions;
		uint32_t m_lastId{}; // also of files that could not be read, so that none is written over

		// The download that runs now. Answers to an earlier one are not for it.
		uint32_t m_active{}, m_run{}, m_next{}, m_flying{}, m_errors{};
		bool m_waiting{};
		std::vector<uint32_t> m_again;
		std::shared_ptr<Source> m_source;
		std::chrono::steady_clock::time_point m_told{};
	};
}
