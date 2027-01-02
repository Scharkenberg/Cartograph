// The part of guide.cpp that makes the roads of a region; core/Roads.h says how they are stored.
#pragma once
#include "../src/Cartograph.Maps/core/Roads.h"
#include <osmium/osm/node.hpp>
#include <osmium/osm/relation.hpp>
#include <osmium/osm/way.hpp>
#include <map>
#include <unordered_map>
#include <unordered_set>
#include "terrain.h"

struct Network
{
	struct Spot { int64_t id; Step at; };
	struct Line { int64_t id; Roads::Profile profile; uint32_t name; std::vector<Spot> spots; bool lifted{}; double incline{}; }; // lifted: a bridge or a tunnel; incline: in percent, as tagged
	// from and to: junctions; way, first and last: the line that it was cut from, and where; up, down, more: see Roads::Slope
	struct Edge { uint32_t from, to, line; double meters; std::vector<Step> between; uint32_t way{}, first{}, last{}; Roads::Slope slope{}; };
	struct Junction { int64_t id; Step at; };
	struct Ban { int64_t from, via, to; bool only; };

	std::vector<Line> lines;
	std::unordered_set<int64_t> lights, closed;
	std::vector<Ban> bans;
	std::vector<string> names{ "" };
	std::unordered_map<string, uint32_t> nameIndex{ { "", 0 } };
	std::vector<Junction> junctions;
	std::vector<Edge> edges;
	std::vector<double> heights; // of the junctions; empty: not known

	static bool Is(char const* v, std::initializer_list<char const*> any) { return v && std::any_of(any.begin(), any.end(), [&](char const* a) { return !std::strcmp(v, a); }); }

	// The first of these tags that says something, else `otherwise`. 2: on foot only.
	static int May(osmium::TagList const& t, std::initializer_list<char const*> keys, int otherwise)
	{
		for (auto const k : keys)
		{
			auto const v = t[k];
			if (Is(v, { "yes", "designated", "permissive", "destination", "delivery", "customers", "official" })) return 1;
			if (Is(v, { "dismount" })) return 2;
			if (Is(v, { "no", "private", "agricultural", "forestry", "military", "use_sidepath", "emergency", "permit", "psv", "residents", "employees" })) return 0;
		}
		return otherwise;
	}

	void node(osmium::Node const& n)
	{
		auto const& t = n.tags();
		if (Is(t["highway"], { "traffic_signals" })) lights.insert(n.id());
		if (auto const b = t["barrier"]; Is(b, { "bollard", "block", "chain", "jersey_barrier", "log", "gate", "lift_gate", "swing_gate", "cycle_barrier", "motorcycle_barrier", "planter" }))
			if (!May(t, { "motorcar", "motor_vehicle", "vehicle", "access" }, Is(b, { "gate", "lift_gate", "swing_gate" }))) closed.insert(n.id());
	}

