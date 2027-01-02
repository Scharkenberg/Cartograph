// Tests of the map core, for any compiler: a tile made here is read, turned into shapes, and drawn in software with the
// same arithmetic as the shaders. With a path as argument the pictures are written there.
#include "../src/Cartograph.Maps/core/Transit.h"
#include "../src/Cartograph.Maps/core/Cover.h"
#include "../src/Cartograph.Maps/core/Guidance.h"
#include "../src/Cartograph.Maps/core/Index.h"
#include "../src/Cartograph.Maps/core/Labels.h"
#include "../src/Cartograph.Maps/core/Places.h"
#include "../src/Cartograph.Maps/core/Region.h"
#include "../src/Cartograph.App/Gpx.h"
#include "../src/Cartograph.App/Points.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iostream>
#include <iterator>
#include <random>

using namespace carto;

#define CHECK(x) do { if (!(x)) { std::cerr << __FILE__ << ":" << __LINE__ << " failed: " #x "\n"; std::exit(1); } } while (0)

// ---- writing tiles ----
using Bytes = std::vector<uint8_t>;
void Num(Bytes& b, uint64_t v) { while (v > 127) { b.push_back(uint8_t(v | 128)); v >>= 7; } b.push_back(uint8_t(v)); }
void Field(Bytes& b, int f, Bytes const& v) { Num(b, uint64_t(f) << 3 | 2); Num(b, v.size()); b.insert(b.end(), v.begin(), v.end()); }
void Field(Bytes& b, int f, std::string const& v) { Field(b, f, Bytes(v.begin(), v.end())); }
uint64_t Zig(int v) { return uint64_t(uint32_t(v << 1) ^ uint32_t(v >> 31)); }
using Path = std::vector<std::array<int, 2>>;

struct Layer
{
	Bytes features;
	std::vector<std::string> keys, values;
	static size_t Index(std::vector<std::string>& list, std::string const& v)
	{
		auto it = std::find(list.begin(), list.end(), v);
		return it == list.end() ? (list.push_back(v), list.size() - 1) : size_t(it - list.begin());
	}
	void Add(int type, std::vector<Path> const& parts, std::vector<std::pair<std::string, std::string>> const& tags)
	{
		Bytes f, t, g;
		for (auto const& [k, v] : tags) { Num(t, Index(keys, k)); Num(t, Index(values, v)); }
		int x = 0, y = 0;
		auto const to = [&](auto const& p) { Num(g, Zig(p[0] - x)); Num(g, Zig(p[1] - y)); x = p[0]; y = p[1]; };
		for (auto const& p : parts)
		{
			Num(g, 1 | 1 << 3);
			to(p[0]);
			if (p.size() > 1) { Num(g, 2 | (p.size() - 1) << 3); for (size_t i = 1; i < p.size(); ++i) to(p[i]); }
			if (type == 3) Num(g, 7 | 1 << 3);
		}
		Field(f, 2, t); Num(f, 3 << 3); Num(f, uint64_t(type)); Field(f, 4, g);
		Field(features, 2, f);
	}
	void Write(Bytes& tile, std::string const& name)
	{
		Bytes b;
		Field(b, 1, name);
		b.insert(b.end(), features.begin(), features.end());
		for (auto const& k : keys) Field(b, 3, k);
		for (auto const& v : values) { Bytes s; Field(s, 1, v); Field(b, 4, s); }
		Num(b, 5 << 3); Num(b, 4096);
		Field(tile, 3, b);
	}
};

Path Rect(int x0, int y0, int x1, int y1, bool hole = false)
{
	Path p{ { x0, y0 }, { x1, y0 }, { x1, y1 }, { x0, y1 } };
	if (hole) std::reverse(p.begin(), p.end());
	return p;
}

Bytes City()
{
	Bytes tile;
	Layer water, green, building, road, name, place, poi;
	Path bank{ { -80, 2300 }, { 900, 2100 }, { 1800, 2500 }, { 2900, 2450 }, { 4200, 2000 }, { 4200, 2400 }, { 2900, 2850 }, { 1800, 2900 }, { 900, 2500 }, { -80, 2700 } };
	water.Add(3, { bank, Rect(2000, 2600, 2400, 2750, true) }, { { "class", "river" } });
	green.Add(3, { Rect(300, 300, 1100, 1000) }, { { "class", "grass" } });
	for (int y = 100; y < 4000; y += 220) for (int x = 1300; x < 4000; x += 220)
		if (y < 1700 || y > 3100) building.Add(3, { Rect(x, y, x + 120, y + 140), Rect(x + 40, y + 40, x + 80, y + 90, true) }, {});
	for (int i = 0; i < 8; ++i)
	{
		Path const way{ { -80, 60 + i * 560 }, { 2000, 80 + i * 560 }, { 4180, 40 + i * 560 } };
		road.Add(2, { way }, { { "class", "minor" } });
		name.Add(2, { way }, { { "class", "minor" }, { "name", "Street " + std::to_string(i) } });
	}
	Path const main{ { 600, -80 }, { 700, 1500 }, { 1500, 2400 }, { 1500, 4180 } };
	road.Add(2, { main, { { 700, 1500 }, { 4180, 1400 } } }, { { "class", "primary" } });
	road.Add(2, { { { 3600, -80 }, { 3600, 2000 }, { 2600, 2100 }, { 3600, 2300 }, { 3600, 4180 } } }, { { "class", "motorway" } });
	name.Add(2, { main }, { { "class", "primary" }, { "name", "Main Street" } });
	place.Add(1, { { { 2048, 2048 } } }, { { "class", "city" }, { "name", "Testville" } });
	place.Add(1, { { { 4096, 10 } } }, { { "class", "town" }, { "name", "Elsewhere" } });
	poi.Add(1, { { { 1000, 1000 } } }, { { "class", "cafe" }, { "subclass", "cafe" }, { "name", "Caf\u00E9 Gr\u00FCn" } });
	poi.Add(1, { { { 3000, 1200 } } }, { { "class", "toilets" }, { "subclass", "toilets" } });
	poi.Add(1, { { { 3000, 3000 } } }, { { "class", "bench" } });                            // nothing to say about it
	poi.Add(1, { { { 5000, 3000 } } }, { { "class", "cafe" }, { "name", "Next door" } });    // the neighbor's
	poi.Write(tile, "poi");
	water.Write(tile, "water"); building.Write(tile, "building"); green.Write(tile, "landcover");
	road.Write(tile, "transportation"); name.Write(tile, "transportation_name"); place.Write(tile, "place");
	return tile;
}

// ---- drawing ----
struct Picture
{
	int w, h;
	std::vector<Color> px;
	Picture(int w, int h, Color c) : w(w), h(h), px(size_t(w * h), c) {}

