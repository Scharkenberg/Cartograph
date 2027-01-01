#include "Cover.h"

namespace carto
{
	namespace
	{
		constexpr int Whole = 14; // from this zoom on a tile holds everything

		struct Walk
		{
			Camera const& camera;
			int maxZoom;
			std::function<bool(TileId)> const& ready;
			std::function<int(TileId)> const& stored;
			std::array<Point, 4> view{};
			double nearest{};
			Cover out;

			bool Sees(TileId t) const
			{
				double const side = std::exp2(-t.z), x0 = t.x * side, y0 = t.y * side, x1 = x0 + side, y1 = y0 + side;
				double l = 9, r = -9, u = 9, d = -9;
				for (auto const& p : view) { l = std::min(l, p.x); r = std::max(r, p.x); u = std::min(u, p.y); d = std::max(d, p.y); }
				if (r < x0 || l > x1 || d < y0 || u > y1) return false;
				for (int i = 0; i < 4; ++i)
				{
					// The view's corners run clockwise on the screen, so its inside lies to the right of each edge (y down).
					Point const a = view[i], b = view[(i + 1) % 4];
					double const nx = -(b.y - a.y), ny = b.x - a.x;
					if (nx * ((nx > 0 ? x1 : x0) - a.x) + ny * ((ny > 0 ? y1 : y0) - a.y) < 0) return false;
				}
				return true;
			}

			bool Splits(TileId t) const
			{
				int const end = stored ? stored(t) : 0;
				if (t.z >= (end >= Whole ? end : std::max(end, maxZoom))) return false;
				double const side = std::exp2(-t.z);
				double depth = 1e300;
				for (int i = 0; i < 4; ++i) depth = std::min(depth, camera.Depth({ (t.x + (i & 1)) * side, (t.y + (i >> 1)) * side }));
				return std::exp2(camera.zoom - t.z) * camera.Distance() / std::max(depth, nearest) >= 2;
			}

			// Adds the ready tiles below this one; says whether they fill its visible part.
			bool Below(TileId t, int levels)
			{
				bool full = true;
				for (int i = 0; i < 4; ++i)
				{
					TileId const c{ t.z + 1, t.x * 2 + (i & 1), t.y * 2 + (i >> 1) };
					if (!Sees(c)) continue;
					if (ready(c)) out.shown.push_back(c);
					else if (levels <= 1 || !Below(c, levels - 1)) full = false;
				}
				return full;
			}

			bool Visit(TileId t)
			{
				if (!Splits(t))
				{
					out.wanted.push_back(t);
					if (ready(t)) { out.shown.push_back(t); return true; }
					return Below(t, 2);
				}
				size_t const mark = out.shown.size();
				bool full = true;
				for (int i = 0; i < 4; ++i)
				{
					TileId const c{ t.z + 1, t.x * 2 + (i & 1), t.y * 2 + (i >> 1) };
					if (Sees(c) && !Visit(c)) full = false;
				}
				if (!full && !ready(t) && stored && stored(t) == t.z) out.wanted.push_back(t); // what there is without a network
				if (!full && ready(t))
				{
					out.shown.resize(mark);
					out.shown.push_back(t);
					return true;
				}
				return full;
			}
		};
	}

	Cover FindCover(Camera const& camera, int maxTileZoom, std::function<bool(TileId)> const& ready, std::function<int(TileId)> const& stored)
	{
		Walk walk{ camera, maxTileZoom, ready, stored, {}, 0, {} };
		double const w = camera.width, h = camera.height;
		walk.view = { camera.ToWorld({ 0, 0 }), camera.ToWorld({ w, 0 }), camera.ToWorld({ w, h }), camera.ToWorld({ 0, h }) };
		walk.nearest = std::min(camera.Depth(walk.view[2]), camera.Depth(walk.view[3]));
		walk.Visit({});
		auto const distance = [&](TileId t) {
			double const side = std::exp2(-t.z);
			return std::hypot((t.x + 0.5) * side - camera.center.x, (t.y + 0.5) * side - camera.center.y);
		};
		std::sort(walk.out.wanted.begin(), walk.out.wanted.end(), [&](TileId a, TileId b) { return distance(a) < distance(b); });
		return std::move(walk.out);
	}
}