	void way(osmium::Way const& w)
	{
		static std::map<string, std::pair<RoadKind, int>> const kinds{
			{ "motorway", { RoadKind::Motorway, 120 } }, { "trunk", { RoadKind::Trunk, 95 } }, { "primary", { RoadKind::Primary, 70 } }, { "secondary", { RoadKind::Secondary, 65 } }, { "tertiary", { RoadKind::Tertiary, 55 } },
			{ "motorway_link", { RoadKind::Link, 65 } }, { "trunk_link", { RoadKind::Link, 55 } }, { "primary_link", { RoadKind::Link, 45 } }, { "secondary_link", { RoadKind::Link, 40 } }, { "tertiary_link", { RoadKind::Link, 35 } },
			{ "unclassified", { RoadKind::Minor, 45 } }, { "road", { RoadKind::Minor, 35 } }, { "residential", { RoadKind::Residential, 28 } }, { "living_street", { RoadKind::Residential, 8 } }, { "service", { RoadKind::Service, 12 } },
			{ "track", { RoadKind::Track, 15 } }, { "pedestrian", { RoadKind::Path, 8 } }, { "path", { RoadKind::Path, 0 } }, { "footway", { RoadKind::Path, 0 } }, { "cycleway", { RoadKind::Path, 0 } }, { "bridleway", { RoadKind::Path, 0 } }, { "steps", { RoadKind::Steps, 0 } } };
		auto const& t = w.tags();
		auto const highway = t["highway"];
		bool const ferry = Is(t["route"], { "ferry" });
		auto const it = highway ? kinds.find(highway) : kinds.end();
		if ((it == kinds.end() && !ferry) || Is(t["area"], { "yes" }) || w.nodes().size() < 2) return;
		Roads::Profile p;
		p.kind = ferry ? RoadKind::Ferry : it->second.first;
		bool const fast = p.kind == RoadKind::Motorway || Is(highway, { "motorway_link", "trunk", "trunk_link" }) || Is(t["motorroad"], { "yes" });
		bool const path = p.kind == RoadKind::Path || p.kind == RoadKind::Steps;

		int car = May(t, { "motorcar", "motor_vehicle", "vehicle", "access" }, !path && p.kind != RoadKind::Track && !ferry);
		if (car)
		{
			int speed = ferry ? 8 : std::max(8, it->second.second);
			auto const limit = t["maxspeed"];
			if (int const most = limit ? std::atoi(limit) : 0; most > 0) speed = p.kind <= RoadKind::Tertiary || p.kind == RoadKind::Minor ? std::min(most, 125) * 9 / 10 : std::min(speed, most);
			else if (Is(limit, { "walk", "DE:walk" })) speed = 7;
			else if (Is(limit, { "DE:urban" })) speed = std::min(speed, 45);
			p.car = p.carBack = uint8_t(std::max(5, speed));
		}
		int const bike = May(t, { "bicycle", "vehicle", "access" }, !fast && p.kind != RoadKind::Steps && !Is(highway, { "footway", "pedestrian", "bridleway" }));
		if (bike) p.bike = p.bikeBack = uint8_t(ferry ? 8 : bike == 2 || Is(highway, { "footway", "pedestrian" }) ? 6 : Is(t["surface"], { "sett", "cobblestone", "unhewn_cobblestone", "sand", "ground", "grass", "dirt", "earth", "mud" }) ? 11 : p.kind == RoadKind::Track || Is(highway, { "path" }) ? 14 : 18);
		if (May(t, { "foot", "access" }, !(fast && !Is(highway, { "trunk", "trunk_link" })) && !Is(t["motorroad"], { "yes" }))) p.foot = ferry ? 8 : p.kind == RoadKind::Steps ? 3 : 5;
		p.roundabout = Is(t["junction"], { "roundabout", "circular" });

		auto const surface = t["surface"];
		bool const graded = Is(t["tracktype"], { "grade1" });
		auto const Has = [&](std::initializer_list<char const*> keys, std::initializer_list<char const*> values) { return std::any_of(keys.begin(), keys.end(), [&](char const* k) { return Is(t[k], values); }); };
		if (Has({ "toll", "toll:motorcar", "toll:motor_vehicle" }, { "yes" })) p.is |= Avoid::Tolls;
		if (surface ? Is(surface, { "unpaved", "compacted", "fine_gravel", "gravel", "pebblestone", "ground", "dirt", "earth", "grass", "sand", "mud", "rock", "woodchips", "snow", "ice" })
			: !graded && (t["tracktype"] || p.kind == RoadKind::Track || Is(highway, { "path", "bridleway" }))) p.is |= Avoid::Unpaved;
		if (Is(surface, { "sett", "cobblestone", "unhewn_cobblestone", "cobblestone:flattened" })) p.is |= Avoid::Cobbles;
		// For bikes: a big road where they have no part of their own.
		if ((p.kind <= RoadKind::Secondary || Is(highway, { "trunk_link", "primary_link", "secondary_link" })) && !Has({ "cycleway", "cycleway:both", "cycleway:right" }, { "lane", "track", "share_busway", "shared_lane" }) && !Has({ "bicycle_road", "cyclestreet" }, { "yes" })) p.is |= Avoid::Busy;

		// What the signs say, unless it changes with the traffic, the hour, the day or the weather. What only heavier vehicles must keep to is no matter here.
		auto const Changes = [&](char const* key) {
			std::string const all = t[key] ? t[key] : "";
			for (size_t at = 0; at < all.size();)
			{
				size_t const end = std::min(all.find(';', at), all.size());
				auto const one = std::string_view(all).substr(at, end - at);
				auto const Names = [&](char const* word) { return one.find(word) != one.npos; };
				if (one.find_first_not_of(' ') != one.npos && !(Names("weight") || Names("hgv") || Names("trailer") || Names("bus") || Names("goods"))) return true;
				at = end + 1;
			}
			return false;
		};
		if (p.car && !ferry && !Changes("maxspeed:conditional") && !Changes("maxspeed:forward:conditional") && !Changes("maxspeed:backward:conditional") && !Is(t["maxspeed:variable"], { "yes", "obstruction", "peak_traffic", "weather", "environment" }))
		{
			auto const Limit = [&](char const* key, uint8_t otherwise) {
				auto const v = t[key];
				if (!v) return otherwise;
				if (Is(v, { "none" })) return uint8_t(255);
				if (Is(v, { "walk", "DE:walk", "DE:living_street" })) return uint8_t(7);
				if (Is(v, { "DE:urban" })) return uint8_t(50);
				if (Is(v, { "DE:rural" })) return uint8_t(100);
				char* end{};
				long const number = std::strtol(v, &end, 10);
				return uint8_t(!*end && number > 0 && number < 255 ? number : 0);
			};
			uint8_t const both = Limit("maxspeed", Is(highway, { "living_street" }) ? 7 : 0);
			p.limit = Limit("maxspeed:forward", both);
			p.limitBack = Limit("maxspeed:backward", both);
		}

		auto const one = t["oneway"];
		bool const against = Is(one, { "-1", "reverse" });
		if (against || Is(one, { "yes", "1", "true" }) || ((p.kind == RoadKind::Motorway || p.roundabout || Is(highway, { "motorway_link" })) && !Is(one, { "no" })))
		{
			(against ? p.car : p.carBack) = 0;
			bool const both = Is(t["oneway:bicycle"], { "no" }) || Is(t["cycleway"], { "opposite", "opposite_lane", "opposite_track" });
			if (!both) (against ? p.bike : p.bikeBack) = 0;
		}
		if (!p.car && !p.carBack && !p.bike && !p.bikeBack && !p.foot) return;

		string name = Tag(t, { "name" });
		auto ref = Tag(t, { "ref" });
		for (size_t i; (i = ref.find(';')) != string::npos;) ref.replace(i, 1, ref[i + 1] == ' ' ? "," : ", ");
		if (ref.rfind("K ", 0) == 0) ref.clear(); // the numbers of district roads are on no sign
		if (!path && p.kind != RoadKind::Track && !ref.empty()) name = name.empty() || p.kind == RoadKind::Motorway ? ref : name + " (" + ref + ")";
		if (name.empty() && p.kind == RoadKind::Link) { name = Tag(t, { "destination" }); for (size_t i; (i = name.find(';')) != string::npos;) name.replace(i, 1, ", "); }
		auto const [n, fresh] = nameIndex.try_emplace(name, uint32_t(names.size()));
		if (fresh) names.push_back(name);

		Line line{ w.id(), p, n->second, {} };
		line.lifted = (t["bridge"] && !Is(t["bridge"], { "no" })) || (t["tunnel"] && !Is(t["tunnel"], { "no" }));
		if (auto const v = t["incline"])
		{
			char* end{};
			double const number = std::strtod(v, &end);
			while (*end == ' ') ++end;
			double const percent = *end == '%' ? number : !std::strcmp(end, "\xC2\xB0") ? std::tan(number * Pi / 180) * 100 : 0;
			if (end != v && std::abs(percent) <= 45) line.incline = percent;
		}
		for (auto const& r : w.nodes()) if (r.location().valid()) { auto const at = ToStep(At(r.location())); if (line.spots.empty() || line.spots.back().id != r.ref()) line.spots.push_back({ r.ref(), at }); }
		if (line.spots.size() > 1) lines.push_back(std::move(line));
	}