	struct Corner { double x, y, w, u, v; };
	template <class F> void Triangle(Corner a, Corner b, Corner c, F const& shade)
	{
		if (a.w <= 0 || b.w <= 0 || c.w <= 0) return;
		for (auto* p : { &a, &b, &c }) { p->x = (p->x / p->w + 1) * w / 2; p->y = (1 - p->y / p->w) * h / 2; }
		double const area = (b.x - a.x) * (c.y - a.y) - (c.x - a.x) * (b.y - a.y);
		if (std::abs(area) < 1e-9) return;
		auto const weights = [&](double x, double y) {
			double const k = ((x - a.x) * (c.y - a.y) - (c.x - a.x) * (y - a.y)) / area, l = ((b.x - a.x) * (y - a.y) - (x - a.x) * (b.y - a.y)) / area;
			return std::array<double, 3>{ 1 - k - l, k, l };
		};
		auto const uv = [&](double x, double y) {
			auto const k = weights(x, y);
			double const q = k[0] / a.w + k[1] / b.w + k[2] / c.w;
			return Point{ (k[0] * a.u / a.w + k[1] * b.u / b.w + k[2] * c.u / c.w) / q, (k[0] * a.v / a.w + k[1] * b.v / b.w + k[2] * c.v / c.w) / q };
		};
		int const x0 = int(std::max(0.0, std::min({ a.x, b.x, c.x }))), x1 = int(std::min(w - 1.0, std::max({ a.x, b.x, c.x })));
		int const y0 = int(std::max(0.0, std::min({ a.y, b.y, c.y }))), y1 = int(std::min(h - 1.0, std::max({ a.y, b.y, c.y })));
		for (int y = y0; y <= y1; ++y) for (int x = x0; x <= x1; ++x)
		{
			auto const k = weights(x + 0.5, y + 0.5);
			if (k[0] < 0 || k[1] < 0 || k[2] < 0) continue;
			Color const s = shade(uv, x + 0.5, y + 0.5);
			Color& d = px[size_t(y * w + x)];
			d = { d.r + (s.r - d.r) * s.a, d.g + (s.g - d.g) * s.a, d.b + (s.b - d.b) * s.a, 1 };
		}
	}
	void Save(std::string const& path) const
	{
		std::ofstream f(path, std::ios::binary);
		f << "P6\n" << w << " " << h << "\n255\n";
		for (auto const& c : px) for (float const v : { c.r, c.g, c.b }) f.put(char(uint8_t(v * 255 + 0.5f)));
	}
};

struct Boxes : Shaper
{
	std::unordered_map<std::string, Shape> shapes;
	Shape const& Get(std::string const& text, bool, bool) override
	{
		auto& s = shapes[text];
		if (s.glyphs.empty())
		{
			s.width = 0.55f * text.size(); s.height = 1.2f;
			for (size_t i = 0; i < text.size(); ++i) s.glyphs.push_back({ 0.55f * i - s.width / 2, -0.35f, 0.45f, 0.7f, 0, 0, 1, 1 });
		}
		return s;
	}
};

Picture Draw(Camera const& cam, std::vector<NamedTile> const& tiles, bool dark, LabelSet const& labels)
{
	Theme const& theme = GetTheme(dark);
	Picture pic(int(cam.width), int(cam.height), theme.land);
	auto const corner = [](Mat3 const& m, double x, double y, double u, double v) {
		return Picture::Corner{ m.m[0] * x + m.m[1] * y + m.m[2], m.m[3] * x + m.m[4] * y + m.m[5], m.m[6] * x + m.m[7] * y + m.m[8], u, v };
	};
	auto const pass = [&](Line line, Color color, double width) {
		for (auto const& t : tiles)
		{
			Mat3 const m = cam.TileToClip(t.id.z, t.id.x, t.id.y);
			double const half = width * cam.dpi / 2 * 4096 * std::exp2(t.id.z) / cam.Scale();
			for (auto const& b : t.mesh->batches)
			{
				if (b.line != line) continue;
				for (uint32_t i = 0; i < b.indexCount; i += 3)
				{
					Picture::Corner c[3];
					Vertex const* v{};
					for (int k = 0; k < 3; ++k)
					{
						v = &t.mesh->vertices[b.baseVertex + t.mesh->indices[b.firstIndex + i + k]];
						auto const un = [](uint8_t q) { return (q - 128) / 63.0; };
						c[k] = line <= Line::Buildings ? corner(m, v->x, v->y, 0, 0) : corner(m, v->x + un(v->a) * half, v->y + un(v->b) * half, un(v->c), un(v->d));
					}
					if (line <= Line::Buildings) { Color const f = theme.fills[v->a]; pic.Triangle(c[0], c[1], c[2], [&](auto const&, double, double) { return f; }); }
					else pic.Triangle(c[0], c[1], c[2], [&](auto const& uv, double x, double y) {
						auto const d = [&](double px, double py) { Point const p = uv(px, py); return std::hypot(p.x, p.y); };
						double const at = d(x, y), step = std::abs(d(x + 1, y) - at) + std::abs(d(x, y + 1) - at);
						Color s = color;
						s.a = float(std::clamp((1 - at) / std::max(step, 1e-6), 0.0, 1.0));
						return s;
					});
				}
			}
		}
	};
	pass(Line::None, {}, 0);
	pass(Line::Buildings, {}, 0);
	LinePasses passes;
	for (size_t i = 0, n = GetLinePasses(theme, cam.zoom, passes); i < n; ++i) pass(passes[i].line, passes[i].color, passes[i].width);

	Mat3 m = cam.PlaneToClip();
	double const k = std::exp2(cam.zoom - labels.zoom), turn = cam.bearing - labels.bearing;
	for (size_t i = 0; i + 3 < labels.vertices.size(); i += 4)
	{
		Picture::Corner c[4];
		for (int q = 0; q < 4; ++q)
		{
			auto const& v = labels.vertices[i + q];
			double const cs = v.turns ? std::cos(turn) : 1, sn = v.turns ? -std::sin(turn) : 0;
			c[q] = corner(m, v.ax * k + (labels.center.x - cam.center.x) * cam.Scale(), v.ay * k + (labels.center.y - cam.center.y) * cam.Scale(), 0, 0);
			c[q].x += (v.ox * cs - v.oy * sn) * 2 / cam.width * c[q].w;
			c[q].y -= (v.ox * sn + v.oy * cs) * 2 / cam.height * c[q].w;
		}
		Color const color = theme.text;
		auto const ink = [&](auto const&, double, double) { return color; };
		pic.Triangle(c[0], c[1], c[2], ink);
		pic.Triangle(c[2], c[1], c[3], ink);
	}
	return pic;
}

double FillArea(TileMesh const& m, Fill fill)
{
	double a = 0;
	for (auto const& b : m.batches) if (b.line <= Line::Platforms) for (uint32_t i = 0; i < b.indexCount; i += 3)
	{
		Vertex const* v[3];
		for (int k = 0; k < 3; ++k) v[k] = &m.vertices[b.baseVertex + m.indices[b.firstIndex + i + k]];
		if (v[0]->a == uint8_t(fill)) a += std::abs(double(v[1]->x - v[0]->x) * (v[2]->y - v[0]->y) - double(v[2]->x - v[0]->x) * (v[1]->y - v[0]->y)) / 2;
	}
	return a;
}

