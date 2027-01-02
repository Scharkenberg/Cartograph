// The timetable of a part of the world: what leaves a stop, and connections from one place to another with their walks.
// regions/transit.cpp makes these files from public timetables (GTFS).
//
// The file: TransitHead, then one gzip block. Its numbers are varints (signed ones zigzag), a text is its length and its bytes,
// places are in steps of 2^-26 of the world, and a list has its length in front.
//   name and source; names; stations (name, x, y from the one before, their stops: x, y from the station, platform);
//   lines (name, vehicle, color + 1 or 0, agency); services (a bit for each day);
//   stretches (stop, stop, points in between), sorted; patterns (line, headsign, stops with bits for no boarding and no
//   leaving, each stretch + 1 or 0; time profiles; trips: minutes after the one before, profile, service).
// A profile has for each stop the minutes from leaving the last one, and those it waits. No trip of a pattern overtakes another.
// Texts are indices into the names. All times are minutes in the time of the region.
#pragma once
#include "Index.h"
#include "Tile.h"
#include <functional>
#include <memory>
#include <optional>
#include <set>

namespace carto
{
	struct TransitHead
	{
		static constexpr uint32_t Mark = 0x31544743; // "CGT1", changes with the format
		uint32_t mark{ Mark }, day{}, days{}, size{}; // the first day, since 1970, and how many; size: of the block
	};

	enum class Vehicle : uint8_t { Walk, Train, Suburban, Subway, Tram, Bus, Ferry, Cable };

	struct Halt { std::string stop, platform; Point at; int64_t arrives{}, leaves{}, plannedArrives{}, plannedLeaves{}; std::string shortName{}; bool moved{}; }; // minutes since 1970; shortName: without the city; moved: to another platform than planned

	struct Leg
	{
		Vehicle by{};
		std::string line, toward, agency;
		std::vector<Halt> calls; // where it starts, stops in between, and ends
		std::vector<Point> way;
		bool live{}, cancelled{}; // what a timetable cannot know
		double meters{}; // of a walk, once it is known
		int64_t Leaves() const { return calls.front().leaves; }
		int64_t Arrives() const { return calls.back().arrives; }
	};

	struct Connection
	{
		std::vector<Leg> legs;
		int64_t Leaves() const { return legs.front().Leaves(); }
		int64_t Arrives() const { return legs.back().Arrives(); }
		size_t Changes() const { size_t n = 0; for (auto const& l : legs) n += l.by != Vehicle::Walk; return n ? n - 1 : 0; }
	};

	struct Departure
	{
		int64_t at{};
		Vehicle by{};
		std::string line, toward, platform;
		uint32_t trip{}, stop{}; // of Transit::Ride, with `day`
		int32_t day{};
		int64_t planned{};
		bool live{}, cancelled{};
		std::string id; // of the trip, when it comes from the network
		bool moved{}; // to another platform than planned
	};

	// Where people wait, as the map and the cards have it. Its place is never that of another one.
	struct StopLine { Vehicle by; std::string name; std::vector<std::string> goals; size_t usual{}; }; // where it goes from there, what is most frequent first; the usual ones are more than a few runs to a depot
	struct Platform { Point at; std::string code, toward; Vehicle by; std::vector<uint32_t> stops; std::vector<StopLine> lines; }; // stops: of the timetable
	// "Hennersdorf Erbgericht, Platform 1", or ", to Freiberg" where the source knows no number. Just the stop for its only one.
	std::string NameOf(std::string const& stop, Platform const& platform);
	std::string StopOf(std::string_view name); // the stop in such a name, or all of it

	// "Gl. 14" is 14. What no sign at the stop says is empty: codes like "BW" for the western side of the road.
	std::string PlatformOf(std::string_view code);

	struct Transit
	{
		static constexpr double Steps = 1 << 26;

		// Throws std::runtime_error when the file is none of these or damaged.
		explicit Transit(std::vector<uint8_t> const& file);

		uint32_t FirstDay() const { return m_day; }
		uint32_t Days() const { return m_days; }
		bool Knows(int64_t minute) const { return minute >= int64_t(m_day) * 1440 && minute < int64_t(m_day + m_days) * 1440; }
		std::string const& Name() const { return m_name; }
		std::string const& Source() const { return m_source; } // whose data it is