	void relation(osmium::Relation const& r)
	{
		auto const& t = r.tags();
		if (!Is(t["type"], { "restriction" })) return;
		string const what = Tag(t, { "restriction", "restriction:motorcar" });
		if (Tag(t, { "except" }).find("motorcar") != string::npos || (what.compare(0, 3, "no_") && what.compare(0, 5, "only_"))) return;
		Ban b{ 0, 0, 0, what[0] == 'o' };
		for (auto const& m : r.members())
		{
			if (!std::strcmp(m.role(), "from") && m.type() == osmium::item_type::way) b.from = m.ref();
			if (!std::strcmp(m.role(), "to") && m.type() == osmium::item_type::way) b.to = m.ref();
			if (!std::strcmp(m.role(), "via") && m.type() == osmium::item_type::node) b.via = m.ref();
		}
		if (b.from && b.via && b.to) bans.push_back(b);
	}

	// Cuts the lines where they meet, and closes what leads nowhere: without that, a route could start on a yard that no road reaches.
	void Connect()
	{
		std::unordered_map<int64_t, uint8_t> uses;
		for (auto const& l : lines) for (size_t i = 0; i < l.spots.size(); ++i) { auto& u = uses[l.spots[i].id]; u = uint8_t(std::min(3, u + (i == 0 || i + 1 == l.spots.size() ? 2 : 1))); }
		std::unordered_map<int64_t, uint32_t> index;
		auto const JunctionAt = [&](Spot const& s) { auto const [it, fresh] = index.try_emplace(s.id, uint32_t(junctions.size())); if (fresh) junctions.push_back({ s.id, s.at }); return it->second; };
		for (uint32_t n = 0; n < lines.size(); ++n)
		{
			auto const& s = lines[n].spots;
			for (size_t a = 0, b = 1; b < s.size(); ++b)
			{
				if (uses[s[b].id] < 2 && !lights.contains(s[b].id) && !closed.contains(s[b].id)) continue;
				Edge e{ JunctionAt(s[a]), JunctionAt(s[b]), n, 0, {} };
				Ring line, simple;
				for (size_t i = a; i <= b; ++i) line.push_back({ double(s[i].at.x) / Guide::Steps, double(s[i].at.y) / Guide::Steps });
				for (size_t i = 1; i < line.size(); ++i) e.meters += Meters(line[i - 1], line[i]);
				simple.push_back(line[0]);
				Simplify(line, 0, line.size() - 1, 1 / 40'075'017.0 * 1.6, simple); // about 1 m
				for (size_t i = 1; i + 1 < simple.size(); ++i) e.between.push_back(ToStep(simple[i]));
				e.way = n;
				e.first = uint32_t(a);
				e.last = uint32_t(b);
				edges.push_back(std::move(e));
				a = b;
			}
			uses[s[0].id] = 3;
		}
		std::vector<std::array<uint8_t, 3>> alone(edges.size());
		for (int by = 0; by < 3; ++by)
		{
			std::vector<uint32_t> up(junctions.size()), size(junctions.size(), 1);
			for (uint32_t i = 0; i < up.size(); ++i) up[i] = i;
			auto const Top = [&](uint32_t i) { while (up[i] != i) i = up[i] = up[up[i]]; return i; };
			auto const Open = [&](Edge const& e) { auto const& p = lines[e.line].profile; return p.Speed(Travel(by), false) || p.Speed(Travel(by), true); };
			for (auto const& e : edges) if (Open(e)) { auto a = Top(e.from), b = Top(e.to); if (a != b) { if (size[a] < size[b]) std::swap(a, b); up[b] = a; size[a] += size[b]; } }
			for (size_t i = 0; i < edges.size(); ++i) alone[i][size_t(by)] = Open(edges[i]) && size[Top(edges[i].from)] < 300;
		}
		// A line can be cut off in one place and not in another, so such an edge gets a line of its own.
		size_t closedOff = 0;
		for (size_t i = 0; i < edges.size(); ++i)
		{
			if (!alone[i][0] && !alone[i][1] && !alone[i][2]) continue;
			++closedOff;
			auto p = lines[edges[i].line].profile;
			if (alone[i][0]) p.car = p.carBack = p.limit = p.limitBack = 0;
			if (alone[i][1]) p.bike = p.bikeBack = 0;
			if (alone[i][2]) p.foot = 0;
			lines.push_back({ lines[edges[i].line].id, p, lines[edges[i].line].name, {} });
			edges[i].line = uint32_t(lines.size() - 1);
		}
		std::erase_if(edges, [&](Edge const& e) { auto const& p = lines[e.line].profile; return !p.car && !p.carBack && !p.bike && !p.bikeBack && !p.foot; });
		printf("roads: %zu lines, %zu junctions, %zu pieces, %zu of them on islands, %zu turn bans\n", lines.size(), junctions.size(), edges.size(), closedOff, bans.size());
	}