// ---- tracks ----
void TestTracks()
{
	std::string text = GpxHead("Bastei & back");
	text += GpxPart;
	for (int i = 0; i <= 100; ++i) text += GpxPoint({ 50.96 + i * 0.0001, 14.07, 120.0 + i + (i & 1 ? 2 : -2), 1798885800 + i * 10 });
	auto const whole = ReadGpx(Closed(text));
	auto const cut = ReadGpx(Closed(text + "<trkpt lat=\"50.9")); // the app was ended while it wrote
	CHECK(whole.name == "Bastei & back" && whole.parts.size() == 1 && whole.parts[0].size() == 101 && cut.parts[0].size() == 101);
	CHECK(whole.parts[0][100].time == 1798886800);
	auto const sums = SumOf(whole);
	CHECK(std::abs(sums.meters - 1112) < 2 && sums.seconds == 1000 && sums.climb > 90 && sums.climb < 105 && sums.descent == 0);
	CHECK(Thinned(whole.parts[0], 3).size() == 2 && HeightsOf(whole, 50).size() == 50);
	Gpx back = whole; // there and back: the same place is passed twice
	back.parts[0].insert(back.parts[0].end(), whole.parts[0].rbegin(), whole.parts[0].rend());
	CHECK(std::abs(PlaceOn(back, { 50.962, 14.07 }, 200).done - 222) < 2 && std::abs(PlaceOn(back, { 50.962, 14.07 }, 1900).done - 2002) < 3);
	CHECK(std::abs(PlaceOn(back, { 50.962, 14.071 }, 0).off - 70) < 2);
	auto const other = ReadGpx("<gpx><wpt lon='14.1' lat='50.9'><name>Hut</name></wpt><rte><rtept lat='50.9' lon='14'/><rtept lat='51' lon='14'><time>2027-01-02T09:00:00+01:00</time></rtept></rte></gpx>");
	auto const places = ReadGpx(GpxOf({ { "Home & garden", "", 51.05, 13.74 }, { "Zwinger", "museum", 51.0531, 13.7337 } })).places;
	CHECK(places.size() == 2 && places[0].name == "Home & garden" && places[1].kind == "museum" && places[1].longitude == 13.7337);
	CHECK(other.places.size() == 1 && other.places[0].name == "Hut" && other.parts[0].size() == 2 && other.parts[0][1].time == 1798876800);
}

// ---- coordinates ----
void TestTrainStops()
{
	CHECK(TrainStop("Prösen, Ost Bhf") == "Prösen Ost" && TrainStop("Weißwasser Bahnhof") == "Weißwasser" && TrainStop("Bahnhof") == "Bahnhof");
	CHECK(TrainStop("Großenhain, Cottbuser Bahnhof") == "Großenhain Cottbuser Bahnhof" && TrainStop("Dresden Hauptbahnhof") == "Dresden Hauptbahnhof");
}

void TestCoordinates()
{
	for (auto const* text : { L"51.05, 13.74", L"51.05 13.74", L"51.05\u00B0 N, 13.74\u00B0 E", L"51\u00B0 3' 0\" N 13\u00B0 44' 24\" O", L"E 13.74 N 51.05", L"geo:51.05,13.74?z=17",
		L"https://www.google.com/maps/place/Zwinger/@50.9,13.5,17z/data=!3d51.05!4d13.74", L"https://maps.google.com/?q=51.05%2C13.74", L"https://www.openstreetmap.org/?mlat=51.05&mlon=13.74#map=17/50/13", L"https://www.openstreetmap.org/#map=17/51.05/13.74" })
	{
		auto const at = ReadCoordinates(text);
		CHECK(at && std::abs(at->first - 51.05) < 1e-4 && std::abs(at->second - 13.74) < 1e-4);
	}
	auto const south = ReadCoordinates(L"33.8688 S 151.2093 E");
	CHECK(south && south->first < 0 && south->second > 0);
	for (auto const* text : { L"", L"12", L"Hauptstr. 12 3", L"95.0, 13.0", L"https://example.com/12", L"1 2 3 4" }) CHECK(!ReadCoordinates(text));
}

