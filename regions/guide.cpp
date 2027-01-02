// Makes the files that core/Guide.h describes, for every region in the list that lies in one OpenStreetMap file:
//   guide map.osm.pbf regions.txt europe/germany/sachsen output-folder [terrain=folder]
// The folder keeps the tiles with heights; without it the roads have no slopes. Then it reads them back with the app's own code and searches them.
#include "../src/Cartograph.Maps/core/Guide.h"
#include <osmium/area/assembler.hpp>
#include <osmium/area/multipolygon_manager.hpp>
#include <osmium/handler/node_locations_for_ways.hpp>
#include <osmium/index/map/sparse_mem_array.hpp>
#include <osmium/io/any_input.hpp>
#include <osmium/visitor.hpp>
#include <zlib.h>
#include <atomic>
#include <bit>
#include <chrono>
#include <cmath>
#include <cstring>
#include <fstream>
#include <iostream>
#include <map>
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

struct Step { int64_t x{}, y{}; };
static Point At(osmium::Location l) { return FromLatLon(l.lat(), l.lon()); }
static Step ToStep(Point p) { return { std::llround(p.x * Guide::Steps), std::llround(p.y * Guide::Steps) }; }
static uint64_t Spread(uint64_t v)
{
	v = (v | v << 16) & 0x0000ffff0000ffff; v = (v | v << 8) & 0x00ff00ff00ff00ff; v = (v | v << 4) & 0x0f0f0f0f0f0f0f0f;
	v = (v | v << 2) & 0x3333333333333333; return (v | v << 1) & 0x5555555555555555;
}
static uint64_t Curve(Point p) { auto const s = ToStep(p); return Spread(uint64_t(s.x)) | Spread(uint64_t(s.y)) << 1; }

// An administrative area; its edges lie in bands, so that a test looks at a few of them only.
struct Border
{
	static constexpr int Bands = 512;
	string name;
	int level{};
	std::vector<Ring> rings;
	double left = 1, right = 0, top = 1, bottom = 0;
	std::vector<std::vector<std::pair<Point, Point>>> bands;

	int Band(double y) const { return std::clamp(int((y - top) / (bottom - top) * Bands), 0, Bands - 1); }
	void Close()
	{
		for (auto const& r : rings) for (auto p : r) { left = std::min(left, p.x); right = std::max(right, p.x); top = std::min(top, p.y); bottom = std::max(bottom, p.y); }
		bands.resize(Bands);
		for (auto const& r : rings) for (size_t i = 0; i + 1 < r.size(); ++i)
			for (int b = Band(std::min(r[i].y, r[i + 1].y)), e = Band(std::max(r[i].y, r[i + 1].y)); b <= e; ++b) bands[size_t(b)].push_back({ r[i], r[i + 1] });
	}
	bool Has(Point p) const
	{
		if (p.x < left || p.x > right || p.y < top || p.y > bottom) return false;
		bool in = false;
		for (auto const& [a, b] : bands[size_t(Band(p.y))]) if ((a.y > p.y) != (b.y > p.y) && p.x < a.x + (b.x - a.x) * (p.y - a.y) / (b.y - a.y)) in = !in;
		return in;
	}
};

struct Thing { Point at; string name, kind; Details details; bool sells{}; double reach{}; }; // sells: a station's tags say what; reach: meters to the corners of a building or an area, 0 for a point
struct Number { Point at; string street, number, postcode; };
struct Road { Point at; string name; };

static string Tag(osmium::TagList const& t, std::initializer_list<char const*> keys)
{
	for (auto const k : keys) if (auto const v = t[k]) return v;
	return {};
}

// Leaves out points that are less than `tolerance` from the line.
static void Simplify(Ring const& in, size_t a, size_t b, double tolerance, Ring& out)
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

#include "roads.h"

// What a named thing is, in OpenStreetMap's words; empty when it is nothing to look for.
static string KindOf(osmium::TagList const& t)
{
	if (auto const p = t["place"])
	{
		for (char const* k : { "city", "town", "village", "suburb" }) if (!std::strcmp(p, k)) return p;
		for (char const* k : { "hamlet", "quarter", "neighbourhood", "isolated_dwelling", "locality", "island", "square" }) if (!std::strcmp(p, k)) return !std::strcmp(p, "neighbourhood") ? "neighborhood" : p;
	}
	if (auto const h = t["highway"])
	{
		for (char const* k : { "bus_stop", "services", "rest_area" }) if (!std::strcmp(h, k)) return k;
		return {};
	}
	if (auto const r = t["railway"]) for (char const* k : { "station", "halt", "tram_stop" }) if (!std::strcmp(r, k)) return Network::Is(t["disused"], { "yes" }) || Network::Is(t["abandoned"], { "yes" }) ? "railway_station" : k;
	if (Network::Is(t["historic"], { "railway" })) return "railway_station"; // "railway" is the tiles' word for what has trains
	for (char const* key : { "amenity", "shop", "tourism", "leisure", "historic", "office", "craft", "healthcare", "aeroway", "natural", "waterway", "man_made", "emergency", "club" })
	{
		auto const all = t[key];
		if (!all) continue;
		std::string_view const k = key;
		string const v(all, std::strcspn(all, ";")); // a bakery with a café is a bakery
		if (v.empty() || v == "no" || (k == "waterway" && v != "waterfall") || (k == "natural" && v == "tree") || (k == "emergency" && v != "defibrillator")) continue;
		if (k == "shop" && !KnownCategory(v)) return "shop";
		// Saxon Switzerland has hundreds of climbing rocks that are noted as peaks. A mountain has a height or an article.
		if (v == "peak" && (Network::Is(t["sport"], { "climbing" }) || !(t["ele"] || t["wikidata"] || t["wikipedia"]))) return "climbing_rock";
		if (v == "information" && Network::Is(t["information"], { "office", "visitor_centre" })) return "tourist_office"; // the others are boards
		return v != "yes" ? v : key;
	}
	if (auto const l = t["landuse"]; l && !std::strcmp(l, "cemetery")) return l;
	return {};
}

