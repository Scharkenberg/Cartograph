// Measures what one region needs for routing and search. An experiment, not part of the app.
#include <osmium/handler.hpp>
#include <osmium/handler/node_locations_for_ways.hpp>
#include <osmium/index/map/sparse_mem_array.hpp>
#include <osmium/io/pbf_input.hpp>
#include <osmium/visitor.hpp>
#include <zlib.h>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <queue>
#include <string>
#include <tuple>
#include <unordered_map>
#include <vector>
using namespace std;
using Bytes = vector<uint8_t>;
static void U(Bytes& b, uint64_t v) { while (v > 127) { b.push_back(uint8_t(v) | 128); v >>= 7; } b.push_back(uint8_t(v)); }
static void S(Bytes& b, int64_t v) { U(b, (uint64_t(v) << 1) ^ uint64_t(v >> 63)); }
static void T(Bytes& b, string const& s) { U(b, s.size()); b.insert(b.end(), s.begin(), s.end()); }
static size_t Report(char const* name, Bytes const& b) {
	size_t packed = 0; vector<uint8_t> out(compressBound(65536));
	for (size_t i = 0; i < b.size(); i += 65536) { uLongf n = out.size(); compress2(out.data(), &n, b.data() + i, min<size_t>(65536, b.size() - i), 9); packed += n; }
	printf("RESULT %-24s raw %7.1f MB, deflated in 64 KB blocks %7.1f MB\n", name, b.size() / 1e6, packed / 1e6); return packed;
}
struct Class { char const* name; double kmh; bool car; };
static Class const classes[] = { {"motorway",115,1},{"motorway_link",60,1},{"trunk",90,1},{"trunk_link",50,1},{"primary",65,1},{"primary_link",40,1},{"secondary",60,1},{"secondary_link",40,1},{"tertiary",50,1},{"tertiary_link",35,1},{"unclassified",40,1},{"residential",28,1},{"living_street",10,1},{"service",15,1},{"track",10,0},{"path",5,0},{"footway",5,0},{"cycleway",15,0},{"pedestrian",5,0},{"steps",2,0},{"bridleway",5,0} };
static int ClassOf(char const* v) { if (v) for (size_t i = 0; i < size(classes); ++i) if (!strcmp(v, classes[i].name)) return int(i); return -1; }
struct Uses : osmium::handler::Handler {
	unordered_map<int64_t, uint8_t> uses;
	void way(osmium::Way const& w) { if (ClassOf(w.tags()["highway"]) < 0) return; auto const& n = w.nodes(); for (size_t i = 0; i < n.size(); ++i) { auto& u = uses[n[i].ref()]; u = uint8_t(min(3, u + ((i == 0 || i + 1 == n.size()) ? 2 : 1))); } }
};
struct P { int32_t x, y; };
struct Edge { uint32_t a, b; float m; uint8_t cls; int8_t dir; uint32_t name; vector<P> mid; };
struct Read : osmium::handler::Handler {
	Uses& u; explicit Read(Uses& x) : u(x) {}
	unordered_map<int64_t, uint32_t> ids; vector<P> nodes; vector<Edge> edges; map<string, uint32_t> names;
	map<tuple<string, string, string>, vector<pair<string, P>>> addresses; size_t addressCount{}; vector<tuple<string, string, P>> pois;
	static P At(osmium::Location l) { return { int32_t(lround(l.lon() * 1e5)), int32_t(lround(l.lat() * 1e5)) }; }
	void Tags(osmium::TagList const& t, osmium::Location l) {
		if (!l.valid()) return;
		if (auto const h = t["addr:housenumber"]) { auto const s = t["addr:street"]; auto const p = t["addr:place"]; if (s || p) { auto g = [&](char const* k) { auto v = t[k]; return string(v ? v : ""); }; addresses[{ g("addr:city"), g("addr:postcode"), s ? s : p }].push_back({ h, At(l) }); ++addressCount; } }
		if (auto const n = t["name"]) for (char const* k : { "amenity", "shop", "tourism", "leisure", "historic", "railway", "public_transport", "place", "office", "natural", "craft" }) if (auto const v = t[k]) { pois.push_back({ n, string(k) + "=" + v, At(l) }); break; }
	}
	void node(osmium::Node const& n) { if (!n.tags().empty()) Tags(n.tags(), n.location()); }
	void way(osmium::Way const& w) {
		auto const& n = w.nodes(); if (n.empty()) return;
		int const c = ClassOf(w.tags()["highway"]);
		if (c < 0) { Tags(w.tags(), n[0].location()); return; }
		if (n.size() < 2) return;
		auto const one = w.tags()["oneway"]; auto const j = w.tags()["junction"];
		int8_t const dir = one && !strcmp(one, "-1") ? -1 : (one && !strcmp(one, "yes")) || (j && !strcmp(j, "roundabout")) || c == 0 ? 1 : 0;
		auto const nm = w.tags()["name"]; auto const rf = w.tags()["ref"];
		uint32_t const id = names.try_emplace(nm ? nm : rf ? rf : "", names.size()).first->second;
		uint32_t from = 0; bool open = false; double m = 0; vector<P> mid; osmium::Location last;
		for (auto const& r : n) {
			if (!r.location().valid()) { open = false; continue; }
			P const p = At(r.location());
			if (open) { double const k = cos(p.y * 1e-5 * M_PI / 180); m += hypot((r.location().lon() - last.lon()) * k, r.location().lat() - last.lat()) * 111320; }
			last = r.location();
			if (u.uses[r.ref()] >= 2) {
				auto const [it, fresh] = ids.try_emplace(r.ref(), nodes.size()); if (fresh) nodes.push_back(p);
				if (open) edges.push_back({ from, it->second, float(m), uint8_t(c), dir, id, mid });
				from = it->second; open = true; m = 0; mid.clear();
			} else if (open) mid.push_back(p);
		}
	}
};
static uint64_t Spread(uint64_t v) { v &= 0xffffffff; v = (v | v << 16) & 0x0000ffff0000ffffull; v = (v | v << 8) & 0x00ff00ff00ff00ffull; v = (v | v << 4) & 0x0f0f0f0f0f0f0f0full; v = (v | v << 2) & 0x3333333333333333ull; return (v | v << 1) & 0x5555555555555555ull; }
static uint64_t Morton(P p) { return Spread(uint32_t(p.x + 18000000)) | Spread(uint32_t(p.y + 9000000)) << 1; }
int main(int, char** v) {
	osmium::io::File const file{ v[1] }; Uses uses;
	{ osmium::io::Reader r{ file, osmium::osm_entity_bits::way }; osmium::apply(r, uses); r.close(); }
	Read d{ uses };
	{ using Index = osmium::index::map::SparseMemArray<osmium::unsigned_object_id_type, osmium::Location>; Index index; osmium::handler::NodeLocationsForWays<Index> where{ index }; where.ignore_errors();
	  osmium::io::Reader r{ file, osmium::osm_entity_bits::node | osmium::osm_entity_bits::way }; osmium::apply(r, where, d); r.close(); }
	size_t const N = d.nodes.size(); vector<uint32_t> order(N), rank(N); for (size_t i = 0; i < N; ++i) order[i] = uint32_t(i);
	sort(order.begin(), order.end(), [&](uint32_t a, uint32_t b) { return Morton(d.nodes[a]) < Morton(d.nodes[b]); });
	vector<P> at(N); for (size_t i = 0; i < N; ++i) { rank[order[i]] = uint32_t(i); at[i] = d.nodes[order[i]]; }
	for (auto& e : d.edges) { e.a = rank[e.a]; e.b = rank[e.b]; }
	sort(d.edges.begin(), d.edges.end(), [](Edge const& a, Edge const& b) { return tie(a.a, a.b) < tie(b.a, b.b); });
	size_t mid = 0; for (auto const& e : d.edges) mid += e.mid.size();
	printf("RESULT junctions %zu, edges %zu, shape points %zu, road names %zu, addresses %zu on %zu streets, named places %zu\n", N, d.edges.size(), mid, d.names.size(), d.addressCount, d.addresses.size(), d.pois.size());
	Bytes graph, shape, names, addr, poi; P l{}; size_t k = 0;
	for (uint32_t i = 0; i < N; ++i) { S(graph, at[i].x - l.x); S(graph, at[i].y - l.y); l = at[i]; size_t c = k; while (c < d.edges.size() && d.edges[c].a == i) ++c; U(graph, c - k); uint32_t ln = 0;
		for (; k < c; ++k) { auto const& e = d.edges[k]; S(graph, int64_t(e.b) - i); U(graph, uint64_t(e.m + .5)); graph.push_back(uint8_t(e.cls | (e.dir + 1) << 5)); S(graph, int64_t(e.name) - ln); ln = e.name; U(shape, e.mid.size()); P q = at[i]; for (P p : e.mid) { S(shape, p.x - q.x); S(shape, p.y - q.y); q = p; } } }
	for (auto const& [n, id] : d.names) T(names, n);
	string city, post;
	for (auto& [key, list] : d.addresses) { auto const& [c, p, s] = key; T(addr, c == city ? "" : c); T(addr, p == post ? "" : p); T(addr, s); city = c; post = p;
		sort(list.begin(), list.end(), [](auto const& a, auto const& b) { return make_pair(a.first.size(), a.first) < make_pair(b.first.size(), b.first); });
		U(addr, list.size()); P q{}; for (auto const& [h, a] : list) { T(addr, h); S(addr, a.x - q.x); S(addr, a.y - q.y); q = a; } }
	sort(d.pois.begin(), d.pois.end(), [](auto const& a, auto const& b) { return get<0>(a) < get<0>(b); }); map<string, int> kinds;
	for (auto const& [n, t, p] : d.pois) { T(poi, n); U(poi, kinds.try_emplace(t, kinds.size()).first->second); S(poi, p.x); S(poi, p.y); }
	size_t const routing = Report("roads: graph", graph) + Report("roads: shapes", shape) + Report("roads: names", names), search = Report("search: addresses", addr) + Report("search: named places", poi);
	printf("RESULT roads total %.1f MB, search total %.1f MB\n", routing / 1e6, search / 1e6);
	// Car routes with plain A*, without any shortcuts.
	struct Arc { uint32_t to; float s; }; vector<uint32_t> first(N + 1); vector<Arc> arcs;
	{ vector<tuple<uint32_t, uint32_t, float>> all; for (auto const& e : d.edges) if (classes[e.cls].car) { float const s = float(e.m / (classes[e.cls].kmh / 3.6)); if (e.dir >= 0) all.push_back({ e.a, e.b, s }); if (e.dir <= 0) all.push_back({ e.b, e.a, s }); }
	  sort(all.begin(), all.end()); for (auto const& [a, b, s] : all) { ++first[a + 1]; arcs.push_back({ b, s }); } for (size_t i = 0; i < N; ++i) first[i + 1] += first[i]; }
	auto nearest = [&](double lat, double lon) { uint32_t best = 0; double bd = 1e18; for (uint32_t i = 0; i < N; ++i) if (first[i + 1] - first[i] > 2) { double const dd = hypot((at[i].x - lon * 1e5) * .63, at[i].y - lat * 1e5); if (dd < bd) bd = dd, best = i; } return best; };
	struct Trip { char const* name; double a, b, c, d; };
	for (Trip t : { Trip{ "across Dresden", 51.03, 13.68, 51.09, 13.83 }, Trip{ "Dresden to Leipzig", 51.0504, 13.7373, 51.3397, 12.3731 }, Trip{ "Plauen to Goerlitz", 50.4973, 12.1378, 51.1528, 14.9872 } }) {
		uint32_t const from = nearest(t.a, t.b), to = nearest(t.c, t.d); auto const start = chrono::steady_clock::now();
		auto guess = [&](uint32_t i) { double const c = cos(at[i].y * 1e-5 * M_PI / 180); return float(hypot((at[i].x - at[to].x) * c, at[i].y - at[to].y) * 1.1132 / (115 / 3.6) * .99); };
		unordered_map<uint32_t, float> best; unordered_map<uint32_t, bool> done; priority_queue<pair<float, uint32_t>, vector<pair<float, uint32_t>>, greater<>> q; best[from] = 0; q.push({ guess(from), from }); float total = -1;
		while (!q.empty()) { uint32_t const i = q.top().second; q.pop(); if (!done.try_emplace(i, true).second) continue; if (i == to) { total = best[i]; break; } float const g = best[i];
			for (uint32_t a = first[i]; a < first[i + 1]; ++a) { float const n = g + arcs[a].s; auto const [it, fresh] = best.try_emplace(arcs[a].to, n); if (fresh || n < it->second) { it->second = n; q.push({ n + guess(arcs[a].to), arcs[a].to }); } } }
		printf("RESULT route %-20s %5.0f min, looked at %zu junctions, %.0f ms on the runner\n", t.name, total / 60, done.size(), chrono::duration<double, milli>(chrono::steady_clock::now() - start).count());
	}
}
