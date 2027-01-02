#include "Transit.h"
#include "Cursor.h"
#include "Region.h"
#include <algorithm>
#include <bit>
#include <cstring>
#include <limits>
#include <map>
#include <tuple>

namespace carto
{
	namespace
	{
		constexpr double CellSide = 1 / 65536.0; // about 390 m at 51 degrees
		constexpr int Never = std::numeric_limits<int>::max() / 2;

		uint64_t CellOf(Point p) { return uint64_t(uint32_t(p.x / CellSide)) << 32 | uint32_t(p.y / CellSide); }
		double WorldPerMeter(Point p) { return std::cosh(Pi * (1 - 2 * p.y)) / 40'075'017; }
		// At 4.5 km/h, and ways are a third longer than the straight line.
		uint32_t WalkMinutes(double meters) { return uint32_t(std::ceil(meters * 1.3 / 75)); }
		[[noreturn]] void Damaged() { throw std::runtime_error("damaged timetable"); }
	}

	Transit::Transit(std::vector<uint8_t> const& file)
	{
		TransitHead head;
		if (file.size() < sizeof head) Damaged();
		std::memcpy(&head, file.data(), sizeof head);
		if (head.mark != TransitHead::Mark || head.size != file.size() - sizeof head || head.days == 0 || head.days > 64) Damaged();
		m_day = head.day;
		m_days = head.days;
		auto const data = Unzip(std::span(file).subspan(sizeof head));
		Cursor c{ data };
		auto const below = [](uint64_t v, size_t end) { if (v >= end) Damaged(); return uint32_t(v); };
		m_name = c.Text();
		m_source = c.Text();
		m_names.resize(c.Count());
		for (auto& n : m_names) n = WholeName(std::string(c.Text()));
		int64_t x = 0, y = 0;
		m_stations.resize(c.Count());
		for (auto& s : m_stations)
		{
			s.name = below(c.Number(), m_names.size());
			x += c.Signed();
			y += c.Signed();
			s.at = { double(x) / Steps, double(y) / Steps };
			s.first = uint32_t(m_stops.size());
			s.count = c.Count();
			for (uint32_t i = 0; i < s.count; ++i)
			{
				double const sx = double(x + c.Signed()) / Steps, sy = double(y + c.Signed()) / Steps;
				m_stops.push_back({ uint32_t(&s - m_stations.data()), below(c.Number(), m_names.size()), { sx, sy } });
			}
		}
		m_lines.resize(c.Count());
		for (auto& l : m_lines)
		{
			l.name = below(c.Number(), m_names.size());
			l.by = Vehicle(below(c.Number(), size_t(Vehicle::Cable) + 1));
			c.Small(); // its color
			l.agency = below(c.Number(), m_names.size());
		}
		m_services.resize(c.Count());
		for (auto& s : m_services) s = c.Number();
		uint32_t const stretches = c.Count();
		size_t const points = c.at;
		for (uint32_t i = 0; i < stretches; ++i)
		{
			m_stretches.push_back(uint32_t(c.at - points));
			for (uint32_t n = c.Count(); n--;) { c.Signed(); c.Signed(); }
		}
		m_points.assign(data.begin() + std::ptrdiff_t(points), data.begin() + std::ptrdiff_t(c.at));
		m_patterns.resize(c.Count());
		for (auto& p : m_patterns)
		{
			p.line = below(c.Number(), m_lines.size());
			p.toward = below(c.Number(), m_names.size());
			p.first = uint32_t(m_calls.size());
			p.count = c.Count();
			if (p.count < 2 || p.count > 0xFFFF) Damaged();
			for (uint32_t i = 0; i < p.count; ++i)
			{
				uint64_t const v = c.Number();
				PatternCall call{ below(v >> 2, m_stops.size()), uint32_t(v & 1), uint32_t(v >> 1 & 1), 0 };
				if (i + 1 < p.count) call.stretch = below(c.Number(), size_t(stretches) + 1);
				m_calls.push_back(call);
			}
			p.times = uint32_t(m_times.size());
			uint32_t const profiles = c.Count();
			for (uint32_t k = 0; k < profiles; ++k)
			{
				uint64_t t = 0;
				for (uint32_t i = 0; i < p.count; ++i)
				{
					uint64_t const arrives = t += c.Number(), leaves = t += c.Number();
					if (leaves > 0xFFFF) Damaged();
					m_times.push_back({ uint16_t(arrives), uint16_t(leaves) });
				}
			}
			p.trips = uint32_t(m_trips.size());
			p.tripCount = c.Count();
			uint64_t start = 0;
			for (uint32_t i = 0; i < p.tripCount; ++i)
			{
				start += c.Number();
				if (start > 0x7FFF) Damaged();
				uint16_t const profile = uint16_t(below(c.Number(), profiles)), service = uint16_t(below(c.Number(), m_services.size()));
				m_trips.push_back({ uint16_t(start), profile, service });
			}
		}

		m_visitsAt.assign(m_stops.size() + 1, 0);
		for (auto const& call : m_calls) ++m_visitsAt[call.stop + 1];
		for (size_t i = 1; i < m_visitsAt.size(); ++i) m_visitsAt[i] += m_visitsAt[i - 1];
		m_visits.resize(m_calls.size());
		auto next = m_visitsAt;
		for (uint32_t p = 0; p < m_patterns.size(); ++p)
			for (uint32_t i = 0; i < m_patterns[p].count; ++i) m_visits[next[m_calls[m_patterns[p].first + i].stop]++] = { p, uint16_t(i) };
		for (uint32_t s = 0; s < m_stops.size(); ++s) if (m_visitsAt[s] != m_visitsAt[s + 1]) m_cells[CellOf(m_stops[s].at)].push_back(s);

		// What stops at a station, and its place: the one of its greatest platforms that is closest to
		// their middle, as the middle itself may be in a building.
		for (auto& s : m_stations)
		{
			std::vector<Point> places;
			for (uint32_t stop = s.first; stop < s.first + s.count; ++stop)
			{
				auto by = Vehicle::Walk;
				for (uint32_t v = m_visitsAt[stop]; v < m_visitsAt[stop + 1]; ++v)
				{
					auto const b = m_lines[m_patterns[m_visits[v].pattern].line].by;
					s.vehicles |= 1u << int(b);
					if (by == Vehicle::Walk || b < by) by = b;
				}
				if (by == Vehicle::Walk) continue;
				if (s.by == Vehicle::Walk || by < s.by) { s.by = by; places.clear(); }
				if (by == s.by) places.push_back(m_stops[stop].at);
			}
			if (places.empty()) continue;
			auto const apart = [&](Point p) { double sum = 0; for (auto const& o : places) sum += std::hypot(o.x - p.x, o.y - p.y); return sum; };
			s.at = *std::min_element(places.begin(), places.end(), [&](Point a, Point b) { return apart(a) < apart(b); });
		}

		// A city is what the names of many stations begin with.
		std::unordered_map<std::string, int> often;
		auto const first = [](std::string const& name) { return name.substr(0, name.find_first_of(" ,")); };
		for (auto const& s : m_stations) if (s.by != Vehicle::Walk) ++often[first(m_names[s.name])];
		for (auto const& [word, n] : often) if (n >= 60 && word.size() > 4 && word != "Kurort" && word != "Sankt" && word != "Bahnhof" && word != "Neustadt") m_cities.insert(word);
		for (auto& s : m_stations) s.shortName = WithoutCity(m_names[s.name]);

	}