// What people look for even where it has no name.
static bool CountsUnnamed(string const& kind, osmium::TagList const& t)
{
	if (kind == "parking") return !Network::Is(t["parking"], { "street_side", "lane", "on_kerb", "half_on_kerb", "shoulder", "garage", "garages", "carports", "sheds", "layby" });
	static std::unordered_set<string> const kinds{ "fuel", "charging_station", "hydrogen_station", "toilets", "parking_entrance", "atm", "bank", "drinking_water", "water_point", "post_box", "parcel_locker", "recycling", "playground", "defibrillator",
		"viewpoint", "picnic_site", "bicycle_repair_station", "car_wash", "pharmacy", "doctors", "dentist", "clinic", "hospital", "veterinary", "police", "supermarket", "convenience", "bakery", "kiosk", "fast_food", "cafe", "restaurant", "pub",
		"hotel", "camp_site", "caravan_site", "swimming_pool", "fitness_station", "bicycle_rental", "sanitary_dump_station", "taxi", "rest_area", "services", "public_bookcase", "bbq" };
	return kinds.contains(kind) && !(kind == "swimming_pool" && !Network::Is(t["access"], { "yes", "customers", "permissive" }));
}

static uint16_t SoldAt(string const& kind, osmium::TagList const& t, bool& said)
{
	auto const yes = [&](std::initializer_list<char const*> keys) { for (auto const k : keys) if (auto const v = t[k]; v && std::strcmp(v, "no")) return true; return false; };
	uint16_t e = 0;
	if (yes({ "socket:type2", "socket:type2_cable", "socket:tesla_destination" })) e |= Energy::Type2;
	if (yes({ "socket:type2_combo", "socket:tesla_supercharger_ccs" })) e |= Energy::Ccs;
	if (yes({ "socket:chademo" })) e |= Energy::Chademo;
	if (!e && (Network::Is(t["motorcar"], { "no" }) || std::any_of(t.begin(), t.end(), [](auto const& tag) { return !std::strncmp(tag.key(), "socket:", 7) && std::strcmp(tag.value(), "no"); }))) e = Energy::OtherPlug;
	if (kind == "charging_station")
	{
		said = true;
		if (yes({ "fuel:h2", "fuel:hydrogen" })) e |= Energy::Hydrogen;
		return e | Energy::Electric;
	}
	if (kind != "fuel") return 0;
	uint16_t const plugs = e;
	e = 0;
	if (yes({ "fuel:octane_91", "fuel:octane_92", "fuel:octane_95", "fuel:octane_98", "fuel:octane_100", "fuel:octane_102", "fuel:e10", "fuel:e5", "fuel:e85", "fuel:gasoline", "fuel:petrol" })) e |= Energy::Petrol;
	if (yes({ "fuel:diesel", "fuel:diesel_B7", "fuel:GTL_diesel", "fuel:HGV_diesel", "fuel:biodiesel", "fuel:HVO100", "fuel:diesel:class2" })) e |= Energy::Diesel;
	if (yes({ "fuel:lpg" })) e |= Energy::Lpg;
	if (yes({ "fuel:cng", "fuel:biogas" })) e |= Energy::Cng;
	if (yes({ "fuel:h2", "fuel:hydrogen", "fuel:H2", "fuel:H35", "fuel:H70", "fuel:h35", "fuel:h70" })) e |= Energy::Hydrogen;
	said = e;
	// One that only names its gas still sells the rest, unless it says that it doesn't.
	if (!(e & (Energy::Petrol | Energy::Diesel | Energy::Hydrogen)) && !Network::Is(t["fuel:diesel"], { "no" }) && !Network::Is(t["fuel:octane_95"], { "no" })) e |= Energy::Petrol | Energy::Diesel;
	if (plugs || yes({ "fuel:electricity" })) e |= Energy::Electric | plugs;
	return e;
}

