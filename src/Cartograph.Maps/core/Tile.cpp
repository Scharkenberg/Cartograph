#include "Tile.h"
#ifdef _MSC_VER
#pragma warning(push, 0)
#endif
#include "../third_party/earcut/earcut.hpp"
#ifdef _MSC_VER
#pragma warning(pop)
#endif
#include <algorithm>
#include <cmath>
#include <cstring>
#include <stdexcept>

namespace carto
{
	namespace
	{
		struct Reader
		{
			uint8_t const* p;
			uint8_t const* end;
			uint32_t field{}, wire{};

			explicit Reader(std::span<uint8_t const> s) : p(s.data()), end(s.data() + s.size()) {}

			uint64_t Varint()
			{
				uint64_t v = 0;
				for (int shift = 0; shift < 70; shift += 7)
				{
					if (p == end) break;
					uint8_t const b = *p++;
					v |= uint64_t(b & 127) << std::min(shift, 63);
					if (b < 128) return v;
				}
				throw std::runtime_error("tile: bad number");
			}
			bool Next()
			{
				if (p == end) return false;
				uint64_t const key = Varint();
				field = uint32_t(key >> 3);
				wire = uint32_t(key & 7);
				return true;
			}
			std::span<uint8_t const> Bytes()
			{
				uint64_t const n = Varint();
				if (wire != 2 || n > uint64_t(end - p)) throw std::runtime_error("tile: bad length");
				auto const s = std::span(p, size_t(n));
				p += n;
				return s;
			}
			template <class T> T Fixed()
			{
				if (end - p < ptrdiff_t(sizeof(T))) throw std::runtime_error("tile: bad field");
				T v;
				std::memcpy(&v, p, sizeof v);
				p += sizeof v;
				return v;
			}
			std::string_view String() { auto const s = Bytes(); return { reinterpret_cast<char const*>(s.data()), s.size() }; }
			void Skip()
			{
				if (wire == 0) Varint();
				else if (wire == 2) Bytes();
				else
				{
					ptrdiff_t const n = wire == 1 ? 8 : wire == 5 ? 4 : -1;
					if (n < 0 || n > end - p) throw std::runtime_error("tile: bad field");
					p += n;
				}
			}
		};

		int64_t ZigZag(uint64_t v) { return int64_t(v >> 1) ^ -int64_t(v & 1); }

		struct Value { std::string_view text; int64_t number{}; double real{}; };

		Value ReadValue(Reader r)
		{
			Value v;
			while (r.Next())
			{
				if (r.field == 1) v.text = r.String();
				else if (r.field >= 4 && r.field <= 7 && r.wire == 0)
				{
					uint64_t const n = r.Varint();
					v.number = r.field == 6 ? ZigZag(n) : int64_t(n);
					v.real = double(v.number);
				}
				else if (r.field == 2 && r.wire == 5) v.real = r.Fixed<float>();
				else if (r.field == 3 && r.wire == 1) v.real = r.Fixed<double>();
				else r.Skip();
			}
			return v;
		}

		using Ring = std::vector<std::array<int32_t, 2>>;

		// The parts of a feature, in tile units.
		void ReadGeometry(std::span<uint8_t const> data, int extent, std::vector<Ring>& parts, bool points)
		{
			parts.clear();
			Reader r(data);
			int64_t x = 0, y = 0;
			while (r.p != r.end)
			{
				uint64_t const command = r.Varint();
				uint32_t const id = command & 7;
				if (id == 7) continue;
				if (id != 1 && id != 2) throw std::runtime_error("tile: bad geometry");
				for (uint64_t n = (command & 0xFFFFFFFF) >> 3; n; --n)
				{
					x += ZigZag(r.Varint());
					y += ZigZag(r.Varint());
					if (id == 1 && (!points || parts.empty())) parts.emplace_back();
					if (parts.empty()) throw std::runtime_error("tile: bad geometry");
					// Far outside a tile nothing is drawn; the limit keeps later sums within range.
					auto const unit = [&](int64_t v) { return int32_t(std::clamp<int64_t>(extent == TileExtent ? v : std::clamp<int64_t>(v, -(1 << 30), 1 << 30) * TileExtent / extent, -100000, 100000)); };
					parts.back().push_back({ unit(x), unit(y) });
				}
			}
		}

