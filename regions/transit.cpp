// Makes a timetable as core/Transit.h describes it from a public one (GTFS, its files unpacked into a folder), for the area of
// some regions, and then reads it back with the app's own code:
//   transit gtfs-folder "Sachsen" "whose data" first-day output-file guide... [stop:51.04,13.73:Hauptbahnhof] [way:51.04,13.73:51.16,14.99:08:00]
// The first day is a number since 1970. A trip is in it when two of its stops are in the area, and then with all its stops.
#include "../src/Cartograph.Maps/core/Guide.h"
#include "../src/Cartograph.Maps/core/Transit.h"
#include <zlib.h>
#include <chrono>
#include <cstring>
#include <fstream>
#include <iostream>
#include <map>
#include <set>
#include <unordered_map>

using namespace carto;
using Bytes = std::vector<uint8_t>;
using std::string;

static void Num(Bytes& b, uint64_t v) { while (v > 127) { b.push_back(uint8_t(v) | 128); v >>= 7; } b.push_back(uint8_t(v)); }
static void Signed(Bytes& b, int64_t v) { Num(b, uint64_t(v) << 1 ^ uint64_t(v >> 63)); }
static void Put(Bytes& b, std::string_view s) { Num(b, s.size()); b.insert(b.end(), s.begin(), s.end()); }

static Bytes Zip(Bytes const& data)
{
	z_stream z{};
	if (deflateInit2(&z, 9, Z_DEFLATED, 31, 9, Z_DEFAULT_STRATEGY) != Z_OK) throw std::runtime_error("zlib");
	Bytes out(deflateBound(&z, uLong(data.size())) + 32);
	z.next_in = const_cast<Bytef*>(data.data());
	z.avail_in = uInt(data.size());
	z.next_out = out.data();
	z.avail_out = uInt(out.size());
	if (deflate(&z, Z_FINISH) != Z_STREAM_END) throw std::runtime_error("zlib");
	out.resize(z.total_out);
	deflateEnd(&z);
	return out;
}

// One file of the timetable, row by row; a column that is missing is empty.
struct Table
{
	Table(string const& path, std::initializer_list<char const*> columns, bool needed = true) : file(path, std::ios::binary)
	{
		if (!file) { if (needed) throw std::runtime_error("no " + path); return; }
		Next();
		if (!fields.empty() && fields[0].starts_with("\xEF\xBB\xBF")) fields[0].erase(0, 3);
		for (auto const c : columns) at.push_back(size_t(std::find(fields.begin(), fields.end(), c) - fields.begin()));
	}
	bool Next()
	{
		if (!file || !std::getline(file, line)) return false;
		fields.clear();
		fields.emplace_back();
		bool quoted = false;
		for (size_t i = 0;; ++i)
		{
			if (i == line.size())
			{
				string more;
				if (!quoted || !std::getline(file, more)) break;
				line += '\n' + more;
			}
			char const c = line[i];
			if (c == '"') { if (quoted && i + 1 < line.size() && line[i + 1] == '"') { fields.back() += '"'; ++i; } else quoted = !quoted; }
			else if (c == ',' && !quoted) fields.emplace_back();
			else if (c != '\r') fields.back() += c;
		}
		return true;
	}
	string const& operator[](size_t column) const { static string const none; return at[column] < fields.size() ? fields[at[column]] : none; }

	std::ifstream file;
	string line;
	std::vector<string> fields;
	std::vector<size_t> at;
};

static int ToInt(string const& s, int otherwise = 0) { return s.empty() ? otherwise : std::atoi(s.c_str()); }
static int Minutes(string const& s) { int h = 0, m = 0; return std::sscanf(s.c_str(), "%d:%d", &h, &m) == 2 ? h * 60 + m : -1; }
static int64_t DayOf(string const& s) // "20270102"
{
	int const v = ToInt(s);
	return std::chrono::sys_days(std::chrono::year(v / 10000) / (v / 100 % 100) / (v % 100)).time_since_epoch().count();
}