		// The station that a stop on the map is, if it is one: it has the name, or a platform right there.
		std::optional<uint32_t> Find(Point at, std::string_view name, std::string_view kind) const;
		// Its name without the city, in which most stops begin with that: "Altmarkt" in Dresden, but "Hennersdorf Erbgericht".
		std::string const& ShortName(uint32_t station) const { return m_stations[station].shortName; }
		static std::string_view KindOf(Vehicle by); // as in OpenStreetMap: "tram_stop"
		std::string_view KindOf(uint32_t station) const { return KindOf(m_stations[station].by); }
		std::string WithoutCity(std::string const& name) const;
		std::set<std::string> const& Cities() const { return m_cities; }
		// The places of a station where something stops. Those at the very same place are one, with all their numbers.
		std::vector<Platform> PlatformsOf(uint32_t station) const;
		// The number of the platform at this very place; empty when there is none.
		std::string const& CodeAt(Point at, std::string_view name) const;
		// Each station as a place of the map, and each of its platforms. From PlatformZoom on they take its place, and those that
		// are very close to another one follow when there is room between them: Poi::energies has the zoom in quarters. Their rank
		// is PlatformRank, and behind their kind stands where most leave to, up to a zero.
		static constexpr int PlatformZoom = 16;
		static constexpr uint8_t PlatformRank = 21;
		void AddStops(TileId tile, TileMesh& to) const;

		// Whether what leaves from somewhere leaves from this stop: how well the names match (MatchStop), how many meters it is
		// away, and a bit for each Vehicle there. Another stop close by is not it, so that nobody waits where nothing comes.
		static bool IsSame(std::string_view kind, int match, double away, uint32_t vehicles);
		// The stations that a stop on the map is: those with its very name, or else the closest one that IsSame.
		std::vector<uint32_t> StationsAt(Point at, std::string_view name, std::string_view kind = {}) const;
		std::string const& NameOf(uint32_t station) const { return m_names[m_stations[station].name]; }
		Point PlaceOf(uint32_t station) const { return m_stations[station].at; }
		std::vector<Departure> Departures(uint32_t station, int64_t from, size_t most, Platform const* only = nullptr) const;
		// From the stop of this departure to the last one.
		Leg Ride(Departure const& departure) const;

		// The best ways, in the order in which they leave: none that leaves earlier and arrives later than another one without
		// fewer changes. With `arrive` they arrive by then. Nothing when `stop` says so.
		std::vector<Connection> Connect(Point from, Point to, int64_t when, bool arrive, size_t most, std::function<bool()> const& stop = {}) const;

	private:
		struct Station { uint32_t name, first, count; Point at; Vehicle by{ Vehicle::Walk }; std::string shortName; uint32_t vehicles{}; }; // by: the greatest that stops there; vehicles: a bit for each
		struct Stop { uint32_t station, platform; Point at; };
		struct Line { uint32_t name, agency; Vehicle by; };
		struct Pattern { uint32_t line, toward, first, count, times, trips, tripCount; }; // first: in m_calls; times: in m_times
		struct PatternCall { uint32_t stop : 30, noBoarding : 1, noLeaving : 1; uint32_t stretch; }; // the stretch after it, + 1
		struct Times { uint16_t arrives, leaves; }; // minutes after the start
		struct Trip { uint16_t start, profile, service; };
		struct Visit { uint32_t pattern; uint16_t call; };
		struct Near { uint32_t stop; uint16_t minutes; };
		struct Search;

		bool Runs(uint16_t service, int64_t day) const { return day >= 0 && day < int64_t(m_days) && m_services[service] >> day & 1; }
		Times const* TimesOf(Pattern const& p, Trip const& t) const { return &m_times[p.times + size_t(t.profile) * p.count]; }
		std::vector<Near> Around(Point at, double meters, uint32_t least) const;
		Leg LegOf(uint32_t pattern, Trip const& trip, int64_t start, uint32_t first, uint32_t last) const;

		uint32_t m_day{}, m_days{};
		std::string m_name, m_source;
		std::vector<std::string> m_names;
		std::vector<Station> m_stations;
		std::vector<Stop> m_stops;
		std::set<std::string> m_cities;
		std::vector<Line> m_lines;
		std::vector<uint64_t> m_services;
		std::vector<uint8_t> m_points; // of the stretches, still packed
		std::vector<uint32_t> m_stretches; // where each begins
		std::vector<Pattern> m_patterns;
		std::vector<PatternCall> m_calls;
		std::vector<Times> m_times;
		std::vector<Trip> m_trips;
		std::vector<uint32_t> m_visitsAt; // by stop
		std::vector<Visit> m_visits;
		std::unordered_map<uint64_t, std::vector<uint32_t>> m_cells; // stops
	};
}
