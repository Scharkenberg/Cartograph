#include "Labels.h"
#include <unordered_map>

namespace carto
{
	namespace
	{
		struct Box { double l, t, r, b; };

		// The boxes that are taken, in a coarse grid, so that a test looks at a few of them only.
		struct Taken
		{
			static constexpr int Cells = 16;
			double cw, ch;
			std::array<std::vector<Box>, Cells * Cells> grid;

			Taken(double w, double h) : cw(w / Cells), ch(h / Cells) {}

			template <class F> bool Each(Box const& b, F const& f)
			{
				auto const cell = [](double v, double size) { return int(std::clamp(v / size, 0.0, Cells - 1.0)); };
				for (int y = cell(b.t, ch); y <= cell(b.b, ch); ++y) for (int x = cell(b.l, cw); x <= cell(b.r, cw); ++x)
					if (!f(grid[size_t(y * Cells + x)])) return false;
				return true;
			}
			bool Free(Box const& b)
			{
				return Each(b, [&](auto const& list) {
					for (auto const& o : list) if (b.l < o.r && b.r > o.l && b.t < o.b && b.b > o.t) return false;
					return true;
				});
			}
			void Take(Box const& b) { Each(b, [&](auto& list) { list.push_back(b); return true; }); }
		};

		struct Candidate { Name const* name; TileId tile; double importance; };
	}