static Vehicle VehicleOf(int type, string const& name)
{
	if (type == 0 || type / 100 == 9) return Vehicle::Tram;
	if (type == 1 || type / 100 == 4 || type / 100 == 5 || type / 100 == 6) return Vehicle::Subway;
	if (type == 109 || (type == 2 && name.size() > 1 && name[0] == 'S' && (name[1] == ' ' || (name[1] >= '0' && name[1] <= '9')))) return Vehicle::Suburban;
	if (type == 2 || type / 100 == 1) return Vehicle::Train;
	if (type == 4 || type / 100 == 10 || type / 100 == 12) return Vehicle::Ferry;
	if (type == 5 || type == 6 || type == 7 || type / 100 == 13 || type / 100 == 14) return Vehicle::Cable;
	return Vehicle::Bus;
}

static uint64_t Spread(uint64_t v)
{
	v = (v | v << 16) & 0x0000ffff0000ffff; v = (v | v << 8) & 0x00ff00ff00ff00ff; v = (v | v << 4) & 0x0f0f0f0f0f0f0f0f;
	v = (v | v << 2) & 0x3333333333333333; return (v | v << 1) & 0x5555555555555555;
}

static void Simplify(std::vector<Point> const& in, size_t a, size_t b, double tolerance, std::vector<Point>& out)
{
	double most = 0;
	size_t at = a;
	double const dx = in[b].x - in[a].x, dy = in[b].y - in[a].y, l = std::hypot(dx, dy);
	for (size_t i = a + 1; i < b; ++i)
	{
		double const d = l > 0 ? std::abs((in[i].x - in[a].x) * dy - (in[i].y - in[a].y) * dx) / l : std::hypot(in[i].x - in[a].x, in[i].y - in[a].y);
		if (d > most) { most = d; at = i; }
	}
	if (most > tolerance) { Simplify(in, a, at, tolerance, out); Simplify(in, at, b, tolerance, out); }
	else out.push_back(in[b]);
}

// The points of a shape that are closest to the stops, one after the other, so that all of them together are nearest.
static std::vector<size_t> Match(std::vector<Point> const& shape, std::vector<Point> const& stops)
{
	size_t const n = stops.size(), m = shape.size();
	std::vector<double> cost(m, 0), next(m);
	std::vector<std::vector<uint32_t>> from(n, std::vector<uint32_t>(m));
	for (size_t i = 0; i < n; ++i)
	{
		double least = 1e9;
		uint32_t at = 0;
		for (size_t j = 0; j < m; ++j)
		{
			if (cost[j] < least) { least = cost[j]; at = uint32_t(j); }
			double const dx = shape[j].x - stops[i].x, dy = shape[j].y - stops[i].y;
			next[j] = (i ? least : 0) + (dx * dx + dy * dy) * 1e12;
			from[i][j] = at;
		}
		cost.swap(next);
	}
	std::vector<size_t> at(n);
	size_t j = size_t(std::min_element(cost.begin(), cost.end()) - cost.begin());
	for (size_t i = n; i--;) { at[i] = j; j = from[i][j]; }
	return at;
}

static std::vector<string> Split(string const& s, char by)
{
	std::vector<string> parts(1);
	for (char const c : s) if (c == by) parts.emplace_back(); else parts.back() += c;
	return parts;
}
static string Tidy(string const& s) { string out; for (char const c : s) if (c != ' ' || (!out.empty() && out.back() != ' ')) out += c; while (!out.empty() && out.back() == ' ') out.pop_back(); return out; }
static Point ToPoint(string const& s) { auto const p = Split(s, ','); return FromLatLon(std::stod(p.at(0)), std::stod(p.at(1))); }
static Bytes ReadAll(string const& path) { std::ifstream f(path, std::ios::binary); if (!f) throw std::runtime_error("no " + path); return Bytes{ std::istreambuf_iterator<char>(f), {} }; }