// What the card of a place can tell beside its address, hours, phone and website.
static std::vector<std::pair<string, string>> MoreOf(osmium::TagList const& t)
{
	static std::unordered_set<string> const keys{ "brand", "operator", "cuisine", "description", "description:en", "wheelchair", "toilets:wheelchair", "internet_access", "internet_access:fee", "fee", "charge", "outdoor_seating", "takeaway", "delivery",
		"drive_through", "smoking", "stars", "rooms", "beds", "capacity", "capacity:disabled", "capacity:charging", "capacity:women", "parking", "surface", "covered", "maxstay", "maxheight", "supervised", "access", "email", "contact:email", "wikipedia",
		"wikidata", "artist_name", "architect", "start_date", "height", "ele", "heritage", "religion", "denomination", "sport", "healthcare:speciality", "dispensing", "changing_table", "unisex", "organic", "second_hand", "self_service", "car_wash",
		"compressed_air", "toilets", "shower", "drinking_water", "reservation", "microbrewery", "breakfast", "lunch", "air_conditioning", "dog", "swimming_pool", "tents", "caravans", "power_supply", "atm", "network", "ref", "local_ref", "emergency", "park_ride", "level", "alt_name",
		"official_name", "old_name", "name:en", "inscription", "min_age", "bar", "kids_area", "service_times", "collection_times", "website:menu", "authentication:none", "motorcar", "truck", "hgv", "bicycle", "historic", "memorial", "artwork_type",
		"castle_type", "information", "indoor", "lit", "opening_hours:kitchen", "opening_hours:url", "check_date", "max_age", "check_in", "check_out", "screen", "toilets:access", "payment:cash" };
	static char const* const starts[]{ "fuel:", "socket:", "payment:", "diet:", "recycling:", "service:", "charge:" };
	std::vector<std::pair<string, string>> more;
	for (auto const& tag : t)
	{
		if (!keys.contains(tag.key()) && std::none_of(std::begin(starts), std::end(starts), [&](char const* s) { return !std::strncmp(tag.key(), s, std::strlen(s)); })) continue;
		string value = tag.value();
		if (value == "no" && std::strncmp(tag.key(), "wheelchair", 10) && std::strcmp(tag.key(), "fee") && std::strcmp(tag.key(), "smoking") && std::strcmp(tag.key(), "motorcar") && std::strcmp(tag.key(), "payment:cash")) continue;
		if (value.size() > 400) { size_t end = 400; while (end && (value[end] & 0xC0) == 0x80) --end; value = value.substr(0, end) + "\u2026"; }
		more.push_back({ tag.key(), std::move(value) });
	}
	return more;
}

struct Reader : osmium::handler::Handler
{
	std::vector<Border> borders;
	std::vector<Thing> things;
	std::vector<Number> numbers;
	std::vector<Road> roads;
	Network network;

	void Take(osmium::TagList const& t, Point at, double reach = 0)
	{
		Details d;
		d.street = Tag(t, { "addr:street", "addr:place" });
		d.number = Tag(t, { "addr:housenumber" });
		d.postcode = Tag(t, { "addr:postcode" });
		if (!d.street.empty() && !d.number.empty()) numbers.push_back({ at, d.street, d.number, d.postcode });
		auto kind = KindOf(t);
		if (kind.empty()) return;
		bool said = false;
		auto const sells = SoldAt(kind, t, said);
		if (sells == Energy::Hydrogen) kind = "hydrogen_station";
		auto name = Tag(t, { "name" });
		if (name.empty()) name = Tag(t, { "brand", "operator" }); // better than nothing, and often what the sign says
		bool const counts = CountsUnnamed(kind, t);
		if (t["name"] == nullptr && !counts) return;
		if (Network::Is(t["access"], { "private", "no" }) && (counts || t["name"] == nullptr)) return;
		if (kind == "recycling" || kind == "post_box" || kind == "parking" || kind == "playground" || kind == "drinking_water") if (t["name"] == nullptr) name.clear(); // who runs it is no name
		d.energies = sells;
		d.more = MoreOf(t);
		d.hours = Tag(t, { "opening_hours" });
		d.phone = Tag(t, { "phone", "contact:phone", "contact:mobile" });
		d.website = Tag(t, { "website", "contact:website", "url" });
		things.push_back({ at, name, std::move(kind), std::move(d), said, reach });
	}
	void node(osmium::Node const& n) { if (n.tags().empty()) return; network.node(n); Take(n.tags(), At(n.location())); }
	void relation(osmium::Relation const& r) { network.relation(r); }
	void way(osmium::Way const& w)
	{
		if (w.tags().empty()) return;
		network.way(w);
		double x = 0, y = 0;
		size_t n = 0;
		for (auto const& r : w.nodes()) if (r.location().valid()) { auto const p = At(r.location()); x += p.x; y += p.y; ++n; }
		if (!n) return;
		auto const name = w.tags()["name"];
		auto const highway = w.tags()["highway"];
		if (highway && name && w.nodes().size() > 1 && std::strcmp(highway, "services") && std::strcmp(highway, "rest_area"))
		{
			if (auto const l = w.nodes()[w.nodes().size() / 2].location(); l.valid()) roads.push_back({ At(l), name });
			return;
		}
		Point const middle{ x / double(n), y / double(n) };
		double reach = 1;
		for (auto const& r : w.nodes()) if (r.location().valid()) reach = std::max(reach, Meters(middle, At(r.location())));
		Take(w.tags(), middle, reach);
	}
	void area(osmium::Area const& a)
	{
		auto const& t = a.tags();
		auto const boundary = t["boundary"];
		auto const level = t["admin_level"];
		bool const border = boundary && level && !std::strcmp(boundary, "administrative") && t["name"];
		Border b;
		Point sum{};
		size_t n = 0;
		auto const add = [&](auto const& ring) {
			auto& r = b.rings.emplace_back();
			for (auto const& node : ring) { r.push_back(At(node.location())); sum.x += r.back().x; sum.y += r.back().y; ++n; }
		};
		for (auto const& outer : a.outer_rings()) { add(outer); if (border) for (auto const& inner : a.inner_rings(outer)) add(inner); }
		if (!n) return;
		if (!border)
		{
			Point const middle{ sum.x / double(n), sum.y / double(n) };
			double reach = 1;
			for (auto const& ring : b.rings) for (auto const& p : ring) reach = std::max(reach, Meters(middle, p));
			Take(t, middle, reach);
			return;
		}
		b.name = t["name"];
		b.level = std::atoi(level);
		b.Close();
		borders.push_back(std::move(b));
	}
};