		int64_t Area(Ring const& r)
		{
			int64_t a = 0;
			for (size_t i = 0, j = r.size() - 1; i < r.size(); j = i++) a += int64_t(r[j][0]) * r[i][1] - int64_t(r[i][0]) * r[j][1];
			return a;
		}

		// Cuts a ring to the tile, so that neighbors never overlap.
		void ClipRing(Ring& ring, Ring& scratch)
		{
			bool inside = true;
			for (auto const& p : ring) inside = inside && p[0] >= 0 && p[0] <= TileExtent && p[1] >= 0 && p[1] <= TileExtent;
			if (inside) return;
			for (int side = 0; side < 4 && !ring.empty(); ++side)
			{
				int const axis = side & 1, limit = side < 2 ? 0 : TileExtent;
				auto const in = [&](auto const& p) { return side < 2 ? p[axis] >= limit : p[axis] <= limit; };
				scratch.clear();
				for (size_t i = 0, j = ring.size() - 1; i < ring.size(); j = i++)
				{
					auto const a = ring[j], b = ring[i];
					if (in(a) != in(b))
					{
						std::array<int32_t, 2> cut;
						cut[axis] = limit;
						cut[1 - axis] = int32_t(a[1 - axis] + std::lround(double(b[1 - axis] - a[1 - axis]) * (limit - a[axis]) / (b[axis] - a[axis])));
						scratch.push_back(cut);
					}
					if (in(b)) scratch.push_back(b);
				}
				ring.swap(scratch);
			}
		}

		struct Builder
		{
			struct Cut { uint32_t vertex, index; uint8_t cell; };
			struct Part { std::vector<Vertex> vertices; std::vector<uint32_t> indices; std::vector<Cut> cuts; };
			struct Area { std::vector<Ring> rings; uint16_t top, bottom; }; // decimeters, for buildings; none without a top

			// Each part is cut into pieces whose vertices a 16-bit index can name.
			std::array<Part, size_t(Line::Count)> parts;
			std::array<std::vector<Area>, size_t(Fill::Count)> fills; // kept until the end, to be drawn in order
			std::vector<Ring> paths; // kept until the squares are known
			TileMesh mesh;
			bool walls{};

			// Call before a shape of n vertices; returns the number of its first vertex within the piece.
			uint32_t Begin(Part& part, size_t n, uint8_t cell = 0)
			{
				if (part.cuts.empty() || part.cuts.back().cell != cell || part.vertices.size() + n - part.cuts.back().vertex > 65535)
					part.cuts.push_back({ uint32_t(part.vertices.size()), uint32_t(part.indices.size()), cell });
				return uint32_t(part.vertices.size()) - part.cuts.back().vertex;
			}

			void AddFill(Fill fill, Area const& area)
			{
				auto const& rings = area.rings;
				size_t n = 0;
				for (auto const& r : rings) n += r.size();
				if (n < 3 || n > 65535) return;
				Part& part = parts[size_t(fill == Fill::Building ? Line::Buildings : fill == Fill::Platform ? Line::Platforms : Line::None)];
				uint32_t const base = Begin(part, n);
				for (auto const& r : rings) for (auto const& p : r)
					part.vertices.push_back({ int16_t(p[0]), int16_t(p[1]), uint8_t(fill), 0, 0, 0 });
				auto const triangles = mapbox::earcut<uint32_t>(rings);
				for (uint32_t const i : triangles) part.indices.push_back(base + i);
				if (area.top && n * 2 <= 65535) AddWalls(area, n, triangles);
			}

			// The side of a ring that was cut lies on the tile's edge, and the neighbor goes on there.
			static bool OnBorder(std::array<int32_t, 2> const& a, std::array<int32_t, 2> const& b)
			{
				for (int axis = 0; axis < 2; ++axis) if (a[axis] == b[axis] && (a[axis] == 0 || a[axis] == TileExtent)) return true;
				return false;
			}

			static uint8_t CellOf(Area const& area)
			{
				auto const at = [&](int axis) { return std::min(area.rings[0][0][axis] * CellsAcross / TileExtent, CellsAcross - 1); };
				return uint8_t(at(1) * CellsAcross + at(0));
			}