static Bytes Make(string const& folder, string const& name, string const& source, int64_t firstDay, std::vector<Outline> const& areas)
{
	auto const inside = [&](Point p) {
		for (auto const& area : areas) for (auto const& polygon : area)
		{
			bool in = false;
			for (auto const& r : polygon) for (size_t i = 0, j = r.size() - 1; i < r.size(); j = i++)
				if ((r[i].y > p.y) != (r[j].y > p.y) && p.x < r[i].x + (r[j].x - r[i].x) * (p.y - r[i].y) / (r[j].y - r[i].y)) in = !in;
			if (in) return true;
		}
		return false;
	};
	double left = 1, right = 0, top = 1, bottom = 0;
	for (auto const& a : areas) for (auto const& poly : a) for (auto const& r : poly) for (auto p : r) { left = std::min(left, p.x); right = std::max(right, p.x); top = std::min(top, p.y); bottom = std::max(bottom, p.y); }

	// Around Dresden and Bautzen (VVO) the last part of a stop's id is the number that departures there have: where the source
	// has both, they are the same for 96 of 100. Elsewhere it is just a count.
	auto const numberIn = [](string const& id) -> string {
		for (auto const district : { "de:14612:", "de:14625:", "de:14626:", "de:14627:", "de:14628:" }) if (id.starts_with(district))
		{
			auto const last = id.substr(id.rfind(':') + 1);
			if (std::count(id.begin(), id.end(), ':') == 4 && !last.empty() && last.size() <= 2 && last.find_first_not_of("0123456789") == last.npos && std::stoi(last) > 0 && std::stoi(last) < 90) return std::to_string(std::stoi(last));
		}
		return {};
	};
	struct Stop { Point at; string name, platform, parent, guess; bool in; };
	std::vector<Stop> stops;
	std::unordered_map<string, uint32_t> stopIds;
	for (Table t(folder + "/stops.txt", { "stop_id", "stop_name", "stop_lat", "stop_lon", "parent_station", "platform_code" }); t.Next();)
	{
		Point const p = t[2].empty() ? Point{} : FromLatLon(std::atof(t[2].c_str()), std::atof(t[3].c_str()));
		stopIds.emplace(t[0], uint32_t(stops.size()));
		stops.push_back({ p, t[1], PlatformOf(t[5]), t[4], t[5].empty() ? numberIn(t[0]) : string(), p.x > left && p.x < right && p.y > top && p.y < bottom && inside(p) });
	}
	std::unordered_map<string, string> agencies;
	for (Table t(folder + "/agency.txt", { "agency_id", "agency_name" }); t.Next();) agencies.emplace(t[0], t[1]);
	struct Line { string name, agency; Vehicle by; uint32_t color; auto operator<=>(Line const&) const = default; };
	std::unordered_map<string, Line> lines;
	for (Table t(folder + "/routes.txt", { "route_id", "agency_id", "route_short_name", "route_long_name", "route_type", "route_color" }); t.Next();)
	{
		string n = t[2].empty() ? t[3] : t[2];
		// Of its long-distance trains the data has only the numbers of the lines.
		if (agencies[t[1]] == "DB Fernverkehr AG" && !n.empty() && n.find_first_not_of("0123456789") == n.npos) n = (t[4] == "101" ? "ICE " : "IC ") + n;
		uint32_t const color = t[5].size() == 6 ? uint32_t(std::stoul(t[5], nullptr, 16)) + 1 : 0;
		lines.emplace(t[0], Line{ n, agencies[t[1]], VehicleOf(ToInt(t[4], 3), n), color == 0x1000000 ? 0 : color }); // white is the format's default
	}
	std::unordered_map<string, uint64_t> services;
	int64_t lastDay = firstDay;
	for (Table t(folder + "/calendar.txt", { "service_id", "start_date", "end_date", "monday", "tuesday", "wednesday", "thursday", "friday", "saturday", "sunday" }, false); t.Next();)
	{
		int64_t const from = DayOf(t[1]), to = DayOf(t[2]);
		for (int64_t d = std::max(from, firstDay); d <= to && d < firstDay + 63; ++d)
			if (t[size_t(3 + (d + 3) % 7)] == "1") { services[t[0]] |= 1ull << (d - firstDay); lastDay = std::max(lastDay, d); } // 1970 began on a Thursday
	}
	for (Table t(folder + "/calendar_dates.txt", { "service_id", "date", "exception_type" }, false); t.Next();)
		if (int64_t const d = DayOf(t[1]); d >= firstDay && d < firstDay + 63)
		{
			if (t[2] == "1") { services[t[0]] |= 1ull << (d - firstDay); lastDay = std::max(lastDay, d); }
			else services[t[0]] &= ~(1ull << (d - firstDay));
		}
	struct Trip { Line const* line; uint64_t days; string toward, shape; };
	std::unordered_map<string, Trip> trips;
	size_t idle = 0;
	for (Table t(folder + "/trips.txt", { "trip_id", "route_id", "service_id", "trip_headsign", "shape_id" }); t.Next();)
	{
		auto const s = services.find(t[2]);
		if (s == services.end() || !s->second) { ++idle; continue; }
		trips.emplace(t[0], Trip{ &lines.at(t[1]), s->second, Tidy(t[3]), t[4] });
	}
	printf("%zu stops, %zu lines, %zu trips, %zu without a day; %lld days\n", stops.size(), lines.size(), trips.size(), idle, static_cast<long long>(lastDay - firstDay + 1));

	// Trips with the same line, goal and stops are a pattern.
	struct Key { Line const* line; string toward; std::vector<uint32_t> calls; auto operator<=>(Key const&) const = default; }; // stop << 2 | no leaving << 1 | no boarding
	struct Run { int start; std::vector<std::pair<int, int>> times; uint64_t days; };
	struct Group { std::vector<Run> runs; string shape; };
	std::map<Key, Group> groups;
	std::set<string> done;
	size_t apart = 0, kept = 0;
	std::set<Line> sameLines; // the same line comes with many ids
	std::unordered_map<Line const*, Line const*> lineOf;
	for (auto const& [id, l] : lines) lineOf[&l] = &*sameLines.insert(l).first;
	struct Call { int order, arrives, leaves; uint32_t stop, bits; };
	std::vector<Call> calls;
	string now;
	auto const finish = [&] {
		auto const t = trips.find(now);
		if (t == trips.end() || calls.size() < 2) return;
		if (std::count_if(calls.begin(), calls.end(), [&](auto const& c) { return stops[c.stop].in; }) < 2) return;
		if (!done.insert(now).second) { ++apart; return; }
		std::stable_sort(calls.begin(), calls.end(), [](auto const& a, auto const& b) { return a.order < b.order; });
		Key key{ lineOf.at(t->second.line), t->second.toward, {} };
		Run run{ calls[0].leaves, {}, t->second.days };
		if (key.toward.empty()) key.toward = stops[calls.back().stop].name;
		if (run.start < 0) return;
		int last = run.start;
		for (auto const& c : calls)
		{
			key.calls.push_back(c.stop << 2 | c.bits);
			int const arrives = &c == &calls[0] ? last : std::max(last, c.arrives), leaves = std::max(arrives, c.leaves);
			run.times.push_back({ arrives - run.start, leaves - run.start });
			last = leaves;
		}
		auto& g = groups[std::move(key)];
		if (g.shape.empty()) g.shape = t->second.shape;
		g.runs.push_back(std::move(run));
		++kept;
	};
	for (Table t(folder + "/stop_times.txt", { "trip_id", "arrival_time", "departure_time", "stop_id", "stop_sequence", "pickup_type", "drop_off_type" }); t.Next();)
	{
		if (t[0] != now) { finish(); now = t[0]; calls.clear(); }
		auto const s = stopIds.find(t[3]);
		if (s != stopIds.end()) calls.push_back({ ToInt(t[4]), Minutes(t[1]), Minutes(t[2]), s->second, (t[5] == "1" ? 1u : 0u) | (t[6] == "1" ? 2u : 0u) });
	}
	finish();
	if (apart) printf("%zu trips whose rows are not together\n", apart);

	// Shapes of the patterns that are left.
	std::unordered_map<string, std::vector<std::pair<int, Point>>> shapes;
	for (auto const& [k, g] : groups) if (!g.shape.empty()) shapes[g.shape];
	for (Table t(folder + "/shapes.txt", { "shape_id", "shape_pt_lat", "shape_pt_lon", "shape_pt_sequence" }, false); t.Next();)
		if (auto const s = shapes.find(t[0]); s != shapes.end()) s->second.push_back({ ToInt(t[3]), FromLatLon(std::atof(t[1].c_str()), std::atof(t[2].c_str())) });
	for (auto& [id, s] : shapes) std::stable_sort(s.begin(), s.end(), [](auto const& a, auto const& b) { return a.first < b.first; });

	// Stations: stops with the same name that are close.
	struct Station { string name; Point at; std::vector<uint32_t> stops; };
	std::vector<Station> stations;
	{
		std::set<uint32_t> used;
		for (auto const& [k, g] : groups) for (auto const c : k.calls) used.insert(c >> 2);
		std::unordered_map<string, std::vector<size_t>> named;
		for (auto const s : used)
		{
			auto const parent = stopIds.find(stops[s].parent);
			auto const& top = parent == stopIds.end() || stops[parent->second].name.empty() ? stops[s] : stops[parent->second];
			string folded;
			Fold(top.name, folded);
			std::erase(folded, ',');
			auto& list = named[folded];
			auto const it = std::find_if(list.begin(), list.end(), [&](size_t i) { return Meters(stations[i].at, stops[s].at) < 500; });
			if (it != list.end()) { stations[*it].stops.push_back(s); continue; }
			list.push_back(stations.size());
			stations.push_back({ top.name, stops[s].at, { s } });
		}
		for (auto const& s : stations) for (auto const i : s.stops)
			if (auto const& guess = stops[i].guess; !guess.empty() && std::none_of(s.stops.begin(), s.stops.end(), [&](uint32_t o) { return stops[o].platform == guess; })) stops[i].platform = guess;
		auto const curve = [](Point p) { return Spread(uint64_t(p.x * Transit::Steps)) | Spread(uint64_t(p.y * Transit::Steps)) << 1; };
		std::sort(stations.begin(), stations.end(), [&](auto const& a, auto const& b) { return curve(a.at) < curve(b.at); });
	}

	std::map<string, uint32_t> names{ { "", 0 } };
	for (auto const& s : stations) { names[s.name]; for (auto const i : s.stops) names[stops[i].platform]; }
	std::map<Line const*, uint32_t> lineIds;
	std::map<uint64_t, uint32_t> dayIds;
	for (auto const& [k, g] : groups)
	{
		names[k.toward]; names[k.line->name]; names[k.line->agency];
		lineIds.emplace(k.line, uint32_t(lineIds.size()));
		for (auto const& r : g.runs) dayIds.emplace(r.days, uint32_t(dayIds.size()));
	}
	if (dayIds.size() > 0xFFFF) throw std::runtime_error("too many services");

	Bytes b;
	Put(b, name);
	Put(b, source);
	Num(b, names.size());
	uint32_t id = 0;
	for (auto& [n, i] : names) { i = id++; Put(b, n); }
	Num(b, stations.size());
	std::unordered_map<uint32_t, uint32_t> newStop;
	std::vector<std::pair<int64_t, int64_t>> steps;
	int64_t x = 0, y = 0;
	for (auto const& s : stations)
	{
		int64_t const sx = std::llround(s.at.x * Transit::Steps), sy = std::llround(s.at.y * Transit::Steps);
		Num(b, names[s.name]); Signed(b, sx - x); Signed(b, sy - y);
		x = sx; y = sy;
		Num(b, s.stops.size());
		for (auto const i : s.stops)
		{
			newStop[i] = uint32_t(steps.size());
			steps.push_back({ std::llround(stops[i].at.x * Transit::Steps), std::llround(stops[i].at.y * Transit::Steps) });
			Signed(b, steps.back().first - x); Signed(b, steps.back().second - y);
			Num(b, names[stops[i].platform]);
		}
	}
	size_t const upToStops = b.size();
	Num(b, lineIds.size());
	std::vector<Line const*> byId(lineIds.size());
	for (auto const& [l, i] : lineIds) byId[i] = l;
	for (auto const l : byId) { Num(b, names[l->name]); Num(b, uint64_t(l->by)); Num(b, l->color); Num(b, names[l->agency]); }
	std::vector<uint64_t> byDay(dayIds.size());
	for (auto const& [d, i] : dayIds) byDay[i] = d;
	Num(b, byDay.size());
	for (auto const d : byDay) Num(b, d);

	// The ways between two stops, each once.
	std::map<std::pair<uint32_t, uint32_t>, std::vector<Point>> stretches;
	size_t straight = 0;
	for (auto const& [k, g] : groups)
	{
		auto const s = shapes.find(g.shape);
		if (s == shapes.end() || s->second.size() < 2) { straight += k.calls.size() - 1; continue; }
		std::vector<Point> shape, at;
		for (auto const& [n, p] : s->second)
		{
			// Long straight pieces get points in between, so that a stop there finds one.
			if (!shape.empty()) for (int i = 1, parts = int(Meters(shape.back(), p) / 40); i < parts; ++i) { auto const a = shape.back(); double const f = 1.0 / (parts - i + 1); shape.push_back({ a.x + (p.x - a.x) * f, a.y + (p.y - a.y) * f }); }
			shape.push_back(p);
		}
		for (auto const c : k.calls) at.push_back(stops[c >> 2].at);
		auto const match = Match(shape, at);
		for (size_t i = 0; i + 1 < at.size(); ++i)
		{
			std::pair const key{ newStop.at(k.calls[i] >> 2), newStop.at(k.calls[i + 1] >> 2) };
			if (key.first == key.second || stretches.contains(key)) continue;
			std::vector<Point> const part(shape.begin() + std::ptrdiff_t(match[i]), shape.begin() + std::ptrdiff_t(match[i + 1]) + 1);
			double length = 0;
			for (size_t j = 1; j < part.size(); ++j) length += Meters(part[j - 1], part[j]);
			if (part.size() < 2 || Meters(part.front(), at[i]) > 250 || Meters(part.back(), at[i + 1]) > 250 || length > 5 * Meters(at[i], at[i + 1]) + 1000) { ++straight; continue; }
			std::vector<Point> out{ part.front() };
			Simplify(part, 0, part.size() - 1, 4 * std::cosh(Pi * (1 - 2 * part[0].y)) / 40'075'017, out);
			stretches[key] = std::move(out);
		}
	}
	std::map<std::pair<uint32_t, uint32_t>, uint32_t> stretchIds;
	size_t const upToLines = b.size();
	Num(b, stretches.size());
	for (auto const& [key, points] : stretches)
	{
		stretchIds.emplace(key, uint32_t(stretchIds.size()));
		auto [px, py] = steps[key.first];
		Num(b, points.size());
		for (auto const& p : points)
		{
			int64_t const qx = std::llround(p.x * Transit::Steps), qy = std::llround(p.y * Transit::Steps);
			Signed(b, qx - px); Signed(b, qy - py);
			px = qx; py = qy;
		}
	}
	size_t const upToStretches = b.size();

	// A trip that overtakes another starts a pattern of its own.
	Bytes patterns;
	size_t count = 0;
	for (auto& [k, g] : groups)
	{
		std::stable_sort(g.runs.begin(), g.runs.end(), [](auto const& a, auto const& b) { return a.start < b.start; });
		std::vector<std::vector<Run const*>> parts;
		for (auto const& r : g.runs)
		{
			auto const behind = [&](std::vector<Run const*> const& part) {
				auto const& q = *part.back();
				for (size_t i = 0; i < r.times.size(); ++i) if (r.start + r.times[i].first < q.start + q.times[i].first || r.start + r.times[i].second < q.start + q.times[i].second) return false;
				return true;
			};
			auto const it = std::find_if(parts.begin(), parts.end(), behind);
			if (it == parts.end()) parts.push_back({ &r }); else it->push_back(&r);
		}
		for (auto const& part : parts)
		{
			++count;
			Num(patterns, lineIds.at(k.line)); Num(patterns, names[k.toward]); Num(patterns, k.calls.size());
			for (size_t i = 0; i < k.calls.size(); ++i)
			{
				uint32_t const at = newStop.at(k.calls[i] >> 2);
				Num(patterns, uint64_t(at) << 2 | (k.calls[i] & 3));
				if (i + 1 == k.calls.size()) break;
				auto const s = stretchIds.find({ at, newStop.at(k.calls[i + 1] >> 2) });
				Num(patterns, s == stretchIds.end() ? 0 : s->second + 1);
			}
			std::map<std::vector<std::pair<int, int>>, uint32_t> profiles;
			for (auto const r : part) profiles.emplace(r->times, 0);
			Num(patterns, profiles.size());
			uint32_t n = 0;
			for (auto& [times, i] : profiles)
			{
				i = n++;
				int last = 0;
				for (auto const& [arrives, leaves] : times) { Num(patterns, uint64_t(arrives - last)); Num(patterns, uint64_t(leaves - arrives)); last = leaves; }
			}
			Num(patterns, part.size());
			int last = 0;
			for (auto const r : part) { Num(patterns, uint64_t(r->start - last)); Num(patterns, profiles.at(r->times)); Num(patterns, dayIds.at(r->days)); last = r->start; }
		}
	}
	Num(b, count);
	b.insert(b.end(), patterns.begin(), patterns.end());

	auto const z = Zip(b);
	printf("%s: %zu stations, %zu stops, %zu lines, %zu services, %zu patterns, %zu trips, %zu stretches, %zu straight; %.1f MB (stops %.1f, ways %.1f, trips %.1f), packed %.1f MB\n", name.c_str(), stations.size(), steps.size(),
		lineIds.size(), byDay.size(), count, kept, stretches.size(), straight, double(b.size()) / 1e6, double(upToStops) / 1e6, double(upToStretches - upToLines) / 1e6, double(patterns.size()) / 1e6, double(z.size()) / 1e6);
	TransitHead const head{ TransitHead::Mark, uint32_t(firstDay), uint32_t(lastDay - firstDay + 1), uint32_t(z.size()) };
	Bytes file(sizeof head);
	std::memcpy(file.data(), &head, sizeof head);
	file.insert(file.end(), z.begin(), z.end());
	return file;
}