	// How steep every edge is that has an end inside. Ground heights are wrong on bridges and in tunnels, so those go straight from
	// one end to the other, and the road before them stays level for the last bit, where the ground already falls away.
	template<typename Inside> void Climb(Terrain& terrain, Inside const& inside)
	{
		if (terrain.folder.empty()) return;
		constexpr double Every = 10;
		std::vector<std::vector<uint32_t>> of(lines.size());
		std::set<std::pair<int, int>> wanted;
		auto const PointOf = [](Step s) { return Point{ double(s.x) / Guide::Steps, double(s.y) / Guide::Steps }; };
		for (uint32_t i = 0; i < edges.size(); ++i)
			if (inside(PointOf(junctions[edges[i].from].at)) || inside(PointOf(junctions[edges[i].to].at))) of[edges[i].way].push_back(i);
		for (size_t n = 0; n < lines.size(); ++n) if (!of[n].empty()) for (auto const& s : lines[n].spots) wanted.insert(Terrain::TileOf(PointOf(s.at)));
		terrain.Load(wanted);

		heights.assign(junctions.size(), std::nan(""));
		std::unordered_set<int64_t> ends; // of bridges and tunnels
		for (size_t n = 0; n < lines.size(); ++n) if (!of[n].empty() && lines[n].lifted) { ends.insert(lines[n].spots.front().id); ends.insert(lines[n].spots.back().id); }
		double off = 0, signs = 0, over = 0;
		std::array<std::array<size_t, 3>, size_t(RoadKind::Link) + 1> kinds{}; // pieces, above 6 %, above 10 %
		// Big roads are built level: what is steep for a few meters there is an embankment or a cutting beside them.
		auto const WindowOf = [&](uint32_t n) { auto const k = lines[n].profile.kind; return k <= RoadKind::Trunk ? 200. : k <= RoadKind::Tertiary || k == RoadKind::Link ? 100. : 60.; };
		auto const Take = [&](uint32_t n, auto const& ground, std::vector<double> const& at) {
			double const length = at.back(), window = WindowOf(n);
			for (auto const i : of[n])
			{
				auto& e = edges[i];
				double const a = at[e.first], b = at[e.last], low = ground(a), high = ground(b);
				if (std::isnan(heights[e.from])) heights[e.from] = low;
				if (std::isnan(heights[e.to])) heights[e.to] = high;
				double up = 0, down = 0, climbed = 0, last = low;
				for (double c = a; ; c = std::min(b, c + Every))
				{
					double const from = std::max(0., c - window / 2), to = std::min(length, c + window / 2), grade = (ground(to) - ground(from)) / std::max(window / 2, to - from) * 100;
					up = std::max(up, grade);
					down = std::max(down, -grade);
					double const h = ground(c);
					if (h > last + 2) { climbed += h - last; last = h; } // less than that is the ground, not the road
					else last = std::min(last, h);
					if (c >= b) break;
				}
				if (double const t = lines[n].incline)
				{
					if (lines[n].profile.kind <= RoadKind::Service)
					{
						off += std::abs(std::max(up, down) - std::abs(t));
						over += std::max(up, down) - std::abs(t);
						++signs;
					}
					up = std::max(0., t);
					down = std::max(0., -t);
				}
				auto const Whole = [](double v) { return uint8_t(std::clamp(std::isnan(v) ? 0. : std::round(v), 0., 60.)); };
				e.slope = { Whole(up), Whole(down), Whole(climbed - std::max(0., high - low)) };
				auto& k = kinds[size_t(lines[n].profile.kind)];
				++k[0];
				k[1] += std::max(up, down) > 6;
				k[2] += std::max(up, down) > 10;
			}
		};
		auto const Lengths = [&](Line const& l) { std::vector<double> at{ 0 }; for (size_t i = 1; i < l.spots.size(); ++i) at.push_back(at.back() + Meters(PointOf(l.spots[i - 1].at), PointOf(l.spots[i].at))); return at; };
		for (uint32_t n = 0; n < lines.size(); ++n)
		{
			auto const& l = lines[n];
			if (of[n].empty() || l.lifted) continue;
			auto const at = Lengths(l);
			double const length = at.back(), before = WindowOf(n) / 3, from = ends.contains(l.spots.front().id) ? std::min(before, length / 2) : 0, to = ends.contains(l.spots.back().id) ? std::max(length - before, length / 2) : length;
			Take(n, [&](double d) {
				d = std::clamp(d, from, to);
				size_t const i = size_t(std::clamp<std::ptrdiff_t>(std::upper_bound(at.begin(), at.end(), d) - at.begin(), 1, std::ptrdiff_t(at.size()) - 1));
				double const t = at[i] > at[i - 1] ? (d - at[i - 1]) / (at[i] - at[i - 1]) : 0;
				auto const a = PointOf(l.spots[i - 1].at), b = PointOf(l.spots[i].at);
				return terrain.At({ a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t });
			}, at);
		}
		// A long bridge has many parts: it is known from both ends inwards.
		std::vector<uint32_t> left;
		for (uint32_t n = 0; n < lines.size(); ++n) if (!of[n].empty() && lines[n].lifted) left.push_back(n);
		std::unordered_map<int64_t, double> known;
		for (size_t i = 0; i < junctions.size(); ++i) if (!std::isnan(heights[i]) && ends.contains(junctions[i].id)) known[junctions[i].id] = heights[i];
		for (bool last = false; !left.empty();)
		{
			std::vector<uint32_t> later;
			std::vector<std::pair<int64_t, double>> found;
			for (auto const n : left)
			{
				auto const& l = lines[n];
				auto const a = known.find(l.spots.front().id), b = known.find(l.spots.back().id);
				if (!last && a == known.end() && b == known.end()) { later.push_back(n); continue; }
				double const low = a != known.end() ? a->second : b != known.end() ? b->second : terrain.At(PointOf(l.spots.front().at)), high = b != known.end() ? b->second : low;
				auto const at = Lengths(l);
				Take(n, [&](double d) { return at.back() > 0 ? low + (high - low) * d / at.back() : low; }, at);
				found.push_back({ l.spots.front().id, low });
				found.push_back({ l.spots.back().id, high });
			}
			for (auto const& f : found) known.insert(f);
			last = later.size() == left.size();
			left = std::move(later);
		}
		std::array<size_t, 6> steep{};
		for (auto const& e : edges) ++steep[std::min<size_t>(5, std::max(e.slope.up, e.slope.down) / 4)];
		printf("slopes: %zu pieces under 4 %%, %zu under 8, %zu under 12, %zu under 16, %zu under 20, %zu above; where a sign on a road says it (%.0f), %.1f %% beside it on average, mean %+.1f\n", steep[0], steep[1], steep[2], steep[3], steep[4], steep[5], signs, off / std::max(1., signs), over / std::max(1., signs));
		printf("  above 6 %% and 10 %%, by kind:");
		for (auto const& k : kinds) printf(" %.1f/%.1f", 100. * double(k[1]) / double(std::max<size_t>(1, k[0])), 100. * double(k[2]) / double(std::max<size_t>(1, k[0])));
		printf("\n");
	}