struct Item { Point at; string kind, name, postcode; uint32_t town{}; Details details; std::vector<std::pair<string, Point>> numbers; int weight{}; };

static int WeightOf(Item const& i)
{
	auto const is = [&](std::initializer_list<char const*> kinds) { return std::any_of(kinds.begin(), kinds.end(), [&](char const* k) { return i.kind == k; }); };
	return is({ "city" }) ? 7 : is({ "town" }) ? 5 : is({ "village", "suburb", "station" }) ? 3 : is({ "road", "hamlet", "halt", "neighborhood", "quarter", "attraction", "museum", "hospital", "castle" }) ? 1 : 0;
}

// The section "places" of core/Guide.h.
static Bytes PlacesOf(std::vector<Item> const& items)
{
	std::map<string, size_t> often;
	for (auto const& i : items) for (auto const& m : i.details.more) ++often[m.first];
	std::vector<string> keys;
	for (auto const& k : often) keys.push_back(k.first);
	std::stable_sort(keys.begin(), keys.end(), [&](auto const& a, auto const& b) { return often[a] > often[b]; });
	std::map<string, uint32_t> index;
	for (size_t i = 0; i < keys.size(); ++i) index[keys[i]] = uint32_t(i);

	Bytes head, stations, sizes, blocks;
	Num(head, keys.size());
	for (auto const& k : keys) Put(head, k);
	size_t count = 0, last = 0, more = 0;
	for (size_t i = 0; i < items.size(); ++i) if (items[i].details.energies) { Num(stations, i - last); Num(stations, items[i].details.energies); last = i; ++count; }
	Num(head, count);
	head.insert(head.end(), stations.begin(), stations.end());
	Num(head, (items.size() + Guide::PerBlock - 1) / Guide::PerBlock);
	for (size_t from = 0; from < items.size(); from += Guide::PerBlock)
	{
		Bytes b;
		size_t before = from;
		for (size_t i = from; i < std::min(items.size(), from + Guide::PerBlock); ++i)
		{
			auto const& list = items[i].details.more;
			if (list.empty()) continue;
			++more;
			Num(b, i - before); Num(b, list.size());
			for (auto const& [key, value] : list) { Num(b, index[key]); Put(b, value); }
			before = i;
		}
		if (b.empty()) { Num(head, 0); continue; }
		auto const z = Zip(b);
		Num(head, z.size());
		blocks.insert(blocks.end(), z.begin(), z.end());
	}
	auto const z = Zip(head);
	uint32_t const size = uint32_t(z.size());
	Bytes out(sizeof size);
	std::memcpy(out.data(), &size, sizeof size);
	out.insert(out.end(), z.begin(), z.end());
	out.insert(out.end(), blocks.begin(), blocks.end());
	printf("  places: %zu stations, %zu places with more to tell, %zu keys; %.2f MB\n", count, more, keys.size(), double(out.size()) / 1e6);
	return out;
}

static std::vector<string> Split(string const& s, char by)
{
	std::vector<string> parts;
	for (size_t i = 0; i <= s.size();)
	{
		size_t const e = std::min(s.find(by, i), s.size());
		auto p = s.substr(i, e - i);
		p.erase(0, std::min(p.find_first_not_of(" \t\r"), p.size()));
		p.erase(p.find_last_not_of(" \t\r") + 1);
		parts.push_back(p);
		i = e + 1;
	}
	return parts;
}