static string Clock(int64_t minute) { char s[16]; snprintf(s, sizeof s, "%02d:%02d", int(minute / 60 % 24), int(minute % 60)); return s; }

static void Try(Transit const& t, string const& what)
{
	auto const part = Split(what, ':');
	auto const start = std::chrono::steady_clock::now();
	auto const took = [&] { return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count(); };
	int64_t const day = int64_t(t.FirstDay() + 3) * 1440;
	static char const* const by[]{ "walk", "train", "S", "U", "tram", "bus", "ferry", "cable" };
	if (part[0] == "stop")
	{
		printf("%s:", what.c_str());
		std::vector<carto::Departure> all;
		for (auto const s : t.StationsAt(ToPoint(part.at(1)), part.at(2)))
		{
			printf(" %s (on the map: %s, %s);", t.NameOf(s).c_str(), t.ShortName(s).c_str(), string(t.KindOf(s)).c_str());
			for (auto& d : t.Departures(s, day + 8 * 60, 8)) all.push_back(std::move(d));
		}
		printf("\n");
		double const ms = took();
		for (auto const& d : all) printf("  %s %s %s to %s, platform '%s', %zu stops\n", Clock(d.at).c_str(), by[int(d.by)], d.line.c_str(), d.toward.c_str(), d.platform.c_str(), t.Ride(d).calls.size());
		printf("  %.1f ms\n", ms);
		return;
	}
	auto const all = t.Connect(ToPoint(part.at(1)), ToPoint(part.at(2)), day + std::stoi(part.at(3)) * 60 + std::stoi(part.at(4)), part.size() > 5, 5);
	printf("%s: %zu, %.0f ms\n", what.c_str(), all.size(), took());
	for (auto const& c : all)
	{
		printf("  %s to %s, %zu changes:", Clock(c.Leaves()).c_str(), Clock(c.Arrives()).c_str(), c.Changes());
		for (auto const& l : c.legs)
			if (l.by == Vehicle::Walk) printf(" | walk %d", int(l.Arrives() - l.Leaves()));
			else printf(" | %s %s %s %s to %s %s, %zu points", by[int(l.by)], l.line.c_str(), Clock(l.Leaves()).c_str(), l.calls.front().stop.c_str(), l.calls.back().stop.c_str(), Clock(l.Arrives()).c_str(), l.way.size());
		printf("\n");
	}
}

