// Public transport: what leaves a stop, and connections. With a network Transitous answers, a free service run by volunteers
// that knows delays; without one, or when it fails, the timetables on the device do, which come with the regions.
#pragma once
#include "Regions.h"
#include "core/Transit.h"
#include <map>
#include <winrt/Windows.Data.Json.h>
#include <winrt/Windows.Web.Http.h>

namespace carto
{
	// All times here are minutes since 1970 in UTC.
	struct Transport : std::enable_shared_from_this<Transport>
	{
		Transport(std::wstring folder, std::shared_ptr<Regions> regions) : m_folder(std::move(folder)), m_regions(std::move(regions)) {}

		std::atomic<bool> isLive{ true }; // may ask Transitous

		// Brings the timetables of the regions on the device up to date, when the connection costs nothing, and deletes those
		// without a region.
		winrt::fire_and_forget Renew();

		// From a background thread. All of them take their time and throw nothing.
		// Those of a platform when the name is that of one (NameOf).
		std::vector<Departure> Departures(Point at, std::string const& name, std::string const& kind, int64_t from, size_t most, bool live = true); // live: may ask Transitous, and looks up to a week ahead
		std::optional<Connection> Ride(Departure const& departure); // from that stop on
		std::vector<Connection> Connect(Point from, Point to, int64_t when, bool arrive); // a later call ends it with nothing

		void Cancel() { ++m_searches; } // what Connect is looking for

	// Stops as the timetables on the device have them: one for each station, with one name.
		struct Stop { Point at; std::string name, kind; };
		std::optional<Stop> Find(Point at, std::string const& name, std::string const& kind); // none when it is in no timetable
		// The stop that this one or this platform belongs to, and all its platforms. No platforms when it is in no timetable.
		std::pair<Stop, std::vector<Platform>> Platforms(Point at, std::string const& name, std::string const& kind);
		void ReplaceStops(TileId tile, TileMesh& places); // all of them in the tile, instead of those that they are
		uint32_t Changes() const { return m_changes; } // another number once there are others
		// Whether the timetables are open, which takes a small phone a second. If not, that begins, and `then` is called after it.
		bool IsOpen(std::function<void()> then);

	private:
		std::vector<std::shared_ptr<Transit const>> Timetables();
		winrt::Windows::Data::Json::JsonObject Ask(std::wstring const& what, std::chrono::seconds patience);
		std::optional<Connection> FindRide(Departure const& departure);
		std::string CodeAt(Halt const& call);
		void NameStops(Connection& c);
		std::vector<Connection> Offline(Point from, Point to, int64_t when, bool arrive, uint32_t mine);

		std::wstring m_folder;
		std::shared_ptr<Regions> m_regions;
		std::mutex m_lock;
		std::map<std::wstring, std::shared_ptr<Transit const>> m_open; // by file
		std::chrono::steady_clock::time_point m_asked{};
		std::string m_askedFor; // the regions
		std::vector<std::shared_ptr<Transit const>> m_list; // of Timetables, as of m_listed
		uint32_t m_listed{};
		bool m_renewing{};
		std::atomic<bool> m_opening{}, m_isOpen{};
		std::atomic<uint32_t> m_changes{};
		std::atomic<uint32_t> m_searches{};
		winrt::Windows::Web::Http::HttpClient m_client{ nullptr };
	};
}