	// Stops with a line, and the walk there.
	std::vector<Transit::Near> Transit::Around(Point at, double meters, uint32_t least) const
	{
		std::vector<Near> found;
		double const r = meters * WorldPerMeter(at);
		for (auto x = uint32_t((at.x - r) / CellSide), x1 = uint32_t((at.x + r) / CellSide); x <= x1; ++x)
			for (auto y = uint32_t((at.y - r) / CellSide), y1 = uint32_t((at.y + r) / CellSide); y <= y1; ++y)
				if (auto const c = m_cells.find(uint64_t(x) << 32 | y); c != m_cells.end())
					for (auto const s : c->second)
						if (double const d = std::hypot(m_stops[s].at.x - at.x, m_stops[s].at.y - at.y); d <= r) found.push_back({ s, uint16_t(std::max(least, WalkMinutes(d / r * meters))) });
		return found;
	}

	std::string PlatformOf(std::string_view code)
	{
		for (std::string_view const word : { "Gleis", "Gl.", "Gl", "Bstg.", "Bstg", "Stg.", "Steig" }) if (code.starts_with(word)) { code.remove_prefix(word.size()); break; }
		while (!code.empty() && code.front() == ' ') code.remove_prefix(1);
		while (!code.empty() && code.back() == ' ') code.remove_suffix(1);
		auto const letter = [](char c) { return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z'); };
		size_t digits = 0;
		while (digits < code.size() && code[digits] >= '0' && code[digits] <= '9') ++digits;
		if (digits > 2 || code.size() > digits + 1 || (code.size() > digits && !letter(code[digits]))) return {};
		while (digits > 1 && code.front() == '0') { code.remove_prefix(1); --digits; }
		return std::string(code);
	}

	std::string Transit::WithoutCity(std::string const& name) const
	{
		auto const end = std::min(name.find_first_of(" ,"), name.size()), rest = name.find_first_not_of(" ,", end);
		// "Dresden Mitte" says more than "Mitte".
		return rest != name.npos && name.size() - rest > 5 && name[rest] != '(' && name.compare(rest, name.npos, "Bahnhof") && m_cities.contains(name.substr(0, end)) ? name.substr(rest) : name;
	}

	std::string NameOf(std::string const& stop, Platform const& p)
	{
		if (!p.code.empty()) return stop + (p.by <= Vehicle::Subway ? ", Track " : p.by == Vehicle::Ferry ? ", Pier " : ", Platform ") + p.code;
		return p.toward.empty() ? stop : stop + ", to " + p.toward;
	}

	std::string StopOf(std::string_view name)
	{
		for (std::string_view const word : { ", Track ", ", Pier ", ", Platform ", ", to " })
			if (auto const at = name.rfind(word); at != name.npos && at) return std::string(name.substr(0, at));
		return std::string(name);
	}

	std::vector<Platform> Transit::PlatformsOf(uint32_t station) const
	{
		auto const& s = m_stations.at(station);
		struct Place { Point at; std::set<std::string> codes; std::map<std::pair<Vehicle, uint32_t>, std::map<uint32_t, size_t>> lines; Vehicle by; std::vector<uint32_t> stops; };
		std::vector<Place> places;
		for (uint32_t i = s.first; i < s.first + s.count; ++i)
		{
			auto const& stop = m_stops[i];
			auto by = Vehicle::Walk;
			std::map<std::pair<Vehicle, uint32_t>, std::map<uint32_t, size_t>> lines; // and how often they go where
			for (uint32_t v = m_visitsAt[i]; v < m_visitsAt[i + 1]; ++v)
			{
				auto const& p = m_patterns[m_visits[v].pattern];
				auto const& line = m_lines[p.line];
				if (auto const b = line.by; by == Vehicle::Walk || b < by) by = b;
				if (m_visits[v].call + 1u < p.count && p.toward != s.name)
					for (uint32_t t = p.trips; t < p.trips + p.tripCount; ++t) lines[{ line.by, line.name }][p.toward] += size_t(std::popcount(m_services[m_trips[t].service]));
			}
			if (by == Vehicle::Walk) continue;
			auto const& code = m_names[stop.platform];
			auto it = std::find_if(places.begin(), places.end(), [&](Place const& p) {
				double const away = Meters(p.at, stop.at);
				return away < 2 || (away < 15 && !code.empty() && p.codes.contains(code)); // two sources or lines of business have a stop each
			});
			if (it == places.end()) it = places.insert(places.end(), { stop.at, {}, {}, by, {} });
			it->stops.push_back(i);
			if (!code.empty()) it->codes.insert(code);
			it->by = std::min(it->by, by);
			for (auto const& [line, goals] : lines) for (auto const& [goal, n] : goals) it->lines[line][goal] += n;
		}
		std::vector<Platform> all;
		for (auto const& p : places)
		{
			Platform one{ p.at, {}, {}, p.by, p.stops, {} };
			for (auto const& code : p.codes) one.code += (one.code.empty() ? "" : "/") + code;
			// Two when hardly more than half of them go to the first.
			auto const sorted = [](std::map<uint32_t, size_t> const& from) {
				std::vector<std::pair<size_t, uint32_t>> goals;
				for (auto const& [goal, n] : from) goals.push_back({ n, goal });
				std::sort(goals.rbegin(), goals.rend());
				return goals;
			};
			auto const goalOf = [&](uint32_t goal, Vehicle by) { return WithoutCity(by != Vehicle::Walk && by <= Vehicle::Subway ? TrainStop(m_names[goal]) : m_names[goal]); };
			std::map<uint32_t, size_t> every;
			size_t sum = 0;
			for (auto const& [line, to] : p.lines)
			{
				StopLine own{ line.first, m_names[line.second], {} };
				size_t runs = 0;
				for (auto const& [goal, n] : to) runs += n;
				for (auto const& [n, goal] : sorted(to))
				{
					every[goal] += n;
					sum += n;
					if (n * 10 < runs && !own.usual) own.usual = own.goals.size();
					auto text = goalOf(goal, line.first);
					std::erase(text, ','); // they are listed with commas
					if (std::find(own.goals.begin(), own.goals.end(), text) == own.goals.end()) own.goals.push_back(std::move(text));
				}
				if (!own.usual) own.usual = own.goals.size();
				one.lines.push_back(std::move(own));
			}
			// 2 before 11, and letters as they are.
			auto const value = [](std::string const& name) { auto const at = name.find_first_of("0123456789"); return at == name.npos ? 0 : std::atoi(name.c_str() + at); };
			std::stable_sort(one.lines.begin(), one.lines.end(), [&](StopLine const& a, StopLine const& b) { return std::tuple(a.by, value(a.name), a.name) < std::tuple(b.by, value(b.name), b.name); });
			auto const goals = sorted(every);
			if (!goals.empty()) one.toward = goalOf(goals[0].second, p.by);
			if (goals.size() > 1 && goals[0].first * 5 < sum * 3) one.toward += " / " + goalOf(goals[1].second, p.by);
			all.push_back(std::move(one));
		}
		// Trains whose track isn't known yet have a place of their own in the timetable, where nobody can wait. It is no platform; its departures stay with the stop.
		auto const onRails = [](Platform const& p) { return p.by != Vehicle::Walk && p.by <= Vehicle::Subway; };
		std::set<std::string> onTracks;
		for (auto const& p : all) if (onRails(p) && !p.code.empty()) for (auto const& l : p.lines) onTracks.insert(l.name);
		std::erase_if(all, [&](Platform const& p) { return onRails(p) && p.code.empty() && !p.lines.empty() && std::all_of(p.lines.begin(), p.lines.end(), [&](StopLine const& l) { return onTracks.contains(l.name); }); });
		auto const number = [](std::string const& code) { return code.empty() ? 1000 : code[0] >= '0' && code[0] <= '9' ? std::atoi(code.c_str()) : 500; };
		std::stable_sort(all.begin(), all.end(), [&](Platform const& a, Platform const& b) { return std::tuple(number(a.code), a.code, a.toward) < std::tuple(number(b.code), b.code, b.toward); });
		return all;
	}

	std::string const& Transit::CodeAt(Point at, std::string_view name) const
	{
		static std::string const none;
		auto const wanted = StopKey(name);
		std::string const* code = &none;
		double least = 3;
		for (auto const& n : Around(at, least, 0))
		{
			auto const& stop = m_stops[n.stop];
			auto const& s = m_stations[stop.station];
			if (double const away = Meters(at, stop.at); away < least && MatchStop(wanted, StopKey(m_names[s.name]), StopKey(s.shortName))) { least = away; code = &m_names[stop.platform]; }
		}
		return *code;
	}

	std::string_view Transit::KindOf(Vehicle by)
	{
		switch (by)
		{
		case Vehicle::Train: case Vehicle::Suburban: case Vehicle::Subway: return "station";
		case Vehicle::Tram: return "tram_stop";
		case Vehicle::Ferry: return "ferry_terminal";
		case Vehicle::Cable: return "aerialway_station";
		default: return "bus_stop";
		}
	}

	std::optional<uint32_t> Transit::Find(Point at, std::string_view name, std::string_view kind) const
	{
		if (!IsStop(kind)) return {};
		bool const rail = kind == "station" || kind == "halt" || kind == "railway";
		auto const wanted = StopKey(name);
		std::optional<uint32_t> best;
		double least = 1e9;
		for (auto const& n : Around(at, 400, 0))
		{
			auto const station = m_stops[n.stop].station;
			auto const& s = m_stations[station];
			double const away = Meters(at, m_stops[n.stop].at);
			int const match = MatchStop(wanted, StopKey(m_names[s.name]), StopKey(s.shortName));
			bool const sameKind = rail == (s.by <= Vehicle::Subway);
			if (!IsSame(kind, match, away, s.vehicles)) continue;
			if (double const cost = away + (match == 2 ? 0 : match ? 1000 : 2000) + (sameKind ? 0 : 200); cost < least) { least = cost; best = station; }
		}
		return best;
	}

	void Transit::AddStops(TileId tile, TileMesh& to) const
	{
		double const side = std::exp2(-tile.z), x = tile.x * side, y = tile.y * side;
		for (uint32_t i = 0; i < m_stations.size(); ++i)
		{
			auto const& s = m_stations[i];
			if (s.by == Vehicle::Walk || std::hypot(s.at.x - x - side / 2, s.at.y - y - side / 2) > side + 1000 * WorldPerMeter(s.at)) continue; // nothing stops there, or far away
			auto const platforms = tile.z < 14 ? std::vector<Platform>() : PlatformsOf(i); // not shown on those below
			// Up to zoom 18, two signs need 18 of the map's 512 * 2^zoom pixels between them. The first ones come first.
			std::vector<int> from(platforms.size());
			for (int z = PlatformZoom * 4; z <= 72; ++z) for (size_t a = 0; a < platforms.size(); ++a)
				if (!from[a] && (z == 72 || std::none_of(platforms.begin(), platforms.end(), [&](Platform const& o) {
					return from[size_t(&o - platforms.data())] && std::hypot(o.at.x - platforms[a].at.x, o.at.y - platforms[a].at.y) * 512 * std::exp2(z / 4.0) < 18; }))) from[a] = z;
			auto const add = [&](Point at, std::string const& name, std::string_view kind, uint8_t rank, std::vector<StopLine> const& lines, int from) {
				double const px = (at.x - x) / side * TileExtent, py = (at.y - y) / side * TileExtent;
				if (px < 0 || py < 0 || px >= TileExtent || py >= TileExtent) return;
				size_t const length = std::min<size_t>(name.size(), 200);
				to.pois.push_back({ int16_t(px), int16_t(py), uint32_t(to.poiText.size()), Category::Stops, rank, uint8_t(length), uint8_t(kind.size()), uint8_t(from) });
				to.poiText.append(name, 0, length).append(kind);
				if (rank != PlatformRank) return;
				// Each line with its vehicle and where it usually goes.
				for (auto const& line : lines)
				{
					to.poiText.append(1, char('0' + int(line.by))).append(line.name);
					for (size_t g = 0; g < line.usual; ++g) to.poiText.append(1, '\t').append(line.goals[g]);
					to.poiText.push_back('\n');
				}
				to.poiText.push_back('\0');
			};
			if (tile.z >= 14) for (size_t n = 0; n < platforms.size(); ++n)
			{
				auto const& p = platforms[n];
				add(p.at, carto::NameOf(s.shortName, platforms.size() > 1 ? p : Platform{ p.at, p.code, {}, p.by, {}, {} }), KindOf(p.by), PlatformRank, p.lines, from[n]);
			}
			add(s.at, s.shortName, KindOf(i), 20, {}, PlatformZoom * 4);
		}
	}

	bool Transit::IsSame(std::string_view kind, int match, double away, uint32_t vehicles)
	{
		auto const any = [&](std::initializer_list<Vehicle> list) { return std::any_of(list.begin(), list.end(), [&](Vehicle v) { return (vehicles >> int(v) & 1) != 0; }); };
		bool const ferry = kind == "ferry_terminal", rail = kind == "station" || kind == "halt" || kind == "railway";
		bool const fits = kind.empty() || (ferry ? any({ Vehicle::Ferry }) : rail ? any({ Vehicle::Train, Vehicle::Suburban, Vehicle::Subway, Vehicle::Cable }) : any({ Vehicle::Tram, Vehicle::Bus, Vehicle::Cable }));
		if (match == 2) return away <= 400 && (fits || !ferry); // trains and trams often share a name
		return fits && away <= (match ? rail ? 400 : 150 : rail ? 150 : 30);
	}

	std::vector<uint32_t> Transit::StationsAt(Point at, std::string_view name, std::string_view kind) const
	{
		auto const wanted = StopKey(name);
		std::vector<uint32_t> named;
		std::optional<uint32_t> other;
		int best = 0;
		double least = 1e9;
		for (auto const& n : Around(at, 400, 0))
		{
			auto const station = m_stops[n.stop].station;
			auto const& s = m_stations[station];
			double const away = Meters(at, m_stops[n.stop].at);
			int const match = MatchStop(wanted, StopKey(m_names[s.name]), StopKey(s.shortName));
			if (!IsSame(kind, match, away, s.vehicles)) continue;
			if (match == 2) { if (std::find(named.begin(), named.end(), station) == named.end()) named.push_back(station); }
			else if (match > best || (match == best && away < least)) { best = match; least = away; other = station; }
		}
		if (named.empty() && other) named.push_back(*other);
		return named;
	}

	std::vector<Departure> Transit::Departures(uint32_t station, int64_t from, size_t most, Platform const* only) const
	{
		std::vector<Departure> found;
		auto const& s = m_stations.at(station);
		int64_t const today = from >= 0 ? from / 1440 - m_day : -1;
		for (uint32_t stop = s.first; stop < s.first + s.count; ++stop)
			for (uint32_t v = m_visitsAt[stop]; v < m_visitsAt[stop + 1]; ++v)
			{
				if (only && std::find(only->stops.begin(), only->stops.end(), stop) == only->stops.end()) break;
				auto const& p = m_patterns[m_visits[v].pattern];
				auto const& call = m_calls[p.first + m_visits[v].call];
				if (m_visits[v].call + 1u == p.count || call.noBoarding) continue;
				for (uint32_t t = p.trips; t < p.trips + p.tripCount; ++t)
				{
					auto const& trip = m_trips[t];
					int64_t const after = trip.start + TimesOf(p, trip)[m_visits[v].call].leaves;
					for (int64_t day = today - 1; day <= today + 1; ++day)
						if (int64_t const time = (day + m_day) * 1440 + after; time >= from && time < from + 1440 && Runs(trip.service, day))
							found.push_back({ time, m_lines[p.line].by, {}, {}, {}, t, m_visits[v].call, int32_t(day), time, false, false, {} });
				}
			}
		auto const earlier = [&](Departure const& a, Departure const& b) { return a.at != b.at ? a.at < b.at : a.trip < b.trip; };
		if (found.size() > most) { std::partial_sort(found.begin(), found.begin() + std::ptrdiff_t(most), found.end(), earlier); found.resize(most); }
		else std::sort(found.begin(), found.end(), earlier);
		for (auto& d : found)
		{
			auto const& p = *(std::upper_bound(m_patterns.begin(), m_patterns.end(), d.trip, [](uint32_t t, Pattern const& q) { return t < q.trips; }) - 1);
			d.line = m_names[m_lines[p.line].name];
			d.toward = m_names[p.toward];
			d.platform = m_names[m_stops[m_calls[p.first + d.stop].stop].platform];
		}
		return found;
	}

	Leg Transit::Ride(Departure const& d) const
	{
		if (d.trip >= m_trips.size()) Damaged();
		auto const p = uint32_t(std::upper_bound(m_patterns.begin(), m_patterns.end(), d.trip, [](uint32_t t, Pattern const& q) { return t < q.trips; }) - m_patterns.begin() - 1);
		if (d.stop + 1 >= m_patterns[p].count) Damaged();
		return LegOf(p, m_trips[d.trip], (int64_t(d.day) + m_day) * 1440 + m_trips[d.trip].start, d.stop, m_patterns[p].count - 1);
	}

	Leg Transit::LegOf(uint32_t pattern, Trip const& trip, int64_t start, uint32_t first, uint32_t last) const
	{
		auto const& p = m_patterns[pattern];
		auto const& line = m_lines[p.line];
		Leg leg{ line.by, m_names[line.name], m_names[p.toward], m_names[line.agency], {}, {} };
		auto const* const times = TimesOf(p, trip);
		for (uint32_t i = first; i <= last; ++i)
		{
			auto const& call = m_calls[p.first + i];
			auto const& stop = m_stops[call.stop];
			leg.calls.push_back({ m_names[m_stations[stop.station].name], m_names[stop.platform], stop.at, start + times[i].arrives, start + times[i].leaves });
			leg.way.push_back(stop.at);
			if (i == last || !call.stretch) continue;
			Cursor c{ m_points, m_stretches[call.stretch - 1] };
			auto x = std::llround(stop.at.x * Steps), y = std::llround(stop.at.y * Steps);
			for (uint32_t n = c.Count(); n--;)
			{
				x += c.Signed();
				y += c.Signed();
				leg.way.push_back({ double(x) / Steps, double(y) / Steps });
			}
		}
		return leg;
	}

	// Rounds of rides (Delling, Pajor, Werneck: RAPTOR), for every minute at which it makes sense to leave, the latest first:
	// what a later start has reached stays, so an earlier one only looks at what it does better. Times are minutes from midnight
	// of the day that was asked for.
	struct Transit::Search
	{
		static constexpr int Rides = 6;
		struct Run { int start; uint32_t trip; };
		struct Label
		{
			int ride = Never, ready = Never;  // arrives by a ride; can board the next one
			uint32_t pattern{}, run{};        // of the ride
			uint16_t on{}, off{};             // its calls
			uint32_t walked{};                // ready after a ride to this stop
		};

		Transit const& t;
		std::vector<uint32_t> runsAt; // by pattern
		std::vector<Run> runs;
		std::vector<std::vector<Label>> labels; // by rides so far, then by stop
		std::vector<std::vector<Near>> walks;   // from a stop, once they are needed
		std::vector<Near> access, egress;
		std::vector<int> walkTo;                // by stop, to the destination; -1: too far
		std::array<int, Rides + 1> reached;
		int64_t midnight;

		Search(Transit const& transit, Point from, Point to, int64_t day) : t(transit), midnight((day + transit.m_day) * 1440)
		{
			runsAt.reserve(t.m_patterns.size() + 1);
			for (auto const& p : t.m_patterns)
			{
				runsAt.push_back(uint32_t(runs.size()));
				for (int64_t d = -1; d <= 1; ++d)
					for (uint32_t i = p.trips; i < p.trips + p.tripCount; ++i)
						if (t.Runs(t.m_trips[i].service, day + d)) runs.push_back({ int(d * 1440) + t.m_trips[i].start, i });
				std::stable_sort(runs.begin() + runsAt.back(), runs.end(), [](Run const& a, Run const& b) { return a.start < b.start; });
			}
			runsAt.push_back(uint32_t(runs.size()));
			for (double reach = 1000; reach <= 4000 && access.empty(); reach *= 2) access = t.Around(from, reach, 0);
			for (double reach = 1000; reach <= 4000 && egress.empty(); reach *= 2) egress = t.Around(to, reach, 0);
			walks.resize(t.m_stops.size());
			walkTo.assign(t.m_stops.size(), -1);
			for (auto const& e : egress) walkTo[e.stop] = e.minutes;
			Forget();
		}

		void Forget()
		{
			labels.assign(Rides + 1, std::vector<Label>(t.m_stops.size()));
			reached.fill(Never);
		}

		int Leaves(Pattern const& p, Run const& r, uint32_t call) const { return r.start + t.TimesOf(p, t.m_trips[r.trip])[call].leaves; }
		int Arrives(Pattern const& p, Run const& r, uint32_t call) const { return r.start + t.TimesOf(p, t.m_trips[r.trip])[call].arrives; }

		std::vector<Near> const& Walks(uint32_t stop)
		{
			auto& w = walks[stop];
			if (w.empty())
			{
				w = t.Around(t.m_stops[stop].at, 350, 2);
				for (auto& n : w) if (n.stop == stop) n.minutes = 1;
			}
			return w;
		}

		std::vector<int> Starts(int from, int to) const // minutes at which someone has to leave for some ride, the latest first
		{
			std::vector<int> starts;
			for (auto const& a : access)
				for (uint32_t v = t.m_visitsAt[a.stop]; v < t.m_visitsAt[a.stop + 1]; ++v)
				{
					auto const& visit = t.m_visits[v];
					auto const& p = t.m_patterns[visit.pattern];
					if (visit.call + 1u == p.count || t.m_calls[p.first + visit.call].noBoarding) continue;
					for (uint32_t r = runsAt[visit.pattern]; r < runsAt[visit.pattern + 1]; ++r)
						if (int const s = Leaves(p, runs[r], visit.call) - a.minutes; s >= from && s < to) starts.push_back(s);
				}
			std::sort(starts.begin(), starts.end(), std::greater<>());
			starts.erase(std::unique(starts.begin(), starts.end()), starts.end());
			return starts;
		}

		// All that is better than what a later start has reached. No later than the limit.
		void Leave(int start, int limit, std::vector<Connection>& found)
		{
			std::vector<uint32_t> marked;
			for (auto const& a : access)
				if (auto& l = labels[0][a.stop]; start + a.minutes < l.ready) { l.ready = start + a.minutes; marked.push_back(a.stop); }
			std::vector<std::pair<uint32_t, uint16_t>> queue; // patterns and the first call to look at
			std::array<uint32_t, Rides + 1> last;
			last.fill(~0u);
			for (int k = 1; k <= Rides && !marked.empty(); ++k)
			{
				queue.clear();
				for (auto const s : marked) for (uint32_t v = t.m_visitsAt[s]; v < t.m_visitsAt[s + 1]; ++v) queue.push_back({ t.m_visits[v].pattern, t.m_visits[v].call });
				std::sort(queue.begin(), queue.end());
				marked.clear();
				int const bound = std::min(limit + 1, *std::min_element(reached.begin(), reached.begin() + k + 1));
				for (size_t q = 0; q < queue.size(); ++q)
				{
					if (q && queue[q].first == queue[q - 1].first) continue;
					uint32_t const pattern = queue[q].first, first = runsAt[pattern], end = runsAt[pattern + 1];
					auto const& p = t.m_patterns[pattern];
					uint32_t run = end, on = 0;
					for (uint32_t i = queue[q].second; i < p.count; ++i)
					{
						auto const& call = t.m_calls[p.first + i];
						if (run != end)
						{
							int const at = Arrives(p, runs[run], i);
							if (at >= bound) run = end; // but an earlier one may be reached at a later stop
							else if (!call.noLeaving)
							{
								bool better = true;
								for (int j = 1; j <= k && better; ++j) better = at < labels[j][call.stop].ride;
								if (better)
								{
									auto& l = labels[k][call.stop];
									l.ride = at;
									l.pattern = pattern;
									l.run = run;
									l.on = uint16_t(on);
									l.off = uint16_t(i);
									marked.push_back(call.stop);
								}
							}
						}
						int const ready = labels[k - 1][call.stop].ready;
						if (call.noBoarding || ready >= bound || (run != end && ready > Leaves(p, runs[run], i))) continue;
						auto const r = uint32_t(std::partition_point(runs.begin() + first, runs.begin() + run, [&](Run const& x) { return Leaves(p, x, i) < ready; }) - runs.begin());
						if (r < run) { run = r; on = i; }
					}
				}
				std::sort(marked.begin(), marked.end());
				marked.erase(std::unique(marked.begin(), marked.end()), marked.end());
				for (auto const s : marked)
					if (walkTo[s] >= 0)
						if (int const at = labels[k][s].ride + walkTo[s]; at <= limit && at < *std::min_element(reached.begin(), reached.begin() + k + 1)) { reached[k] = at; last[k] = s; }
				std::vector<uint32_t> ready;
				for (auto const s : marked)
				{
					int const ride = labels[k][s].ride;
					for (auto const& n : Walks(s))
					{
						int const at = ride + n.minutes;
						bool better = at < bound;
						for (int j = 1; j <= k && better; ++j) better = at < labels[j][n.stop].ready;
						if (!better) continue;
						labels[k][n.stop].ready = at;
						labels[k][n.stop].walked = s;
						ready.push_back(n.stop);
					}
				}
				std::sort(ready.begin(), ready.end());
				ready.erase(std::unique(ready.begin(), ready.end()), ready.end());
				marked = std::move(ready);
			}
			int least = Never; // another change has to be worth it
			for (int k = 1; k <= Rides; ++k)
				if (last[k] != ~0u && (least == Never || reached[k] + 2 < least)) { found.push_back(Trace(k, last[k])); least = reached[k]; }
		}

		// From the destination back to the start; the walks at both ends have only one end yet.
		Connection Trace(int k, uint32_t stop) const
		{
			Connection c;
			for (;; --k)
			{
				auto const& l = labels[k][stop];
				auto const& p = t.m_patterns[l.pattern];
				auto const& r = runs[l.run];
				c.legs.insert(c.legs.begin(), t.LegOf(l.pattern, t.m_trips[r.trip], midnight + r.start, l.on, l.off));
				stop = t.m_calls[p.first + l.on].stop;
				if (k == 1) return c;
				auto const from = labels[k - 1][stop].walked;
				if (from != stop)
				{
					auto const& a = t.m_stops[from];
					auto const& b = c.legs.front().calls.front();
					int64_t const arrives = midnight + labels[k - 1][stop].ready;
					Leg walk{ Vehicle::Walk, {}, {}, {}, {}, { a.at, b.at } };
					walk.calls = { { t.m_names[t.m_stations[a.station].name], t.m_names[a.platform], a.at, midnight + labels[k - 1][from].ride, midnight + labels[k - 1][from].ride }, { b.stop, b.platform, b.at, arrives, arrives } };
					c.legs.insert(c.legs.begin(), std::move(walk));
				}
				stop = from;
			}
		}
	};

	std::vector<Connection> Transit::Connect(Point from, Point to, int64_t when, bool arrive, size_t most, std::function<bool()> const& stop) const
	{
		std::vector<Connection> all;
		if (!Knows(when)) return all;
		int64_t const day = when / 1440 - m_day;
		int const at = int(when % 1440);
		Search search(*this, from, to, day);
		if (search.access.empty() || search.egress.empty()) return all;
		int const onFoot = int(WalkMinutes(Meters(from, to)));

		auto const better = [](Connection const& a, Connection const& b) { return a.Leaves() >= b.Leaves() && a.Arrives() <= b.Arrives() && a.Changes() <= b.Changes(); };
		for (int length = 60, begin = at; std::abs(begin - at) < 1440 && all.size() < most; length = std::min(length * 2, 480))
		{
			int const end = arrive ? begin : begin + length;
			std::vector<Connection> found;
			if (!arrive) search.Forget(); // later starts first, so each stretch of time begins anew
			for (auto const s : search.Starts(arrive ? begin - length : begin, end))
			{
				if (stop && stop()) return {};
				search.Leave(s, std::min(arrive ? at : Never, s + onFoot), found);
			}
			for (auto& c : found)
			{
				// The walks at both ends: as late as possible, and straight until someone knows the streets.
				auto const walk = [](Point a, Point b, int64_t leaves, int64_t arrives) { return Leg{ Vehicle::Walk, {}, {}, {}, { { {}, {}, a, leaves, leaves }, { {}, {}, b, arrives, arrives } }, { a, b } }; };
				auto const first = c.legs.front().calls.front(), last = c.legs.back().calls.back();
				if (auto const m = WalkMinutes(Meters(from, first.at))) { c.legs.insert(c.legs.begin(), walk(from, first.at, first.leaves - m, first.leaves)); c.legs.front().calls.back().stop = first.stop; }
				if (auto const m = WalkMinutes(Meters(last.at, to))) { c.legs.push_back(walk(last.at, to, last.arrives, last.arrives + m)); c.legs.back().calls.front().stop = last.stop; }
				if (std::any_of(all.begin(), all.end(), [&](auto const& a) { return better(a, c); })) continue;
				std::erase_if(all, [&](auto const& a) { return better(c, a); });
				all.push_back(std::move(c));
			}
			begin += arrive ? -length : length;
		}
		// Those that arrive first, or for an arrival those that leave last.
		auto const leaves = [](auto const& a, auto const& b) { return a.Leaves() != b.Leaves() ? a.Leaves() < b.Leaves() : a.Arrives() < b.Arrives(); };
		std::stable_sort(all.begin(), all.end(), [&](auto const& a, auto const& b) { return arrive ? leaves(b, a) : a.Arrives() != b.Arrives() ? a.Arrives() < b.Arrives() : leaves(b, a); });
		if (all.size() > most) all.resize(most);
		std::stable_sort(all.begin(), all.end(), leaves);
		return all;
	}
}