	LabelSet PlaceLabels(Camera const& camera, std::vector<NamedTile> const& tiles, Shaper& shaper)
	{
		LabelSet out{ camera.center, camera.zoom, camera.bearing, {}, 0 };
		double const scale = camera.Scale(), dpi = camera.dpi;

		std::vector<Candidate> candidates;
		for (auto const& tile : tiles) for (auto const& name : tile.mesh->names)
		{
			auto const& style = GetTextStyle(name.kind);
			if (camera.zoom < style.minZoom || camera.zoom > style.maxZoom) continue;
			candidates.push_back({ &name, tile.id, double(name.kind) * 100 + name.rank });
		}
		// Ties are broken by the text, so that the choice does not depend on which tile came first.
		std::sort(candidates.begin(), candidates.end(), [](auto const& a, auto const& b) {
			return a.importance != b.importance ? a.importance < b.importance : a.name->text < b.name->text;
		});

		Taken taken(camera.width, camera.height);
		std::unordered_map<std::string_view, std::vector<Point>> placed; // the same name again only at a distance
		std::vector<Point> way;
		std::vector<Box> boxes;

		auto const onScreen = [&](Point p) { return p.x > 0 && p.y > 0 && p.x < camera.width && p.y < camera.height; };
		auto const world = [&](Point plane) { return Point{ camera.center.x + plane.x / scale, camera.center.y + plane.y / scale }; };
		auto const repeated = [&](Candidate const& c, Point p) {
			auto const it = placed.find(c.name->text);
			if (it == placed.end()) return false;
			double const apart = (c.name->kind >= Text::Water ? 260 : 1e9) * dpi;
			return std::any_of(it->second.begin(), it->second.end(), [&](Point o) { return std::hypot(o.x - p.x, o.y - p.y) < apart; });
		};

		for (auto const& c : candidates)
		{
			if (out.names >= 120) break;
			auto const& style = GetTextStyle(c.name->kind);
			double const side = scale / std::exp2(c.tile.z), size = style.size * dpi;
			Point const origin{ c.tile.x * side - camera.center.x * scale, c.tile.y * side - camera.center.y * scale };
			auto const plane = [&](TilePoint p) { return Point{ origin.x + p.x * side / TileExtent, origin.y + p.y * side / TileExtent }; };
			uint8_t const color = style.onWater ? 2 : c.name->kind >= Text::Quarter ? 1 : 0;
			auto const corners = [&](Glyph const& g, Point anchor, double x, double y, double cs, double sn, bool turns) {
				for (int i = 0; i < 4; ++i)
				{
					double const px = (x + (i & 1 ? g.width : 0)) * size, py = (y + (i & 2 ? g.height : 0)) * size;
					out.vertices.push_back({ float(anchor.x), float(anchor.y), float(px * cs - py * sn), float(px * sn + py * cs),
						i & 1 ? g.u1 : g.u0, i & 2 ? g.v1 : g.v0, uint8_t(turns), color, {} });
				}
			};

			if (c.name->line.size() == 1 || c.name->kind == Text::Water)
			{
				Point const anchor = plane(c.name->line[c.name->line.size() / 2]);
				Point const at = camera.ToScreen(world(anchor));
				if (!onScreen(at) || repeated(c, at)) continue;
				Shape const& shape = shaper.Get(c.name->text, style.strong, true);
				double const hw = shape.width * size / 2 + 4 * dpi, hh = shape.height * size / 2 + 2 * dpi;
				Box const box{ at.x - hw, at.y - hh, at.x + hw, at.y + hh };
				if (shape.glyphs.empty() || !taken.Free(box)) continue;
				taken.Take(box);
				placed[c.name->text].push_back(at);
				for (auto const& g : shape.glyphs) corners(g, anchor, g.x, g.y, 1, 0, false);
				++out.names;
				continue;
			}

			// A road: the letters follow its way.
			way.clear();
			double length = 0;
			for (auto const& p : c.name->line)
			{
				way.push_back(plane(p));
				if (way.size() > 1) length += std::hypot(way.back().x - way[way.size() - 2].x, way.back().y - way[way.size() - 2].y);
			}
			if (length < size * 2) continue;
			Shape const& shape = shaper.Get(c.name->text, style.strong, false);
			double const width = shape.width * size;
			if (shape.glyphs.empty()) continue;

			auto const along = [&](double d, Point& direction) {
				for (size_t i = 1; ; ++i)
				{
					double const dx = way[i].x - way[i - 1].x, dy = way[i].y - way[i - 1].y, l = std::hypot(dx, dy);
					if (d <= l || i + 1 == way.size())
					{
						double const t = l > 0 ? d / l : 0;
						direction = l > 0 ? Point{ dx / l, dy / l } : Point{ 1, 0 };
						return Point{ way[i - 1].x + dx * t, way[i - 1].y + dy * t };
					}
					d -= l;
				}
			};
			// How a step along the way looks on the screen: its direction, and its length there per pixel of the map's plane.
			auto const seen = [&](Point at, Point d) {
				Point const a = camera.ToScreen(world({ at.x - d.x * size / 2, at.y - d.y * size / 2 })), b = camera.ToScreen(world({ at.x + d.x * size / 2, at.y + d.y * size / 2 }));
				double const l = std::max(1e-6, std::hypot(b.x - a.x, b.y - a.y));
				return std::pair{ Point{ (b.x - a.x) / l, (b.y - a.y) / l }, l / size };
			};
			double const step = std::max(300 * dpi, width * 2);
			for (int k = 0; k < 40; ++k)
			{
				double const shift = (k + 1) / 2 * step;
				if (shift > length / 2) break;
				double const middle = length / 2 + (k & 1 ? shift : -shift);
				Point direction;
				Point const center = along(middle, direction), at = camera.ToScreen(world(center));
				if (!onScreen(at) || repeated(c, at)) continue;
				// Where a tilted map is pressed together, the letters take more of the way.
				auto const [look, pressed] = seen(center, direction);
				double const stretch = 1 / std::max(pressed, 0.2);
				if (std::min(middle, length - middle) < (width + size) / 2 * stretch) continue;
				double const sign = look.x < 0 ? -1 : 1; // reads from left to right
				boxes.clear();
				size_t const mark = out.vertices.size();
				Point first{};
				bool fits = true;
				for (auto const& g : shape.glyphs)
				{
					Point const anchor = along(middle + sign * (g.x + g.width / 2) * size * stretch, direction);
					direction = seen(anchor, { direction.x * sign, direction.y * sign }).first;
					if (boxes.empty()) first = direction;
					Point const p = camera.ToScreen(world(anchor));
					double const half = size * 0.55;
					Box const box{ p.x - half, p.y - half, p.x + half, p.y + half };
					// No sharp bends within a name.
					if (direction.x * first.x + direction.y * first.y < 0.8 || !taken.Free(box)) { fits = false; break; }
					boxes.push_back(box);
					corners(g, anchor, -g.width / 2, g.y, direction.x, direction.y, true); // later turns of the map: in the shader
				}
				if (!fits) { out.vertices.resize(mark); continue; }
				for (auto const& b : boxes) taken.Take(b);
				placed[c.name->text].push_back(at);
				++out.names;
			}
		}
		return out;
	}
}