int main(int argc, char** argv)
{
	TestTracks();
	TestTrainStops();
	TestCoordinates();
	std::string const out = argc > 1 ? argv[1] : "";

	// A region: every tile has its own place in the file, and packed tiles come out whole.
	{
		RegionPlan const plan({ 51, 13.5, 51.2, 14 }, 14);
		for (uint32_t i = 0; i < plan.count; ++i) CHECK(plan.Find(plan.At(i)) == i);
		CHECK(!plan.Find({ 14, 0, 0 }) && !plan.Find({ 15, 0, 0 }));
		Bytes zipped{ 31, 139, 8, 0, 0, 0, 0, 0, 2, 255, 37, 148, 203, 1, 195, 48, 8, 67, 87, 201, 8, 230, 103, 240, 254, 139, 85, 143, 94, 26, 55, 1, 44, 36, 193, 249, 236, 203, 239, 125, 118, 63, 175, 47, 238, 151, 239, 187, 249, 141, 125, 118, 206, 103, 174, 103, 166, 190, 42, 226, 41, 68, 49, 94, 122, 206, 251, 194, 83, 241, 202, 86, 92, 166, 158, 147, 95, 249, 251, 170, 239, 119, 21, 119, 245, 108, 253, 111, 189, 31, 125, 127, 138, 123, 151, 186, 74, 180, 163, 10, 102, 42, 101, 212, 52, 87, 113, 11, 110, 73, 174, 43, 238, 189, 0, 184, 32, 105, 33, 178, 73, 48, 8, 161, 31, 80, 24, 136, 253, 188, 207, 227, 228, 231, 121, 76, 200, 148, 225, 151, 83, 243, 110, 248, 250, 20, 23, 100, 132, 234, 3, 90, 200, 67, 245, 34, 85, 57, 184, 35, 90, 183, 197, 232, 222, 120, 66, 144, 71, 88, 18, 84, 25, 194, 151, 41, 164, 121, 133, 57, 155, 110, 105, 163, 142, 250, 41, 163, 225, 160, 99, 125, 249, 138, 158, 171, 57, 61, 189, 187, 71, 95, 149, 101, 98, 83, 25, 183, 148, 123, 91, 85, 238, 168, 94, 159, 130, 28, 101, 180, 238, 252, 186, 116, 111, 183, 16, 244, 19, 150, 129, 250, 113, 225, 155, 68, 139, 43, 204, 51, 66, 255, 232, 67, 17, 58, 9, 165, 216, 84, 151, 111, 206, 106, 5, 89, 199, 247, 156, 7, 130, 175, 34, 68, 179, 130, 205, 200, 51, 243, 224, 156, 240, 104, 23, 74, 109, 96, 215, 255, 74, 7, 156, 123, 65, 191, 55, 74, 248, 91, 81, 86, 159, 200, 90, 129, 80, 45, 30, 2, 166, 221, 245, 6, 185, 66, 201, 121, 6, 233, 148, 167, 223, 16, 17, 182, 156, 88, 13, 231, 187, 239, 111, 16, 115, 55, 254, 66, 165, 245, 214, 233, 164, 102, 111, 253, 126, 220, 53, 123, 175, 68, 231, 188, 120, 222, 1, 219, 91, 156, 111, 205, 241, 192, 175, 158, 213, 139, 31, 250, 242, 211, 24, 196, 254, 14, 9, 44, 98, 240, 224, 36, 203, 46, 240, 227, 127, 155, 56, 188, 121, 24, 239, 35, 215, 71, 77, 124, 110, 110, 6, 117, 18, 230, 229, 24, 234, 23, 122, 200, 251, 228, 22, 42, 185, 212, 213, 251, 139, 118, 46, 224, 138, 95, 69, 189, 139, 9, 105, 116, 118, 117, 129, 17, 81, 95, 51, 67, 238, 195, 19, 254, 74, 60, 136, 96, 113, 34, 115, 54, 22, 133, 171, 56, 143, 179, 225, 42, 161, 87, 76, 56, 94, 147, 109, 49, 170, 227, 192, 8, 99, 242, 2, 95, 70, 168, 180, 172, 204, 189, 146, 232, 113, 198, 195, 81, 129, 157, 107, 157, 125, 209, 87, 150, 95, 191, 15, 214, 239, 157, 130, 190, 12, 196, 236, 108, 104, 64, 57, 51, 49, 146, 247, 236, 40, 156, 157, 109, 166, 251, 228, 158, 71, 239, 211, 152, 57, 196, 103, 72, 200, 149, 114, 172, 13, 103, 62, 51, 92, 245, 245, 95, 119, 105, 39, 236, 102, 96, 150, 165, 141, 240, 100, 49, 225, 89, 205, 128, 221, 157, 176, 123, 25, 177, 102, 27, 100, 215, 14, 25, 59, 66, 187, 132, 220, 97, 111, 228, 83, 105, 253, 178, 75, 234, 24, 3, 182, 92, 149, 29, 206, 182, 59, 71, 86, 96, 251, 176, 135, 244, 159, 17, 13, 118, 83, 197, 168, 102, 37, 251, 74, 83, 170, 187, 170, 184, 87, 10, 61, 70, 150, 189, 86, 114, 163, 98, 154, 93, 167, 221, 69, 238, 104, 108, 244, 91, 234, 165, 100, 28, 197, 60, 65, 215, 76, 211, 239, 61, 165, 222, 33, 85, 83, 110, 90, 5, 26, 243, 35, 126, 238, 250, 234, 198, 158, 99, 223, 231, 198, 228, 198, 215, 230, 214, 214, 185, 212, 164, 117, 197, 52, 119, 221, 189, 87, 172, 9, 3, 18, 233, 253, 3, 155, 80, 178, 30, 206, 110, 138, 3, 126, 193, 100, 127, 24, 125, 181, 211, 99, 111, 191, 29, 244, 174, 109, 34, 30, 58, 225, 164, 11, 126, 122, 103, 80, 190, 225, 124, 119, 31, 55, 124, 118, 195, 109, 47, 207, 61, 112, 174, 177, 83, 205, 57, 104, 49, 7, 93, 102, 119, 243, 24, 122, 141, 163, 221, 56, 58, 78, 160, 233, 172, 190, 218, 80, 236, 169, 66, 247, 41, 60, 32, 248, 234, 113, 154, 126, 53, 184, 234, 125, 6, 207, 204, 224, 159, 121, 120, 233, 7, 236, 176, 2, 172, 118, 6, 0, 0 };
		std::string expected;
		for (int i = 0; i < 300; ++i) expected += std::to_string(i * i) + " ";
		auto const text = Unzip(zipped);
		CHECK(std::string(text.begin(), text.end()) == expected);
		zipped.resize(zipped.size() - 20);
		bool refused = false;
		try { Unzip(zipped); } catch (std::runtime_error const&) { refused = true; }
		CHECK(refused);
	}

	// The camera's two directions agree, also turned and tilted, and holding a point keeps it in place.
	Camera cam;
	cam.width = 480; cam.height = 800; cam.dpi = 1.25; cam.zoom = 14.6; cam.bearing = 0.7; cam.pitch = 0.9;
	cam.center = FromLatLon(51.05, 13.74);
	CHECK(std::abs(cam.center.x - 0.538167) < 1e-5 && std::abs(cam.center.y - 0.3349) < 1e-3);
	for (Point const s : { Point{ 0, 0 }, Point{ 479, 3 }, Point{ 240, 400 }, Point{ 100, 790 } })
	{
		Point const back = cam.ToScreen(cam.ToWorld(s));
		CHECK(std::hypot(back.x - s.x, back.y - s.y) < 1e-4);
	}
	{
		Point const held = cam.ToWorld({ 100, 600 });
		Camera moved = cam;
		moved.zoom += 1.3; moved.bearing -= 0.4;
		for (int i = 0; i < 3; ++i) moved.Hold(held, { 100, 600 });
		Point const s = moved.ToScreen(held);
		CHECK(std::hypot(s.x - 100, s.y - 600) < 0.01);
		// The matrix for the GPU says the same as ToScreen.
		Mat3 const m = cam.TileToClip(0, 0, 0);
		double const x = held.x * 4096, y = held.y * 4096, w = m.m[6] * x + m.m[7] * y + m.m[8];
		CHECK(std::abs(((m.m[0] * x + m.m[1] * y + m.m[2]) / w + 1) * 240 - 100) < 0.01);
		CHECK(std::abs((1 - (m.m[3] * x + m.m[4] * y + m.m[5]) / w) * 400 - 600) < 0.01);
	}

	// The tiles shown fill the view once, whatever is ready.
	std::mt19937 random(7);
	for (int round = 0; round < 300; ++round)
	{
		auto const pick = [&](double a, double b) { return std::uniform_real_distribution<>(a, b)(random); };
		Camera c = cam;
		c.zoom = pick(3, 19); c.bearing = pick(-3, 3); c.pitch = pick(0, Camera::MaxPitch);
		auto const all = FindCover(c, 14, [](TileId) { return true; });
		CHECK(all.wanted.size() == all.shown.size() && !all.wanted.empty() && all.wanted.size() < 60);
		// A region that ends at zoom 13: the network has the rest, and until it comes the stored tiles show.
		auto const depth = [](TileId t) { return t.z <= 13 ? 13 : 0; };
		auto const online = FindCover(c, 14, [](TileId) { return true; }, depth), offline = FindCover(c, 14, [](TileId t) { return t.z <= 13; }, depth);
		CHECK(online.shown == all.shown && !offline.shown.empty());
		for (auto const t : offline.shown) CHECK(t.z <= 13);
		auto const some = FindCover(c, 14, [&](TileId t) { return t.z == 0 || (t.Key() * 2654435761u >> 7) % 3 == 0; });
		for (auto const* cover : { &all, &some }) for (int i = 0; i < 40; ++i)
		{
			Point const p = c.ToWorld({ pick(1, 479), pick(1, 799) });
			int hits = 0;
			for (auto const t : cover->shown) { double const n = std::exp2(t.z); hits += int(p.x * n) == t.x && int(p.y * n) == t.y; }
			CHECK(hits == 1);
		}
	}

	// Shapes: areas survive cutting and triangulation, and every index is valid.
	Bytes const data = City();
	auto const mesh = std::make_shared<TileMesh>(BuildTile(data));
	CHECK(FillArea(*mesh, Fill::Green) == 800 * 700);
	int buildings = 0;
	for (int y = 100; y < 4000; y += 220) for (int x = 1300; x < 4000; x += 220) buildings += y < 1700 || y > 3100;
	CHECK(FillArea(*mesh, Fill::Building) == buildings * (120 * 140 - 40 * 50));
	// Roofs and walls enclose the houses, all with the front outside: else the volume would be another.
	TileMesh const solid = BuildTile(data, true);
	double volume = 0;
	for (auto const& b : solid.batches) if (b.line == Line::Walls) for (uint32_t i = 0; i < b.indexCount; i += 3)
	{
		double v[3][3];
		for (int k = 0; k < 3; ++k) { Vertex const& p = solid.vertices[b.baseVertex + solid.indices[b.firstIndex + i + k]]; v[k][0] = p.x; v[k][1] = p.y; v[k][2] = p.a + 256 * p.b; }
		for (int k = 0; k < 3; ++k) volume += v[0][k] * (v[1][(k + 1) % 3] * v[2][(k + 2) % 3] - v[1][(k + 2) % 3] * v[2][(k + 1) % 3]) / 6;
	}
	CHECK(std::abs(volume - FillArea(*mesh, Fill::Building) * 50) < 1);
	for (auto const& b : mesh->batches) for (uint32_t i = 0; i < b.indexCount; ++i) CHECK(b.baseVertex + mesh->indices[b.firstIndex + i] < mesh->vertices.size());
	for (auto const& v : mesh->vertices) CHECK(v.x >= -64 && v.x <= 4160 && v.y >= -64 && v.y <= 4160);
	CHECK(std::count_if(mesh->names.begin(), mesh->names.end(), [](auto const& n) { return n.kind == Text::Town; }) == 0);

	// The same things in the Protomaps schema, which CARTO uses.
	{
		Bytes tile;
		Layer water, landuse, building, road, place, poi, earth;
		earth.Add(3, { Rect(0, 0, 4096, 4096) }, { { "kind", "earth" } });
		water.Add(3, { Rect(0, 0, 500, 500) }, { { "kind", "lake" } });
		water.Add(2, { { { 0, 900 }, { 900, 900 } } }, { { "kind", "stream" }, { "name", "Brook" } });
		water.Add(1, { { { 250, 250 } } }, { { "kind", "lake" }, { "name", "Lake" } });
		landuse.Add(3, { Rect(1000, 0, 1500, 500) }, { { "kind", "forest" } });
		landuse.Add(3, { Rect(1000, 600, 1100, 700) }, { { "kind", "farmland" } });
		landuse.Add(3, { Rect(3000, 600, 3200, 610) }, { { "kind", "platform" } });
		building.Add(3, { Rect(2000, 0, 2100, 100) }, { { "kind", "building" } });
		building.Add(3, { Rect(2000, 0, 2050, 50) }, { { "kind", "building_part" } });
		building.Add(1, { { { 2050, 50 }, { 2060, 90 }, { -5, 90 } } }, { { "kind", "address" }, { "addr_housenumber", "12a" } });
		road.Add(2, { { { 0, 2000 }, { 4096, 2000 } } }, { { "kind", "major_road" }, { "kind_detail", "secondary_link" }, { "name", "Ring" }, { "ref", "B 6;B 173" } });
		road.Add(2, { { { 0, 3000 }, { 4096, 3000 } } }, { { "kind", "ferry" }, { "name", "Ferry" } });
		road.Add(2, { { { 3000, 3500 }, { 3040, 3500 } } }, { { "kind", "path" }, { "kind_detail", "steps" } });
		place.Add(1, { { { 2000, 2000 } } }, { { "kind", "locality" }, { "kind_detail", "town" }, { "name", "Smallville" } });
		poi.Add(1, { { { 100, 100 } } }, { { "kind", "bus_stop" }, { "name", "Ring" } });
		earth.Write(tile, "earth"); water.Write(tile, "water"); landuse.Write(tile, "landuse"); building.Write(tile, "buildings");
		road.Write(tile, "roads"); place.Write(tile, "places"); poi.Write(tile, "pois");
		TileMesh const m = BuildTile(tile);
		CHECK(FillArea(m, Fill::Water) == 500 * 500 && FillArea(m, Fill::Green) == 500 * 500 && FillArea(m, Fill::Building) == 100 * 100 && FillArea(m, Fill::Built) == 0 && FillArea(m, Fill::Platform) == 200 * 10);
		auto const has = [&](Line line) { return std::any_of(m.batches.begin(), m.batches.end(), [&](Batch const& b) { return b.line == line; }); };
		CHECK(has(Line::Medium) && has(Line::Waterway) && has(Line::Ferry) && has(Line::Path) && has(Line::Steps) && !has(Line::Minor) && !has(Line::Major));
		auto const named = [&](Text kind, std::string_view text) { return std::any_of(m.names.begin(), m.names.end(), [&](Name const& n) { return n.kind == kind && n.text == text; }); };
		CHECK(m.names.size() == 5 && named(Text::RoadNumber, "B 6") && named(Text::Water, "Lake") && named(Text::Road, "Ferry") && named(Text::MajorRoad, "Ring") && named(Text::Town, "Smallville"));
		CHECK(m.numbers.size() == 2 && m.TextOf(m.numbers[1]) == "12a" && m.numbers[0].x == 2050);
		CHECK(m.pois.size() == 1 && m.pois[0].category == Category::Stops && m.KindOf(m.pois[0]) == "bus_stop");
	}

	// Of a path that crosses a square only the part outside is a line.
	for (int const end : { 1400, 2000 })
	{
		Layer square, path;
		square.Add(3, { Rect(1000, 1000, 1500, 1500) }, { { "kind", "pedestrian" } });
		path.Add(2, { { { 1000, 1200 }, { 1400, 1200 }, { end, 1200 } } }, { { "kind", "path" } });
		Bytes tile;
		path.Write(tile, "roads"); square.Write(tile, "landuse");
		TileMesh const m = BuildTile(tile);
		CHECK(std::any_of(m.batches.begin(), m.batches.end(), [](Batch const& b) { return b.line == Line::Path; }) == (end == 2000));
	}

	// Damaged data is refused, never read past its end.
	for (int round = 0; round < 4000; ++round)
	{
		Bytes bad = data;
		if (round & 1) bad.resize(random() % bad.size());
		for (int i = 0; i < 4 && !bad.empty(); ++i) bad[random() % bad.size()] = uint8_t(random());
		try { BuildTile(bad, true); } catch (std::runtime_error const&) {}
	}

	// Names stay apart and read from left to right, whichever way the map is turned.
	Boxes shaper;
	TileId const id{ 14, 8817, 5486 };
	std::vector<NamedTile> const tiles{ { id, mesh }, { { 14, id.x + 1, id.y }, mesh }, { { 14, id.x, id.y + 1 }, mesh }, { { 14, id.x + 1, id.y + 1 }, mesh } };
	cam.center = { (id.x + 0.9) / 16384.0, (id.y + 0.7) / 16384.0 };
	for (int i = 0; i < 24; ++i)
	{
		cam.bearing = i * Pi / 12; cam.pitch = i % 3 * 0.5; cam.zoom = 14.6;
		LabelSet const set = PlaceLabels(cam, tiles, shaper);
		CHECK(set.names >= 3);
		for (size_t v = 0; v < set.vertices.size(); v += 4) 
		{
			// Within a bent name a letter may lean past upright a little, as far as names may bend.
			double const dx = set.vertices[v + 1].ox - set.vertices[v].ox, dy = set.vertices[v + 1].oy - set.vertices[v].oy;
			CHECK(dx > -0.62 * std::hypot(dx, dy));
		}
		if (!out.empty() && (i == 0 || i == 1 || i == 14)) Draw(cam, tiles, i != 1, set).Save(out + "/view" + std::to_string(i) + ".ppm");
	}

	// The place in the middle: the nearest quarter with its town, also when the town's own tile is out of sight.
	{
		auto const named = [](std::vector<Name> names) { auto m = std::make_shared<TileMesh>(); m->names = std::move(names); return m; };
		NamedTile const near{ id, named({ { Text::Suburb, 1, "Altstadt", { { 1000, 1000 } } }, { Text::Quarter, 1, "Neumarkt", { { 2100, 2000 } } }, { Text::Road, 1, "Ring", { { 2048, 2048 } } } }) };
		NamedTile const town{ { 14, id.x + 2, id.y }, named({ { Text::City, 1, "Dresden", { { 0, 0 } } } }) };
		Places places;
		Camera c;
		c.zoom = 15;
		c.center = { (id.x + 0.5) / 16384.0, (id.y + 0.5) / 16384.0 };
		CHECK((places.Find(c, { near }) == Whereabouts{ "Neumarkt", "" }));
		CHECK((places.Find(c, { near, town }) == Whereabouts{ "Neumarkt", "Dresden" }));
		CHECK((places.Find(c, { near }) == Whereabouts{ "Neumarkt", "Dresden" }));
		c.zoom = 10;
		CHECK((places.Find(c, {}) == Whereabouts{ "Dresden", "" }));
		NamedTile const street{ id, named({ { Text::Quarter, 1, "Neumarkt", { { 2100, 2000 } } }, { Text::Road, 1, "Ring", { { 0, 2040 }, { 4096, 2040 } } }, { Text::Road, 1, "Gasse", { { 0, 2300 }, { 4096, 2300 } } } }) };
		Point const pin{ (id.x + 0.5) / 16384, (id.y + 0.5) / 16384 };
		CHECK((places.AddressOf(pin, { street }) == Address{ "Ring", "Neumarkt", "Dresden" }));
		CHECK(!places.AddressOf(pin, { town }));
		c.center.x += 0.1;
		CHECK((places.Find(c, {}) == Whereabouts{}));
	}

	// Places: what is kept, what is highlighted, and what a tap finds.
	{
		CHECK(mesh->pois.size() == 2 && mesh->NameOf(mesh->pois[0]) == "Caf\u00E9 Gr\u00FCn" && mesh->KindOf(mesh->pois[0]) == "cafe");
		CHECK(mesh->pois[0].category == Category::Food && mesh->pois[1].category == Category::Toilets && mesh->NameOf(mesh->pois[1]).empty());
		Camera c = cam;
		c.zoom = 14.1; c.pitch = 0; c.bearing = 0; c.center = { (id.x + 0.5) / 16384.0, (id.y + 0.5) / 16384.0 };
		std::vector<NamedTile> const one{ { id, mesh } };
		auto const count = [&](LabelSet const& set, std::string_view kind) { return std::count_if(set.spots.begin(), set.spots.end(), [&](Spot const& s) { return s.kind == kind; }); };
		CHECK(count(PlaceLabels(c, one, shaper), "cafe") == 0);
		CHECK(count(PlaceLabels(c, one, shaper, Category::Toilets), "toilets") == 1);
		CHECK(count(PlaceLabels(c, one, shaper, Category::Food), "cafe") == 1);
		c.zoom = 17; c.center = { (id.x + 1000 / 4096.0) / 16384.0, (id.y + 1000 / 4096.0) / 16384.0 };
		LabelSet const set = PlaceLabels(c, one, shaper);
		CHECK(count(set, "cafe") == 1);
		CHECK(count(PlaceLabels(c, one, shaper, Category::Other, Layers::Usual), "cafe") == 0);
		// What was there before doesn't fade in again when the map moves.
		auto moved = c;
		moved.center.x += 20 / c.Scale();
		LabelSet then = PlaceLabels(moved, one, shaper), first = set;
		auto const fresh = [](LabelSet const& s) { return std::count_if(s.vertices.begin(), s.vertices.end(), [](LabelVertex const& v) { return v.fresh; }); };
		MarkFresh(then, MarkFresh(first, {}));
		CHECK(!fresh(first) && !fresh(then));
		MarkFresh(then, { 1 });
		CHECK(fresh(then) == std::ptrdiff_t(then.vertices.size()));
		Numbers const houses{ { "7", c.center }, { "7", c.center }, { "9", { c.center.x + 60 / c.Scale(), c.center.y } } };
		CHECK(PlaceLabels(c, {}, shaper, Category::Other, Layers::Usual, houses).names == 2 && PlaceLabels(c, {}, shaper, Category::Other, Layers::Paths, houses).names == 0);
		// Stations: a region's replace those of the tile, and only what fits to the car is there, with its price.
		auto const place = [](TileMesh& m, int x, Category category, std::string_view name, std::string_view kind, uint16_t energies) {
			m.pois.push_back({ int16_t(x), 1000, uint32_t(m.poiText.size()), category, 20, uint8_t(name.size()), uint8_t(kind.size()), energies });
			m.poiText.append(name).append(kind);
		};
		auto const own = std::make_shared<TileMesh>(), region = std::make_shared<TileMesh>();
		region->fromRegion = true;
		place(*own, 1000, Category::Fuel, "Aral AG", "fuel", Energy::Petrol | Energy::Diesel);
		place(*region, 1001, Category::Fuel, "Aral", "fuel", Energy::Petrol | Energy::Lpg);
		place(*region, 1100, Category::Charging, "", "charging_station", Energy::Electric);
		std::vector<NamedTile> const both{ { id, own }, { id, region } };
		CHECK(PlaceLabels(c, both, shaper, {}, Layers::Stations).spots.size() == 2 && PlaceLabels(c, both, shaper, {}, Layers::Food).spots.empty());
		CHECK(PlaceLabels(c, both, shaper, { Category::Other, Energy::Diesel }, Layers::Stations).spots.size() <= 1);
		auto const electric = PlaceLabels(c, both, shaper, { Category::Stations, Energy::Electric });
		CHECK(electric.spots.size() == 1 && electric.spots[0].kind == "charging_station");
		CHECK(Wanted(Category::Stations, Energy::Electric | Energy::Ccs).Has(Category::Charging, Energy::Electric)); // nobody noted its plugs
		CHECK(!Wanted(Category::Charging, Energy::Electric | Energy::Ccs).Has(Category::Charging, Energy::Electric | Energy::Type2));
		CHECK(Wanted(Category::Stations, Energy::Diesel | Energy::Electric | Energy::Ccs).Has(Category::Fuel, Energy::Diesel | Energy::Electric | Energy::Type2));
		CHECK(!Wanted(Category::Fuel, Energy::Lpg).Has(Category::Fuel, Energy::Petrol) && Wanted(Category::Fuel, Energy::Electric).Has(Category::Fuel, Energy::Petrol));
		auto const gas = PlaceLabels(c, both, shaper, { Category::Stations, Energy::Lpg }, Layers::All, {}, { { c.center, "0.99" } });
		CHECK(gas.spots.size() == 1 && gas.spots[0].name == "Aral" && gas.vertices.size() > PlaceLabels(c, both, shaper, { Category::Stations, Energy::Lpg }).vertices.size());
		// A place that is there stays there when the map is moved or zoomed in, whether it comes from a tile or a region.
		{
			auto const many = std::make_shared<TileMesh>(), more = std::make_shared<TileMesh>();
			more->fromRegion = true;
			uint32_t seed = 7;
			auto const next = [&](int most) { seed = seed * 1103515245 + 12345; return int(seed >> 16) % most; };
			for (int i = 0; i < 1500; ++i)
			{
				auto& m = i % 2 ? *many : *more;
				static constexpr std::pair<Category, std::string_view> kinds[]{ { Category::Food, "cafe" }, { Category::Charging, "charging_station" }, { Category::Stops, "bus_stop" }, { Category::Sights, "museum" }, { Category::Health, "hospital" }, { Category::Sights, "rock" } };
				auto const& [category, kind] = kinds[i % 50 ? i % 7 ? i % 4 : 5 : 4];
				place(m, 600 + next(800), category, "N" + std::to_string(i), kind, EnergiesOf(category));
				m.pois.back().y = int16_t(600 + next(800));
			}
			std::vector<NamedTile> const all{ { id, many }, { id, more } };
			auto const shown = [&](Camera const& at, Wanted w) {
				std::vector<std::string> names;
				for (auto const& s : PlaceLabels(at, all, shaper, w).spots) if (auto const p = at.ToScreen(s.at); p.x > 20 && p.y > 20 && p.x < at.width - 20 && p.y < at.height - 20) names.push_back(s.name);
				return names;
			};
			for (Wanted const w : { Wanted(), Wanted(Category::Food), Wanted(Category::Stations) })
			{
				Camera a = c, moved = c, closer = c;
				a.zoom = moved.zoom = 15.5;
				closer.zoom = 16.3;
				moved.center.x += 50 / a.Scale();
				auto const before = shown(a, w);
				CHECK(before.size() > 5);
				auto const has = [&](double zoom) { Camera at = c; at.zoom = zoom; auto const spots = PlaceLabels(at, all, shaper, w).spots; return std::any_of(spots.begin(), spots.end(), [](Spot const& s) { return s.kind == "rock"; }); };
				CHECK(!has(16.9) && has(18) == (w.category == Category::Other));
				for (Camera const& then : { moved, closer })
				{
					auto const spots = PlaceLabels(then, all, shaper, w).spots;
					for (auto const& s : PlaceLabels(a, all, shaper, w).spots)
						if (auto const p = then.ToScreen(s.at); p.x > 20 && p.y > 20 && p.x < then.width - 20 && p.y < then.height - 20)
							CHECK(std::any_of(spots.begin(), spots.end(), [&](Spot const& o) { return o.name == s.name; }));
				}
				if (w.category != Category::Other) continue;
				// Further out only what people find their way by, and it stays when the others come.
				Camera out = c;
				out.zoom = 14.9;
				auto const far = PlaceLabels(out, all, shaper, w, Layers::Usual).spots, near = PlaceLabels(a, all, shaper, w, Layers::Usual).spots;
				CHECK(!far.empty() && std::all_of(far.begin(), far.end(), [](Spot const& s) { return s.kind == "hospital"; }));
				for (auto const& s : far)
					if (auto const p = a.ToScreen(s.at); p.x > 20 && p.y > 20 && p.x < a.width - 20 && p.y < a.height - 20) CHECK(std::any_of(near.begin(), near.end(), [&](Spot const& o) { return o.name == s.name; }));
			}
		}
		// Further out, a town keeps its name among the chosen places.
		{
			auto const town = std::make_shared<TileMesh>();
			town->names.push_back({ Text::Town, 1, "Pirna", { { 1000, 1000 } } });
			for (int x = 0; x < 2000; x += 20) place(*town, x, Category::Food, "", "cafe", 0);
			Camera out = c;
			out.zoom = 11;
			CHECK(PlaceLabels(out, { { id, town } }, shaper, Category::Food).names == 1);
		}
		place(*own, 1060, Category::Fuel, "H2 Tankstelle", "fuel", Energy::Petrol); // the tile doesn't know better, the region does
		place(*region, 1061, Category::Hydrogen, "H2 Tankstelle", "hydrogen_station", Energy::Hydrogen);
		CHECK(PlaceLabels(c, both, shaper, Category::Fuel).spots.size() == 1 && PlaceLabels(c, both, shaper, Category::Hydrogen).spots.size() == 1);
		for (auto const& platform : { Platform{ {}, "1", "Freiberg", Vehicle::Bus }, { {}, "14", "", Vehicle::Train }, { {}, "", "Thekla", Vehicle::Tram } })
			CHECK(NameOf("Hennersdorf Erbgericht", platform) != "Hennersdorf Erbgericht" && StopOf(NameOf("Hennersdorf Erbgericht", platform)) == "Hennersdorf Erbgericht");
		{
			// A stop is one dot from afar. Close up, or with the pin on it, both of its sides are there.
			auto const stop = std::make_shared<TileMesh>();
			stop->fromRegion = true;
			auto const add = [&](int x, std::string const& name, uint8_t rank) {
				stop->pois.push_back({ int16_t(x), 2048, uint32_t(stop->poiText.size()), Category::Stops, rank, uint8_t(name.size()), 8, 64 });
				stop->poiText += name + "bus_stop" + "2" + "360\tFreiberg\tAltenberg\n" + '\0';
			};
			add(2048, "Markt", 20);
			add(2038, "Markt, Platform 1", Transit::PlatformRank);
			add(2058, "Markt, Platform 2", Transit::PlatformRank);
			Camera near;
			near.width = 600; near.height = 800;
			near.center = { (8800 + 0.5) / 16384, (5480 + 0.5) / 16384 };
			near.zoom = 15.5;
			std::vector<NamedTile> const one{ { { 14, 8800, 5480 }, stop } };
			struct Blank : Shaper { Shape shape{ { { -1, -0.5f, 2, 1, 0, 0, 1, 1 } }, 2, 1 }; Shape const& Get(std::string const&, bool, bool) override { return shape; } } blank;
			CHECK(PlaceLabels(near, one, blank).spots.size() == 1 && PlaceLabels(near, one, blank).spots[0].name == "Markt");
			CHECK(PlaceLabels(near, one, blank, {}, Layers::All, {}, {}, {}, near.center).spots.size() == 2);
			near.zoom = 16;
			CHECK(PlaceLabels(near, one, blank).spots.size() == 2);
			// Its lines come closer up, and where they go at last.
			auto const signs = [&](double zoom) { near.zoom = zoom; return PlaceLabels(near, one, blank).vertices.size(); };
			size_t const numbers = signs(17), lines = signs(17.5), goals = signs(18);
			CHECK(numbers == signs(16) && lines == numbers + 2 * 2 * 4 && goals == lines + 2 * 4);
		}
		CHECK(StationKind("fuel", "H2 Tankstelle") == "hydrogen_station" && StationKind("fuel", "Total") == "fuel");
		CHECK(CategoryOf("charging_station") == Category::Charging && CategoryOf("village") == Category::Other && CategoryOf("locksmith") == Category::Shops && CategoryOf("something") == Category::Services);
		CHECK(KindsNamed("tankstelle").size() == 1 && KindsNamed("baeck")[0] == "bakery" && KindsNamed("frauenkirche").empty());
		LinePasses passes;
		for (size_t i = 0, n = GetLinePasses(GetTheme(true), 17, passes, Layers::Food); i < n; ++i) CHECK(passes[i].line != Line::Path && passes[i].line != Line::BuildingEdge);
		float road{}, tunnel{};
		for (size_t i = 0, n = GetLinePasses(GetTheme(true), 12, passes); i < n; ++i)
		{
			if (passes[i].line == Line::Motorway) road = passes[i].width;
			if (passes[i].line == LineFor("transportation", { "motorway", {}, "tunnel" })) tunnel = passes[i].width;
		}
		CHECK(road > 0 && road == tunnel);
		for (auto const& s : set.spots) if (s.kind == "cafe") CHECK(Meters(s.at, c.center) < 1);

		// The marks stand where they should, and the distance fields are whole.
		std::vector<uint8_t> atlas(size_t(AtlasSize) * MarkRows);
		DrawMarkShapes(atlas.data());
		CHECK(atlas[32 * AtlasSize + 32] > 200 && atlas[0] == 0 && atlas[20 * AtlasSize + 64 + 32] < 100 && atlas[30 * AtlasSize + 64 + 32] > 128);
		Marks marks;
		CHECK(!marks.Any());
		marks.pin = c.center; marks.here = c.center; marks.accuracy = 50; marks.heading = 1;
		marks.line = { c.center, { c.center.x + 1e-5, c.center.y }, { c.center.x + 1e-5, c.center.y + 1e-5 } };
		c.pitch = 0.8; c.bearing = 0.4;
		std::vector<LabelVertex> v;
		marks.Build(c, v);
		CHECK(v.size() == 4 * (3 + 2 + 3 + 1));
		// A long route costs no more than the screen can show.
		for (int i = 0; i < 50000; ++i) marks.route.push_back({ c.center.x + (i - 25000) * 2e-7, c.center.y + (i % 7) * 1e-8 });
		std::vector<LabelVertex> all;
		marks.Build(c, all);
		CHECK(all.size() > v.size() && all.size() < 10240);
		// Another route leaves the chosen one: a tap finds it only where they are apart.
		marks.others = { { 2, { c.center, { c.center.x, c.center.y + 1e-4 } } } };
		CHECK(marks.OtherAt({ c.center.x, c.center.y + 5e-5 }, 1e-5) == 2 && !marks.OtherAt(c.center, 1e-5) && !marks.OtherAt({ c.center.x + 2e-5, c.center.y + 5e-5 }, 1e-5));
		for (auto const& a : v) CHECK(std::isfinite(a.ox) && std::isfinite(a.oy) && std::isfinite(a.ax));
		if (!out.empty())
		{
			std::ofstream f(out + "/marks.pgm", std::ios::binary);
			f << "P5\n" << AtlasSize << " " << MarkRows << "\n255\n";
			f.write(reinterpret_cast<char const*>(atlas.data()), std::streamsize(atlas.size()));
		}
	}

	// Search: without accents, by kind, the nearest first, towns before shops, and damaged blocks do no harm.
	{
		std::string f;
		Fold("M\u00DCNCHEN-Stra\u00DFe \u0160koda \u041C\u043E\u0441\u043A\u0432\u0430", f);
		CHECK(f == "munchen strasse skoda \u043C\u043E\u0441\u043A\u0432\u0430");
		CHECK(std::abs(Meters(FromLatLon(51.05, 13.74), FromLatLon(52.52, 13.405)) - 165100) < 500);
		auto const block = MakeBlock(id, 1, *mesh), next = MakeBlock({ 14, id.x + 40, id.y }, 1, *mesh);
		auto const find = [&](std::string_view q) {
			Finder finder(q, { (id.x + 0.3) / 16384.0, (id.y + 0.3) / 16384.0 });
			for (auto const* b : { &next, &block })
			{
				BlockHead head;
				std::memcpy(&head, b->data(), sizeof head);
				CHECK(head.size + sizeof head == b->size());
				finder.Scan(head.Tile(), std::span(*b).subspan(sizeof head));
			}
			return finder.Take(20);
		};
		auto const cafes = find("gru caf");
		CHECK(cafes.size() == 2 && cafes[0].name == "Caf\u00E9 Gr\u00FCn" && std::abs(cafes[0].at.x * 16384 - id.x - 1000 / 4096.0) < 1e-3);
		CHECK(find("testville")[0].score < -7);
		CHECK(find("test")[0].name == "Testville" && find("main street").size() == 2);
		CHECK(find("Street 3").size() == 2 && find("zzz").empty() && find(" ").empty());
		CHECK(find("cafe")[0].kind == "cafe" && find("toilets").empty());
		for (int round = 0; round < 2000; ++round)
		{
			auto bad = block;
			bad.resize(sizeof(BlockHead) + random() % (bad.size() - sizeof(BlockHead)));
			for (int i = 0; i < 4 && bad.size() > sizeof(BlockHead); ++i) bad[sizeof(BlockHead) + random() % (bad.size() - sizeof(BlockHead))] = uint8_t(random());
			Finder finder("main", {});
			finder.Scan(id, std::span(bad).subspan(sizeof(BlockHead)));
			finder.Take(20);
		}
	}

	// Navigation: a drive with trembling positions tells each turn once early and once right before it, then a wrong turn.
	{
		Point const from = FromLatLon(51.05, 13.74), turn = FromLatLon(51.05, 13.76), end = FromLatLon(51.06, 13.76);
		double const first = Meters(from, turn), second = Meters(turn, end);
		Route const route{ { from, turn, end }, { { Turn::Start, 0, "a", "", "", first, 100, 0 }, { Turn::Left, 0, "b", "", "", second, 80, 1 }, { Turn::Arrive, 0, "", "", "", 0, 0, 2 } }, first + second, 180, { from, end }, Travel::Car };
		Guidance g(route);
		int early = 0, late = 0, ahead = 0;
		double left = 1e9;
		Progress p;
		for (double m = 0; m <= g.Length(); m += 14)
		{
			auto [at, heading] = g.At(m);
			at.x += (double(random() % 100) / 50 - 1) * 2e-7; // 5 meters
			p = g.Update(at, 10, heading, 14);
			CHECK(!p.off && p.left < left + 1 && std::abs(p.along - m) < 20 && p.step == (m > first ? 1u : 0u) + (std::abs(m - first) < 20 ? p.step - (m > first ? 1u : 0u) : 0u));
			left = p.left;
			early += p.call == Call::Early;
			late += p.call == Call::Now;
			ahead += p.call == Call::Ahead;
		}
		CHECK(ahead == 1 && early == 2 && late == 2 && p.arrived); // the first turn also at the start
		Guidance other(route);
		for (int i = 0; i < 20; ++i) p = other.Update({ from.x + i * 5e-7, from.y }, 10, Pi / 2, 14);
		CHECK(!p.off);
		for (int i = 1; i < 12; ++i) p = other.Update({ p.at.x, from.y + i * 5e-7 }, 10, Pi, 14); // turns off to the south
		CHECK(p.off);
		p = other.Update(end, 10, std::nan(""), 0); // back on it far ahead
		CHECK(!p.off && p.arrived);

		Guidance jam(route); // guessed too far in a tunnel, then a real position far behind
		p = jam.Update(jam.At(900).first, 5, Pi / 2, 14);
		for (int i = 0; i < 4; ++i) p = jam.Update(jam.At(300 + i).first, 10, Pi / 2, 3);
		CHECK(!p.off && std::abs(p.along - 303) < 20);
		Route signs = route;
		signs.limits = { { 0, uint8_t(50) }, { 1, uint8_t(255) } };
		Guidance limited(signs);
		CHECK(limited.Update(limited.At(300).first, 10, Pi / 2, 14).limit == 50 && limited.Update(limited.At(first + 100).first, 10, 0, 14).limit == 0);
		Route round = route; // the roundabout is not over before its exit
		round.line = { from, turn, FromLatLon(51.0505, 13.76), end };
		round.steps[1].turn = Turn::Roundabout;
		round.steps[1].out = 2;
		round.steps[2].point = 3;
		Guidance circle(round);
		circle.Update(circle.At(first - 30).first, 10, Pi / 2, 8);
		p = circle.Update(circle.At(first + 20).first, 10, 0, 8);
		CHECK(p.step == 0 && p.inside && p.call == Call::None);
		CHECK(circle.Update(circle.At(first + 45).first, 10, 0, 8).call == Call::Leave && circle.Update(circle.At(first + 70).first, 10, 0, 8).step == 1);
		Guidance trembling(route);
		int told = 0;
		for (int i = 0; i < 12; ++i) told += trembling.Update(trembling.At(first + (i % 2 ? 25 : -25)).first, 10, std::nan(""), 3).call == Call::Now;
		CHECK(told == 1);
		Route const here{ { from, from }, { { Turn::Start, 0, "", "", "", 0, 0, 0 }, { Turn::Arrive, 0, "", "", "", 0, 0, 1 } }, 0, 0, { from, from }, Travel::Foot };
		CHECK(Guidance(here).Update(from, 10, std::nan(""), 0).arrived);
	}

	// Real tiles, when given.
	for (int i = 2; i < argc; ++i)
	{
		std::ifstream f(argv[i], std::ios::binary);
		Bytes const real{ std::istreambuf_iterator<char>(f), {} };
		TileMesh const m = BuildTile(real);
		std::cout << argv[i] << ": " << real.size() << " bytes, " << m.vertices.size() << " vertices, " << m.indices.size() / 3 << " triangles, " << m.batches.size() << " batches, " << m.names.size() << " names, " << m.pois.size() << " places\n";
		CHECK(!m.vertices.empty() && !m.names.empty());
	}
	std::cout << "all passed\n";
}