static Bytes Make(string const& title, uint32_t day, std::vector<Border const*> const& districts, Reader const& all, std::vector<Border const*> const& towns)
{
	auto const inside = [&](Point p) { return std::any_of(districts.begin(), districts.end(), [&](Border const* b) { return b->Has(p); }); };
	std::vector<Border const*> used;
	auto const townAt = [&](Point p) -> uint32_t {
		static Border const* last = nullptr; // neighbors are mostly in the same town
		if (!last || !last->Has(p)) { auto const it = std::find_if(towns.begin(), towns.end(), [&](Border const* b) { return b->Has(p); }); last = it == towns.end() ? nullptr : *it; }
		if (!last) return 0;
		auto const it = std::find(used.begin(), used.end(), last);
		if (it == used.end()) { used.push_back(last); return uint32_t(used.size()); }
		return uint32_t(it - used.begin() + 1);
	};

	std::vector<Item> items;
	// Streets: one for each name and town, from its house numbers and its roads.
	struct Street { std::vector<std::pair<string, Point>> numbers; std::map<string, int> postcodes; std::vector<Point> roads; };
	std::map<std::pair<uint32_t, string>, Street> streets;
	for (auto const& n : all.numbers) if (inside(n.at)) { auto& s = streets[{ townAt(n.at), n.street }]; s.numbers.push_back({ n.number, n.at }); if (!n.postcode.empty()) ++s.postcodes[n.postcode]; }
	for (auto const& r : all.roads) if (inside(r.at)) streets[{ townAt(r.at), r.name }].roads.push_back(r.at);
	size_t addresses = 0;
	for (auto& [key, s] : streets)
	{
		Item i;
		i.kind = "road";
		i.name = key.second;
		i.town = key.first;
		for (auto const& p : s.postcodes) if (i.postcode.empty() || p.second > s.postcodes[i.postcode]) i.postcode = p.first;
		// In the middle, but on the street.
		std::vector<Point> const* on = &s.roads;
		std::vector<Point> houses;
		if (on->empty()) { for (auto const& n : s.numbers) houses.push_back(n.second); on = &houses; }
		Point mean{};
		for (auto p : *on) { mean.x += p.x / double(on->size()); mean.y += p.y / double(on->size()); }
		i.at = *std::min_element(on->begin(), on->end(), [&](Point a, Point b) { return std::hypot(a.x - mean.x, a.y - mean.y) < std::hypot(b.x - mean.x, b.y - mean.y); });
		std::sort(s.numbers.begin(), s.numbers.end(), [](auto const& a, auto const& b) { int const m = std::atoi(a.first.c_str()), n = std::atoi(b.first.c_str()); return m != n ? m < n : a.first < b.first; });
		s.numbers.erase(std::unique(s.numbers.begin(), s.numbers.end(), [](auto const& a, auto const& b) { return a.first == b.first; }), s.numbers.end());
		i.numbers = std::move(s.numbers);
		addresses += i.numbers.size();
		items.push_back(std::move(i));
	}
	size_t const roads = items.size();
	// Places. Two points are always two places: the stop on each side of the road, chargers side by side, the entrances of a car park.
	// Only a point in its own building is there twice, and a school or a park that was drawn in parts.
	std::unordered_map<string, std::vector<std::pair<size_t, Thing const*>>> known;
	size_t twice = 0;
	size_t details = 0;
	for (auto const& t : all.things)
	{
		if (!inside(t.at)) continue;
		auto& same = known[t.kind + "|" + t.name];
		bool const parts = !t.name.empty() && t.kind != "parking" && !t.details.energies;
		if (auto const it = std::find_if(same.begin(), same.end(), [&](auto const& s) {
			double const away = Meters(s.second->at, t.at);
			double const site = t.kind == "fuel" ? 40 : 10; // its roof, its shop and its ground
			return !s.second->reach && !t.reach ? false : s.second->reach && t.reach ? away < (parts ? 100 : site) : away < std::max({ s.second->reach, t.reach, site });
		}); it != same.end())
		{
			++twice;
			auto& d = items[it->first].details;
			if (d.street.empty()) { d.street = t.details.street; d.number = t.details.number; d.postcode = t.details.postcode; }
			if (d.hours.empty()) d.hours = t.details.hours;
			if (d.phone.empty()) d.phone = t.details.phone;
			if (d.website.empty()) d.website = t.details.website;
			for (auto const& m : t.details.more) if (std::none_of(d.more.begin(), d.more.end(), [&](auto const& own) { return own.first == m.first; })) d.more.push_back(m);
			d.energies |= t.details.energies;
			continue;
		}
		same.emplace_back(items.size(), &t);
		Item i;
		i.at = t.at;
		i.kind = t.kind;
		i.name = t.name;
		i.town = townAt(t.at);
		i.details = t.details;
		items.push_back(std::move(i));
	}
	printf("%s: %zu places were there twice\n", title.c_str(), twice);
	for (auto& i : items) { i.weight = WeightOf(i); details += !i.details.hours.empty() || !i.details.phone.empty() || !i.details.website.empty(); }
	std::sort(items.begin(), items.end(), [](Item const& a, Item const& b) { return std::pair(Curve(a.at), a.name) < std::pair(Curve(b.at), b.name); });

	std::map<string, size_t> often;
	for (auto const& i : items) ++often[i.kind];
	std::vector<string> kinds{ "road" };
	for (auto const& [k, n] : often) if (k != "road") kinds.push_back(k);
	std::sort(kinds.begin() + 1, kinds.end(), [&](string const& a, string const& b) { return often[a] > often[b]; });
	std::map<string, uint32_t> kindIndex;
	for (size_t i = 0; i < kinds.size(); ++i) kindIndex[kinds[i]] = uint32_t(i);

	Bytes file(sizeof(GuideHead)), blocks, wordBlocks;
	std::map<string, std::vector<std::pair<uint32_t, uint32_t>>> words;
	string folded;
	size_t blockCount = 0;
	for (size_t from = 0; from < items.size(); from += Guide::PerBlock, ++blockCount)
	{
		size_t const to = std::min(items.size(), from + Guide::PerBlock);
		Step low{ INT64_MAX, INT64_MAX }, high{};
		for (size_t i = from; i < to; ++i) { auto const s = ToStep(items[i].at); low = { std::min(low.x, s.x), std::min(low.y, s.y) }; high = { std::max(high.x, s.x), std::max(high.y, s.y) }; }
		Bytes b;
		for (size_t n = from; n < to; ++n)
		{
			auto const& i = items[n];
			auto s = ToStep(i.at);
			Num(b, uint64_t(s.x - low.x)); Num(b, uint64_t(s.y - low.y));
			Num(b, kindIndex[i.kind]); Put(b, i.name); Num(b, i.town);
			if (i.kind == "road")
			{
				Put(b, i.postcode);
				Num(b, i.numbers.size());
				for (auto const& [number, at] : i.numbers) { auto const p = ToStep(at); Put(b, number); Signed(b, p.x - s.x); Signed(b, p.y - s.y); s = p; }
			}
			else
			{
				auto const& d = i.details;
				Num(b, unsigned(!d.street.empty()) | unsigned(!d.hours.empty()) << 1 | unsigned(!d.phone.empty()) << 2 | unsigned(!d.website.empty()) << 3);
				if (!d.street.empty()) { Put(b, d.street); Put(b, d.number); Put(b, d.postcode); }
				for (auto const v : { &d.hours, &d.phone, &d.website }) if (!v->empty()) Put(b, *v);
			}
			Fold(i.name, folded);
			auto list = Words(folded);
			for (size_t w = 0; w < list.size(); ++w)
				if (std::find(list.begin(), list.begin() + std::ptrdiff_t(w), list[w]) == list.begin() + std::ptrdiff_t(w)) words[list[w]].push_back({ uint32_t(n), uint32_t(w == 0) << 3 | uint32_t(i.weight) });
		}
		auto const z = Zip(b);
		file.insert(file.end(), z.begin(), z.end());
		Num(blocks, z.size()); Num(blocks, uint64_t(low.x)); Num(blocks, uint64_t(low.y)); Num(blocks, uint64_t(high.x - low.x)); Num(blocks, uint64_t(high.y - low.y));
	}
	size_t const itemBytes = file.size();

	size_t wordCount = 0;
	for (auto it = words.begin(); it != words.end(); ++wordCount)
	{
		Bytes b;
		string const first = it->first;
		for (string last; it != words.end() && b.size() < 16384; ++it)
		{
			auto const& w = it->first;
			size_t const shared = size_t(std::mismatch(w.begin(), w.begin() + std::ptrdiff_t(std::min(w.size(), last.size())), last.begin()).first - w.begin());
			Num(b, shared); Put(b, std::string_view(w).substr(shared));
			Bytes list;
			uint32_t item = 0;
			for (auto const& [i, flags] : it->second) { Num(list, uint64_t(i - item) << 4 | flags); item = i; }
			Num(b, it->second.size()); Num(b, list.size());
			b.insert(b.end(), list.begin(), list.end());
			last = w;
		}
		auto const z = Zip(b);
		file.insert(file.end(), z.begin(), z.end());
		Num(wordBlocks, z.size()); Put(wordBlocks, first);
	}

	Bytes dir;
	Put(dir, title);
	Num(dir, districts.size());
	size_t corners = 0;
	for (auto const* d : districts)
	{
		std::vector<Ring> rings;
		for (auto const& r : d->rings)
		{
			Ring s{ r[0] };
			Simplify(r, 0, r.size() - 1, 100 / 40'075'017.0 * 1.6, s); // about 100 m
			if (s.size() > 3) { corners += s.size(); rings.push_back(std::move(s)); }
		}
		Num(dir, rings.size());
		for (auto const& r : rings) { Num(dir, r.size()); Step last; for (auto p : r) { auto const s = ToStep(p); Signed(dir, s.x - last.x); Signed(dir, s.y - last.y); last = s; } }
	}
	Num(dir, kinds.size());
	for (auto const& k : kinds) Put(dir, k);
	Num(dir, used.size());
	for (auto const* t : used)
	{
		// Where its own place is, else the middle of its border.
		Point at{ (t->left + t->right) / 2, (t->top + t->bottom) / 2 };
		for (auto const& i : items) if (i.name == t->name && (i.kind == "city" || i.kind == "town" || i.kind == "village") && t->Has(i.at)) { at = i.at; break; }
		auto const s = ToStep(at);
		Put(dir, t->name); Num(dir, uint64_t(s.x)); Num(dir, uint64_t(s.y));
	}
	Num(dir, blockCount); dir.insert(dir.end(), blocks.begin(), blocks.end());
	Num(dir, wordCount); dir.insert(dir.end(), wordBlocks.begin(), wordBlocks.end());
	uint32_t roadsSize = 0;
	auto const network = all.network.Make(inside, roadsSize);
	// What came after the first version of the format; each is packed already.
	std::vector<std::pair<string, Bytes>> const sections{ { "places", PlacesOf(items) } };
	Num(dir, sections.size());
	uint64_t after = network.size();
	for (auto const& [name, data] : sections) { Put(dir, name); Num(dir, after); Num(dir, data.size()); after += data.size(); }
	auto const z = Zip(dir);
	GuideHead const head{ GuideHead::Mark, day, uint32_t(z.size()), roadsSize, file.size() };
	size_t const wordBytes = file.size() - itemBytes;
	file.insert(file.end(), z.begin(), z.end());
	file.insert(file.end(), network.begin(), network.end());
	for (auto const& section : sections) file.insert(file.end(), section.second.begin(), section.second.end());
	std::memcpy(file.data(), &head, sizeof head);
	printf("%s: %zu roads with %zu addresses, %zu places, %zu of them with hours, phone or website; %zu towns, %zu kinds, %zu words, outline of %zu corners\n"
		"  %.2f MB: places and addresses %.2f, words %.2f, directory %.3f\n", title.c_str(), roads, addresses, items.size() - roads, details, used.size(), kinds.size(), words.size(), corners,
		double(file.size()) / 1e6, double(itemBytes) / 1e6, double(wordBytes) / 1e6, double(z.size()) / 1e6);
	return file;
}