int main(int argc, char** argv)
try
{
	if (argc < 7) throw std::runtime_error("transit gtfs-folder name source first-day output-file guide... [stop:...] [way:...]");
	std::vector<Outline> areas;
	std::vector<string> tries;
	for (int i = 6; i < argc; ++i)
	{
		string const a = argv[i];
		if (a.starts_with("stop:") || a.starts_with("way:")) { tries.push_back(a); continue; }
		auto const data = ReadAll(a);
		areas.push_back(Guide([&](uint64_t at, uint32_t size) { if (at + size > data.size()) throw std::runtime_error("short file"); return Bytes(data.begin() + std::ptrdiff_t(at), data.begin() + std::ptrdiff_t(at + size)); }).Shape());
	}
	auto const file = Make(argv[1], argv[2], argv[3], std::stoll(argv[4]), areas);
	std::ofstream(argv[5], std::ios::binary).write(reinterpret_cast<char const*>(file.data()), std::streamsize(file.size()));
	auto const start = std::chrono::steady_clock::now();
	Transit const t(ReadAll(argv[5]));
	printf("read back in %.0f ms\n", std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count());
	printf("cities:");
	for (auto const& c : t.Cities()) printf(" %s", c.c_str());
	printf("\n");
	for (auto const& a : tries) Try(t, a);
}
catch (std::exception const& e) { std::cerr << e.what() << "\n"; return 1; }