			// The roof and the walls share their corners: first all at the top, then all at the bottom. Front sides turn clockwise.
			void AddWalls(Area const& area, size_t n, std::vector<uint32_t> const& roof)
			{
				Part& part = parts[size_t(Line::Walls)];
				uint32_t const top = Begin(part, n * 2, CellOf(area)), bottom = top + uint32_t(n);
				for (uint16_t const h : { area.top, area.bottom }) for (auto const& r : area.rings) for (auto const& p : r)
					part.vertices.push_back({ int16_t(p[0]), int16_t(p[1]), uint8_t(h), uint8_t(h >> 8), 0, 0 });
				for (uint32_t const i : roof) part.indices.push_back(top + i);
				uint32_t first = 0;
				for (auto const& r : area.rings)
				{
					uint32_t const size = uint32_t(r.size());
					for (uint32_t i = 0; i < size; ++i)
					{
						uint32_t const j = (i + 1) % size, a = first + i, b = first + j;
						if (!OnBorder(r[i], r[j])) for (uint32_t const v : { bottom + a, bottom + b, top + b, bottom + a, top + b, top + a }) part.indices.push_back(v);
					}
					first += size;
				}
			}

			static uint8_t Pack(double v) { return uint8_t(std::clamp(int(v * 63 + 128.5), 0, 255)); }
			static double Length(double x, double y) { return std::sqrt(x * x + y * y); } // hypot takes several times as long

			// A strip along the points. Sharp bends end in two round ends, which together make a round corner.
			void AddLine(Line line, std::array<int32_t, 2> const* p, size_t n, bool closed, bool round)
			{
				Part& part = parts[size_t(line)];
				struct Dir { double x, y; };
				auto const dir = [&](size_t i, size_t j) {
					double const dx = p[j][0] - p[i][0], dy = p[j][1] - p[i][1], l = Length(dx, dy);
					return Dir{ dx / l, dy / l };
				};
				uint32_t last = 0; // the newest pair
				auto const pair = [&](size_t i, double ox, double oy, double ax, double ay, int along) {
					uint32_t const at = Begin(part, 2);
					auto const x = int16_t(p[i][0]), y = int16_t(p[i][1]);
					uint8_t const u = Pack(along);
					part.vertices.push_back({ x, y, Pack(ox + ax), Pack(oy + ay), u, Pack(1) });
					part.vertices.push_back({ x, y, Pack(ax - ox), Pack(ay - oy), u, Pack(-1) });
					last = at;
				};
				auto const join = [&](uint32_t a) { for (uint32_t const i : { a, a + 1, last, last, a + 1, last + 1 }) part.indices.push_back(i); };
				auto const cap = [&](size_t i, Dir d, bool start) {
					if (start && round) { pair(i, -d.y, d.x, -d.x, -d.y, -1); uint32_t const a = last; pair(i, -d.y, d.x, 0, 0, 0); join(a); }
					else if (start) pair(i, -d.y, d.x, 0, 0, 0);
					else
					{
						uint32_t a = last;
						pair(i, -d.y, d.x, 0, 0, 0);
						join(a);
						if (round) { a = last; pair(i, -d.y, d.x, d.x, d.y, 1); join(a); }
					}
				};
				auto const miter = [&](size_t i, Dir a, Dir b, double limit) {
					double nx = -a.y - b.y, ny = a.x + b.x;
					double const l = Length(nx, ny);
					if (l < 2 / limit && round) return false;
					double const k = l < 1e-6 ? 0 : std::min(2 / l, limit) / l;
					pair(i, nx * k, ny * k, 0, 0, 0);
					return true;
				};

				if (n * 8 > 65535) return;
				Begin(part, n * 8); // keeps the line within one piece
				if (closed)
				{
					miter(0, dir(n - 1, 0), dir(0, 1), 1.6);
					for (size_t i = 1; i <= n; ++i)
					{
						uint32_t const a = last;
						size_t const at = i % n;
						miter(at, dir(i - 1, at), dir(at, (at + 1) % n), 1.6);
						join(a);
					}
					return;
				}
				cap(0, dir(0, 1), true);
				for (size_t i = 1; i + 1 < n; ++i)
				{
					Dir const a = dir(i - 1, i), b = dir(i, i + 1);
					uint32_t const before = last;
					if (miter(i, a, b, 1.3)) join(before);
					else { cap(i, a, false); cap(i, b, true); }
				}
				cap(n - 1, dir(n - 2, n - 1), false);
			}