// "car:51.0504,13.7373:51.3397,12.3731", or to keep clear of something "bike/unpaved/up8:..." over all the regions made here.
static void Drive(std::vector<std::shared_ptr<Roads>> const& regions, string const& way, std::atomic<size_t> const& bytes)
{
	auto const part = Split(way, ':');
	std::vector<Point> through;
	for (size_t i = 1; i < part.size(); ++i) { auto const at = Split(part[i], ','); through.push_back(FromLatLon(std::stod(at.at(0)), std::stod(at.at(1)))); }
	size_t const before = bytes;
	auto const start = std::chrono::steady_clock::now();
	auto const words = Split(part[0], '/');
	static std::map<string, int> const bits{ { "tolls", Avoid::Tolls }, { "unpaved", Avoid::Unpaved }, { "cobbles", Avoid::Cobbles }, { "busy", Avoid::Busy }, { "motorways", Avoid::Motorways }, { "ferries", Avoid::Ferries }, { "steps", Avoid::Steps } };
	Avoid avoid;
	for (size_t i = 1; i < words.size(); ++i)
		if (words[i].rfind("up", 0) == 0) avoid.up = uint8_t(std::stoi(words[i].substr(2)));
		else if (words[i].rfind("down", 0) == 0) avoid.down = uint8_t(std::stoi(words[i].substr(4)));
		else avoid.what |= uint8_t(bits.at(words[i]));
	auto const route = FindRoute(regions, through, words[0] == "car" ? Travel::Car : words[0] == "bike" ? Travel::Bike : Travel::Foot, {}, std::nan(""), avoid);
	printf("%s: %.0f ms, %zu KB read", way.c_str(), std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count(), (bytes - before) >> 10);
	if (!route) { printf(", no way\n"); return; }
	printf(", %.1f km, %.1f s, %zu points, %zu steps\n", route->meters / 1000, route->seconds, route->line.size(), route->steps.size());
	if (route->hasHeights) printf("    %.0f m up, %.0f m down, at most %d %% and %d %%\n", route->climb, route->descent, route->up, route->down);
	if (!route->limits.empty())
	{
		printf("    limits:");
		for (auto const& [point, limit] : route->limits) printf(" %d", limit);
		printf("\n");
	}
	for (auto const& [name, bit] : bits) if (double const m = route->against[size_t(std::countr_zero(unsigned(bit)))]; m > 0) printf("    still %.0f m of %s\n", m, name.c_str());
	if (double const m = route->against[7]; m > 0) printf("    still %.0f m too steep\n", m);
	static char const* const turns[] = { "start", "straight on", "slightly left", "left", "sharp left", "slightly right", "right", "sharp right", "turn back", "roundabout, exit", "ferry", "arrive", "stop", "ramp on the left", "ramp on the right", "merge" };
	for (size_t i = 0; i < route->steps.size(); ++i)
		if (auto const& s = route->steps[i]; i < 14 || i + 6 > route->steps.size()) printf("    %s%s %s [%s] > %s, %.1f km\n", turns[int(s.turn)], s.exit ? (" " + std::to_string(s.exit)).c_str() : "", s.name.c_str(), s.ref.c_str(), s.toward.c_str(), s.meters / 1000);
	auto const again = std::chrono::steady_clock::now();
	auto const others = FindAlternatives(regions, *route);
	printf("    others: %.0f ms", std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - again).count());
	for (auto const& o : others) printf("; %.1f km, %.1f s, %zu steps", o.meters / 1000, o.seconds, o.steps.size());
	printf("\n");
}