	// What follows the directory in the file; `size` is that of the roads' own directory.
	template<typename Inside> Bytes Make(Inside const& inside, uint32_t& size) const
	{
		std::vector<char> in(junctions.size()), used(junctions.size());
		for (size_t i = 0; i < in.size(); ++i) in[i] = inside(Point{ double(junctions[i].at.x) / Guide::Steps, double(junctions[i].at.y) / Guide::Steps });
		std::vector<uint32_t> mine;
		for (uint32_t i = 0; i < edges.size(); ++i) if (in[edges[i].from] || in[edges[i].to]) { mine.push_back(i); used[edges[i].from] = used[edges[i].to] = 1; }
		std::vector<std::pair<uint64_t, uint32_t>> order;
		for (uint32_t i = 0; i < used.size(); ++i) if (used[i]) order.push_back({ Spread(uint64_t(junctions[i].at.x)) | Spread(uint64_t(junctions[i].at.y)) << 1, i });
		std::sort(order.begin(), order.end());
		std::vector<uint32_t> number(junctions.size());
		for (uint32_t i = 0; i < order.size(); ++i) number[order[i].second] = i;

		struct Arc { uint32_t edge; bool back; };
		std::vector<std::vector<Arc>> arcs(order.size());
		std::map<Roads::Profile, size_t> often;
		for (auto const i : mine)
		{
			arcs[number[edges[i].from]].push_back({ i, false });
			arcs[number[edges[i].to]].push_back({ i, true });
			++often[lines[edges[i].line].profile];
		}
		std::vector<Roads::Profile> profiles;
		for (auto const& [p, n] : often) profiles.push_back(p);
		std::sort(profiles.begin(), profiles.end(), [&](auto const& a, auto const& b) { return often[a] != often[b] ? often[a] > often[b] : a < b; });
		std::map<Roads::Profile, uint32_t> profileIndex;
		for (uint32_t i = 0; i < profiles.size(); ++i) profileIndex[profiles[i]] = i;
		std::unordered_map<int64_t, std::vector<Ban>> bansAt;
		for (auto const& b : bans) bansAt[b.via].push_back(b);

		Bytes dir, tail, nodeBlocks, shapeBlocks, heightBlocks;
		Num(dir, profiles.size());
		for (auto const& p : profiles) for (unsigned const v : { unsigned(p.kind), unsigned(p.car), unsigned(p.carBack), unsigned(p.bike), unsigned(p.bikeBack), unsigned(p.foot), unsigned(p.roundabout), 0u }) Num(dir, v);
		for (auto const& p : profiles) Num(tail, p.is);
		Num(dir, (order.size() + Roads::PerBlock - 1) / Roads::PerBlock);
		size_t banned = 0;
		for (size_t from = 0; from < order.size(); from += Roads::PerBlock)
		{
			size_t const to = std::min(order.size(), from + Roads::PerBlock);
			Step low{ INT64_MAX, INT64_MAX }, high{};
			auto const Grow = [&](Step s) { low = { std::min(low.x, s.x), std::min(low.y, s.y) }; high = { std::max(high.x, s.x), std::max(high.y, s.y) }; };
			for (size_t n = from; n < to; ++n)
			{
				Grow(junctions[order[n].second].at);
				for (auto const& a : arcs[n]) if (!a.back) { for (auto const s : edges[a.edge].between) Grow(s); Grow(junctions[edges[a.edge].to].at); }
			}
			Bytes nodes, shapes, list, slopes, grades, more;
			int64_t height = 0;
			std::vector<uint32_t> local;
			for (size_t n = from; n < to; ++n)
			{
				auto const& j = junctions[order[n].second];
				std::vector<std::pair<size_t, size_t>> pairs;
				if (auto const it = bansAt.find(j.id); it != bansAt.end())
					for (auto const& b : it->second)
					{
						auto const Of = [&](size_t a) { return lines[edges[arcs[n][a].edge].line].id; };
						bool known = false;
						for (size_t a = 0; a < arcs[n].size(); ++a) known |= Of(a) == b.to;
						for (size_t a = 0; a < arcs[n].size() && known; ++a) if (Of(a) == b.from)
							for (size_t o = 0; o < arcs[n].size(); ++o) if (o != a && (Of(o) == b.to) != b.only) pairs.push_back({ a, o });
					}
				std::sort(pairs.begin(), pairs.end());
				pairs.erase(std::unique(pairs.begin(), pairs.end()), pairs.end());
				banned += pairs.size();
				if (arcs[n].size() > 255) throw std::runtime_error("too many roads meet");
				Num(nodes, uint64_t(j.at.x - low.x)); Num(nodes, uint64_t(j.at.y - low.y));
				Num(nodes, arcs[n].size() << 4 | size_t(!pairs.empty()) << 3 | size_t(closed.contains(j.id)) << 2 | size_t(!in[order[n].second]) << 1 | size_t(lights.contains(j.id)));
				if (!heights.empty())
				{
					double const h = heights[order[n].second];
					int64_t const now = std::isnan(h) ? height : std::llround(h);
					Signed(slopes, now - height);
					height = now;
				}
				for (auto const& a : arcs[n])
				{
					auto const& e = edges[a.edge];
					Signed(nodes, int64_t(number[a.back ? e.from : e.to]) - int64_t(n));
					Num(nodes, uint64_t(std::max<int64_t>(1, std::llround(e.meters * 10))));
					Num(nodes, profileIndex[lines[e.line].profile] << 1 | unsigned(a.back));
					if (a.back) continue;
					auto const Class = [](unsigned v) { return unsigned(std::lower_bound(Roads::Grades.begin(), Roads::Grades.end() - 1, v) - Roads::Grades.begin()); };
					grades.push_back(uint8_t(Class(e.slope.up) << 4 | Class(e.slope.down)));
					more.push_back(e.slope.more);
					uint32_t const name = lines[e.line].name;
					auto const at = std::find(local.begin(), local.end(), name);
					Num(shapes, uint64_t(at - local.begin()));
					if (at == local.end()) local.push_back(name);
					Num(shapes, e.between.size());
					auto last = j.at;
					for (auto const s : e.between) { Signed(shapes, s.x - last.x); Signed(shapes, s.y - last.y); last = s; }
				}
				if (!pairs.empty()) { Num(nodes, pairs.size()); for (auto const& [a, b] : pairs) { Num(nodes, a); Num(nodes, b); } }
			}
			Num(list, local.size());
			for (auto const n : local) Put(list, names[n]);
			list.insert(list.end(), shapes.begin(), shapes.end());
			for (auto const* const b : { &grades, &more }) slopes.insert(slopes.end(), b->begin(), b->end());
			auto const a = Zip(nodes), b = Zip(list), c = heights.empty() ? Bytes{} : Zip(slopes);
			heightBlocks.insert(heightBlocks.end(), c.begin(), c.end());
			Num(tail, c.size());
			nodeBlocks.insert(nodeBlocks.end(), a.begin(), a.end());
			shapeBlocks.insert(shapeBlocks.end(), b.begin(), b.end());
			for (auto const v : { uint64_t(a.size()), uint64_t(b.size()), uint64_t(low.x), uint64_t(low.y), uint64_t(high.x - low.x), uint64_t(high.y - low.y) }) Num(dir, v);
		}
		for (auto const& p : profiles) { Num(tail, p.limit); Num(tail, p.limitBack); }
		dir.insert(dir.end(), tail.begin(), tail.end());
		auto out = Zip(dir);
		size = uint32_t(out.size());
		printf("  roads: %zu junctions, %zu pieces, %zu profiles, %zu banned turns; %.2f MB, their shapes and names %.2f, heights %.2f\n", order.size(), mine.size(), profiles.size(), banned, double(nodeBlocks.size()) / 1e6, double(shapeBlocks.size()) / 1e6, double(heightBlocks.size()) / 1e6);
		out.insert(out.end(), nodeBlocks.begin(), nodeBlocks.end());
		out.insert(out.end(), shapeBlocks.begin(), shapeBlocks.end());
		out.insert(out.end(), heightBlocks.begin(), heightBlocks.end());
		return out;
	}
};