			// The outline of a cut ring, without the sides that lie on the tile's edge.
			void AddEdge(Line line, Ring const& r)
			{
				auto const border = [&](size_t i, size_t j) { return OnBorder(r[i], r[j]); };
				size_t const n = r.size();
				size_t first = n;
				for (size_t i = 0; i < n; ++i) if (border(i, (i + 1) % n)) { first = i; break; }
				if (first == n) { AddLine(line, r.data(), n, true, false); return; }
				Ring run;
				for (size_t k = 1; k <= n; ++k)
				{
					size_t const i = (first + k) % n;
					run.push_back(r[i]);
					if (border(i, (i + 1) % n))
					{
						if (run.size() > 1) AddLine(line, run.data(), run.size(), false, false);
						run.clear();
					}
				}
			}

			// The pieces of a way that lie in the tile or just beside it.
			void AddWay(Line line, Ring const& way)
			{
				constexpr double lo = -64, hi = TileExtent + 64;
				Ring run;
				auto const flush = [&] { if (run.size() > 1) AddLine(line, run.data(), run.size(), false, true); run.clear(); };
				for (size_t i = 0; i + 1 < way.size(); ++i)
				{
					auto const a = way[i], b = way[i + 1];
					double t0 = 0, t1 = 1;
					for (int axis = 0; axis < 2 && t0 <= t1; ++axis)
					{
						double const d = b[axis] - a[axis];
						if (d == 0) { if (a[axis] < lo || a[axis] > hi) t1 = -1; continue; }
						double u = (lo - a[axis]) / d, v = (hi - a[axis]) / d;
						if (u > v) std::swap(u, v);
						t0 = std::max(t0, u);
						t1 = std::min(t1, v);
					}
					if (t0 > t1) { flush(); continue; }
					auto const at = [&](double t) { return std::array<int32_t, 2>{ int32_t(std::lround(a[0] + (b[0] - a[0]) * t)), int32_t(std::lround(a[1] + (b[1] - a[1]) * t)) }; };
					auto const from = at(t0), to = at(t1);
					if (t0 > 0) flush();
					if (run.empty()) run.push_back(from);
					if (to != run.back()) run.push_back(to);
					if (t1 < 1) flush();
				}
				flush();
			}

			// Short bars across the way, 1.5 m apart and 3 m wide in Germany.
			void AddSteps(Ring const& way)
			{
				constexpr double apart = 4, half = 4;
				double next = apart / 2; // from the start of this side
				for (size_t i = 0; i + 1 < way.size(); ++i)
				{
					double const dx = way[i + 1][0] - way[i][0], dy = way[i + 1][1] - way[i][1], length = Length(dx, dy);
					for (; next < length; next += apart)
					{
						double const x = way[i][0] + dx * next / length, y = way[i][1] + dy * next / length, ox = -dy / length * half, oy = dx / length * half;
						if (x < 0 || y < 0 || x >= TileExtent || y >= TileExtent) continue; // a neighbor's
						auto const at = [](double a, double b) { return std::array<int32_t, 2>{ int32_t(std::lround(a)), int32_t(std::lround(b)) }; };
						std::array<int32_t, 2> const bar[]{ at(x - ox, y - oy), at(x + ox, y + oy) };
						AddLine(Line::Steps, bar, 2, false, false);
					}
					next -= length;
				}
			}

			// On a square people walk as they like, so the lines across it say nothing. Whether all of a side lies on one:
			bool OnSquare(std::array<int32_t, 2> const& a, std::array<int32_t, 2> const& b) const
			{
				auto const within = [&](Area const& area, double t) {
					auto const at = [&](int axis) { return std::clamp(a[axis] + (b[axis] - a[axis]) * t, 0.5, TileExtent - 0.5); };
					double const x = at(0), y = at(1);
					bool inside = false;
					for (auto const& r : area.rings) for (size_t i = 0, j = r.size() - 1; i < r.size(); j = i++)
						if ((r[i][1] > y) != (r[j][1] > y) && x < r[i][0] + (y - r[i][1]) * (r[j][0] - r[i][0]) / (r[j][1] - r[i][1])) inside = !inside;
					return inside;
				};
				auto const& squares = fills[size_t(Fill::Square)];
				for (double const t : { 0.1, 0.5, 0.9 }) if (std::none_of(squares.begin(), squares.end(), [&](Area const& s) { return within(s, t); })) return false;
				return true;
			}