int main(int argc, char** argv)
try
{
	if (argc < 5) { std::cerr << "guide map.osm.pbf regions.txt europe/germany/sachsen output-folder\n"; return 2; }
	osmium::io::File const input{ argv[1] };
	string const folder = argv[4];

	osmium::area::Assembler::config_type config;
	config.create_way_polygons = false;
	osmium::TagsFilter filter{ false };
	filter.add_rule(true, "admin_level", "6");
	filter.add_rule(true, "admin_level", "8");
	for (char const* k : { "amenity", "shop", "tourism", "leisure", "historic", "healthcare", "addr:housenumber" }) filter.add_rule(true, k);
	filter.add_rule(true, "highway", "services");
	filter.add_rule(true, "landuse", "cemetery");
	osmium::area::MultipolygonManager<osmium::area::Assembler> manager{ config, filter };
	osmium::relations::read_relations(input, manager);

	Reader all;
	uint32_t day = 0;
	{
		using Index = osmium::index::map::SparseMemArray<osmium::unsigned_object_id_type, osmium::Location>;
		Index index;
		osmium::handler::NodeLocationsForWays<Index> where{ index };
		where.ignore_errors();
		osmium::io::Reader reader{ input };
		if (auto const stamp = reader.header().get("osmosis_replication_timestamp"); !stamp.empty()) day = uint32_t(osmium::Timestamp(stamp.c_str()).seconds_since_epoch() / 86400);
		osmium::apply(reader, where, all, manager.handler([&](osmium::memory::Buffer&& buffer) { osmium::apply(buffer, all); }));
		reader.close();
	}
	printf("read: %zu borders, %zu named places, %zu addresses, %zu named roads\n", all.borders.size(), all.things.size(), all.numbers.size(), all.roads.size());
	all.network.Connect();
	Terrain terrain;
	if (argc > 5 && !std::strncmp(argv[5], "terrain=", 8)) { terrain.folder = argv[5] + 8; std::rotate(argv + 5, argv + 6, argv + argc--); }
	if (!terrain.folder.empty())
	{
		std::set<string> names;
		std::ifstream list(argv[2]);
		for (string line; std::getline(list, line);) if (auto const part = Split(line, '|'); part.size() == 5 && part[3] == argv[3]) for (auto const& name : Split(part[4], ';')) names.insert(name);
		all.network.Climb(terrain, [&](Point p) { return std::any_of(all.borders.begin(), all.borders.end(), [&](Border const& b) { return b.level == 6 && names.contains(b.name) && b.Has(p); }); });
	}
	if (!day) day = uint32_t(std::time(nullptr) / 86400);

	// A town is a municipality, or a city that is a district of its own.
	std::vector<Border const*> towns;
	for (auto const& b : all.borders) if (b.level == 8) towns.push_back(&b);
	for (auto const& b : all.borders) if (b.level == 6) towns.push_back(&b);

	string catalog;
	std::vector<std::shared_ptr<Roads>> made;
	std::atomic<size_t> roadBytes = 0;
	std::ifstream list(argv[2]);
	for (string line; std::getline(list, line);)
	{
		auto const part = Split(line, '|');
		if (line.empty() || line[0] == '#' || part.size() != 5 || part[3] != argv[3]) continue;
		std::vector<Border const*> districts;
		for (auto const& name : Split(part[4], ';'))
		{
			auto const it = std::find_if(all.borders.begin(), all.borders.end(), [&](Border const& b) { return b.level == 6 && b.name == name; });
			if (it == all.borders.end())
			{
				std::cerr << part[0] << ": there is no district \"" << name << "\" among";
				for (auto const& b : all.borders) if (b.level == 6) std::cerr << " \"" << b.name << '"';
				std::cerr << '\n';
				return 1;
			}
			districts.push_back(&*it);
		}
		auto const kept = std::make_shared<Bytes>(Make(part[1], day, districts, all, towns));
		auto const& file = *kept;
		made.push_back(Roads::Open([kept, &roadBytes](uint64_t at, uint32_t size) { roadBytes += size; if (at + size > kept->size()) throw std::runtime_error("read past the end"); return Bytes(kept->begin() + std::ptrdiff_t(at), kept->begin() + std::ptrdiff_t(at + size)); }));
		std::ofstream(folder + "/" + part[0] + ".guide", std::ios::binary).write(reinterpret_cast<char const*>(file.data()), std::streamsize(file.size()));
		catalog += string(catalog.empty() ? "" : ",\n") + "{\"id\":\"" + part[0] + "\",\"name\":\"" + part[1] + "\",\"group\":\"" + part[2] + "\",\"day\":" + std::to_string(day) + ",\"bytes\":" + std::to_string(file.size()) + "}";

		size_t reads = 0, bytes = 0;
		Guide const guide([&](uint64_t at, uint32_t size) { ++reads; bytes += size; if (at + size > file.size()) throw std::runtime_error("read past the end"); return Bytes(file.begin() + std::ptrdiff_t(at), file.begin() + std::ptrdiff_t(at + size)); });
		Point center{};
		for (auto const* d : districts) { center.x += (d->left + d->right) / 2 / double(districts.size()); center.y += (d->top + d->bottom) / 2 / double(districts.size()); }
		for (char const* const kind : { "fuel", "charging_station", "hydrogen_station", "restaurant", "parking", "parking_entrance", "hospital", "bus_stop" })
			for (auto const& f : guide.Near(center, 30'000, { kind }, {}, 3))
			{
				auto const d = guide.Lookup(f.at, f.name, f.kind);
				printf("  %s: %s, %.0f m", kind, f.name.c_str(), f.score);
				if (d) { printf(", sells %d", d->energies); for (auto const& [key, value] : d->more) printf("; %s=%.60s", key.c_str(), value.c_str()); }
				printf("\n");
			}
		for (int i = 5; i < argc; ++i)
		{
			if (std::strchr(argv[i], ':')) continue;
			reads = bytes = 0;
			auto const start = std::chrono::steady_clock::now();
			auto const found = guide.Find(argv[i], center, 5);
			printf("  \"%s\": %.1f ms, %zu reads, %zu KB\n", argv[i], std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count(), reads, bytes >> 10);
			for (auto const& f : found)
			{
				auto const d = f.kind == "road" ? std::nullopt : guide.Lookup(f.at, f.name);
				printf("    %s (%s, %s)%s%s %s %s %s %s\n", f.name.c_str(), f.kind.c_str(), f.town.c_str(), d ? " " : "", d ? d->street.c_str() : "", d ? d->number.c_str() : "", d ? d->hours.c_str() : "", d ? d->phone.c_str() : "", d ? d->website.c_str() : "");
			}
		}
	}
	for (int i = 5; i < argc; ++i) if (std::strchr(argv[i], ':')) Drive(made, argv[i], roadBytes);
	if (catalog.empty()) { std::cerr << "the list has no region of " << argv[3] << '\n'; return 1; }
	std::ofstream(folder + "/regions.json", std::ios::binary) << "[" << catalog << "]\n";
}
catch (std::exception const& e) { std::cerr << "failed: " << e.what() << '\n'; return 1; }