			TileMesh Finish()
			{
				for (auto const& way : paths)
				{
					Ring run;
					auto const flush = [&] { if (run.size() > 1) AddWay(Line::Path, run); run.clear(); };
					for (size_t i = 0; i + 1 < way.size(); ++i)
					{
						if (OnSquare(way[i], way[i + 1])) { flush(); continue; }
						if (run.empty()) run.push_back(way[i]);
						run.push_back(way[i + 1]);
					}
					flush();
				}
				auto& houses = fills[size_t(Fill::Building)];
				if (walls) std::stable_sort(houses.begin(), houses.end(), [](Area const& a, Area const& b) { return CellOf(a) < CellOf(b); });
				for (size_t k = 0; k < fills.size(); ++k) for (auto const& area : fills[k]) AddFill(Fill(k), area);
				size_t vertices = 0, indices = 0;
				for (auto const& p : parts) { vertices += p.vertices.size(); indices += p.indices.size(); }
				mesh.vertices.reserve(vertices);
				mesh.indices.reserve(indices);
				for (size_t k = 0; k < parts.size(); ++k)
				{
					Part const& p = parts[k];
					for (size_t c = 0; c < p.cuts.size(); ++c)
					{
						uint32_t const from = p.cuts[c].index, to = c + 1 < p.cuts.size() ? p.cuts[c + 1].index : uint32_t(p.indices.size());
						if (to > from) mesh.batches.push_back({ Line(k), p.cuts[c].cell, uint32_t(mesh.indices.size()) + from, to - from, uint32_t(mesh.vertices.size()) + p.cuts[c].vertex });
					}
					mesh.vertices.insert(mesh.vertices.end(), p.vertices.begin(), p.vertices.end());
					for (uint32_t const i : p.indices) mesh.indices.push_back(uint16_t(i));
				}
				return std::move(mesh);
			}
		};

		void DropRepeats(Ring& r, bool closed)
		{
			r.erase(std::unique(r.begin(), r.end()), r.end());
			while (closed && r.size() > 1 && r.front() == r.back()) r.pop_back();
		}

		// Most of a tile's keys are names in other languages.
		enum class Key : uint8_t { Class, Subclass, Brunnel, AdminLevel, Maritime, Intermittent, Rank, Name, Number, Kind, Detail, Cuisine, MinZoom, Population, Tunnel, Height, Bottom, Outline, Ref, Other };
		Key KeyOf(std::string_view text)
		{
			constexpr std::string_view known[]{ "class", "subclass", "brunnel", "admin_level", "maritime", "intermittent", "rank", "name", "housenumber", "kind", "kind_detail", "cuisine", "min_zoom", "population_rank", "is_tunnel", "render_height", "render_min_height", "hide_3d", "ref" };
			static_assert(std::size(known) == size_t(Key::Other));
			if (text == "addr_housenumber") return Key::Number;
			if (text == "height") return Key::Height; // the Protomaps schema's word
			if (text == "min_height") return Key::Bottom;
			return Key(std::find(std::begin(known), std::end(known), text) - std::begin(known));
		}

		void ReadLayer(std::span<uint8_t const> data, Builder& out)
		{
			std::string_view layerName;
			std::vector<Key> keys;
			std::vector<Value> values;
			std::vector<std::span<uint8_t const>> features;
			int extent = TileExtent;
			for (Reader r(data); r.Next();)
			{
				if (r.field == 1) layerName = r.String();
				else if (r.field == 2) features.push_back(r.Bytes());
				else if (r.field == 3) keys.push_back(KeyOf(r.String()));
				else if (r.field == 4) values.push_back(ReadValue(Reader(r.Bytes())));
				else if (r.field == 5 && r.wire == 0) extent = int(std::clamp<uint64_t>(r.Varint(), 1, 65536));
				else r.Skip();
			}
			constexpr std::string_view used[]{ "water", "building", "park", "landcover", "landuse", "aeroway", "waterway", "boundary", "transportation", "transportation_name", "water_name", "place", "poi", "housenumber",
				"buildings", "boundaries", "roads", "places", "pois" }; // these five are the Protomaps schema's
			if (std::find(std::begin(used), std::end(used), layerName) == std::end(used)) return;

			std::vector<Ring> parts, polygon;
			Ring scratch;
			for (auto const& feature : features)
			{
				Attributes a;
				Protomaps p;
				std::string_view layer = layerName;
				std::string_view name, number, ref;
				int rank = 50;
				double height = 5, bottom = 0;
				uint64_t type = 0;
				std::span<uint8_t const> geometry;
				for (Reader r(feature); r.Next();)
				{
					if (r.field == 2)
					{
						for (Reader t(r.Bytes()); t.p != t.end;)
						{
							uint64_t const k = t.Varint(), v = t.Varint();
							if (k >= keys.size() || v >= values.size()) throw std::runtime_error("tile: bad tag");
							auto const& value = values[size_t(v)];
							auto const small = [&] { return int(std::clamp<int64_t>(value.number, 0, 99)); };
							switch (keys[size_t(k)])
							{
							case Key::Class: a.cls = value.text; break;
							case Key::Subclass: a.subclass = value.text; break;
							case Key::Brunnel: a.brunnel = value.text; break;
							case Key::AdminLevel: a.adminLevel = int(value.number); break;
							case Key::Maritime: a.maritime = value.number != 0; break;
							case Key::Intermittent: a.intermittent = value.number != 0; break;
							case Key::Rank: rank = small(); break;
							case Key::Name: name = value.text; break;
							case Key::Number: number = value.text; break;
							case Key::Kind: p.kind = value.text; break;
							case Key::Detail: p.detail = value.text; break;
							case Key::Cuisine: p.cuisine = value.text; break;
							case Key::MinZoom: p.minZoom = small(); break;
							case Key::Population: p.population = small(); break;
							case Key::Tunnel: p.tunnel = value.number != 0; break;
							case Key::Height: height = value.real; break;
							case Key::Bottom: bottom = value.real; break;
							case Key::Outline: if (value.number) height = 0; break; // its parts are there, too
							case Key::Ref: ref = value.text; break;
							case Key::Other: break;
							}
						}
					}
					else if (r.field == 3 && r.wire == 0) type = r.Varint();
					else if (r.field == 4) geometry = r.Bytes();
					else r.Skip();
				}

				if (!p.kind.empty()) FromProtomaps(p, type, layer, a, rank);

				if (layer == "housenumber")
				{
					if (type != 1 || number.empty() || number.size() > 12) continue; // longer ones are lists
					ReadGeometry(geometry, extent, parts, true);
					// All houses with the same number are one feature in OpenFreeMap's tiles.
					uint32_t const text = uint32_t(out.mesh.poiText.size());
					for (auto const& part : parts) for (auto const& [x, y] : part)
						if (x >= 0 && x < TileExtent && y >= 0 && y < TileExtent) out.mesh.numbers.push_back({ int16_t(x), int16_t(y), text, uint8_t(number.size()) }); // else a neighbor's
					out.mesh.poiText.append(number);
					continue;
				}
				if (layer == "poi")
				{
					auto category = CategoryFor(a);
					if (type != 1 || (name.empty() && !KnownCategory(a.subclass) && !KnownCategory(a.cls))) continue;
					ReadGeometry(geometry, extent, parts, true);
					if (parts.empty()) continue;
					auto const [x, y] = parts[0][0];
					if (x < 0 || x >= TileExtent || y < 0 || y >= TileExtent) continue; // a neighbor's
					// A church is a place of worship before it is a Christian one.
					std::string kind(a.subclass.empty() || a.subclass == "yes" || a.cls == "place_of_worship" ? a.cls : a.subclass);
					if (kind == "restaurant" && !p.cuisine.empty()) kind = std::string(p.cuisine.substr(0, p.cuisine.find(';'))) + "_restaurant";
					if (category == Category::Fuel) { kind = StationKind(kind, name); category = CategoryOf(kind); }
					size_t cut = std::min<size_t>(name.size(), 200);
					while (cut < name.size() && cut && (name[cut] & 0xC0) == 0x80) --cut; // not within a letter
					Poi const poi{ int16_t(x), int16_t(y), uint32_t(out.mesh.poiText.size()), category, uint8_t(rank), uint8_t(cut), uint8_t(std::min<size_t>(kind.size(), 60)), EnergiesOf(category) };
					out.mesh.poiText.append(name.substr(0, cut)).append(kind, 0, poi.kindSize);
					out.mesh.pois.push_back(poi);
					continue;
				}
				// In the Protomaps schema a road carries its own name.
				bool const namedRoad = !p.kind.empty() && layer == "transportation";
				Text const text = TextFor(namedRoad ? "transportation_name" : layer, a);
				if (text == Text::MajorRoad && type == 2 && !ref.empty())
				{
					ref = ref.substr(0, ref.find(';'));
					ReadGeometry(geometry, extent, parts, false);
					if (ref.size() <= 8) for (auto& way : parts)
					{
						DropRepeats(way, false);
						if (way.size() < 2) continue;
						Name n{ Text::RoadNumber, ref[0] == 'A' ? 0 : ref[0] == 'B' ? 1 : 2, std::string(ref), {} };
						for (auto const& at : way) n.line.push_back({ float(at[0]), float(at[1]) });
						out.mesh.names.push_back(std::move(n));
					}
				}
				if (text != Text::None && !name.empty() && type != 3)
				{
					ReadGeometry(geometry, extent, parts, type == 1);
					for (auto& way : parts)
					{
						DropRepeats(way, false);
						if (way.empty() || (type == 2 && way.size() < 2)) continue;
						if (type == 1)
						{
							way.resize(1);
							// The tile that holds the point names it; the neighbors carry a copy.
							if (way[0][0] < 0 || way[0][0] >= TileExtent || way[0][1] < 0 || way[0][1] >= TileExtent) continue;
						}
						Name n{ text, rank, std::string(name), {} };
						for (auto const& at : way) n.line.push_back({ float(at[0]), float(at[1]) });
						out.mesh.names.push_back(std::move(n));
					}
				}
				if (text != Text::None && !namedRoad) continue;
				if (type == 2)
				{
					Line const line = LineFor(layer, a);
					if (line == Line::None) continue;
					ReadGeometry(geometry, extent, parts, false);
					for (auto& way : parts) 
					{
						DropRepeats(way, false);
						if (line == Line::Steps) out.AddSteps(way);
						if (line == Line::Path && a.brunnel.empty()) out.paths.push_back(std::move(way));
						else out.AddWay(line == Line::Steps ? Line::Path : line, way);
					}
				}
				else if (type == 3)
				{
					Fill const fill = FillFor(layer, a);
					if (fill == Fill::None) continue;
					ReadGeometry(geometry, extent, parts, false);
					Line const edge = fill == Fill::Water ? Line::WaterEdge : fill == Fill::Building ? Line::BuildingEdge : Line::None;
					// Above 20 m only a third counts, else towers would hide the streets behind them.
					auto const decimeters = [](double v) { return uint16_t((std::clamp(v, 0.0, 20.0) + std::clamp(v - 20, 0.0, 1000.0) / 3) * 10); };
					uint16_t const top = out.walls && fill == Fill::Building ? decimeters(height) : 0;
					auto const flush = [&] { if (!polygon.empty()) out.fills[size_t(fill)].push_back({ std::move(polygon), top, decimeters(std::min(bottom, height)) }); polygon.clear(); };
					polygon.clear();
					bool skip = true; // the holes of a ring that was cut away go with it
					for (auto& ring : parts)
					{
						if (ring.size() < 3) continue;
						bool const outer = Area(ring) > 0;
						if (outer) { flush(); skip = false; }
						if (skip) continue;
						ClipRing(ring, scratch);
						DropRepeats(ring, true);
						if (ring.size() < 3 || Area(ring) == 0) { if (outer) skip = true; continue; }
						if (edge != Line::None) out.AddEdge(edge, ring);
						polygon.push_back(std::move(ring));
					}
					flush();
				}
			}
		}
	}

	TileMesh BuildTile(std::span<uint8_t const> data, bool walls)
	{
		Builder builder;
		builder.walls = walls;
		std::vector<std::span<uint8_t const>> layers;
		for (Reader r(data); r.Next();)
		{
			if (r.field == 3) ReadLayer(r.Bytes(), builder);
			else r.Skip();
		}
		return builder.Finish();
	}
}
