#include "Marks.h"
#include <utility>

namespace carto
{
	namespace
	{
		double Dot(Point a, Point b) { return a.x * b.x + a.y * b.y; }

		// How far a point lies outside a polygon; negative inside.
		template <size_t N> double Outside(std::array<Point, N> const& v, Point p)
		{
			double nearest = 1e9;
			bool inside = false;
			for (size_t i = 0, j = N - 1; i < N; j = i++)
			{
				Point const e{ v[j].x - v[i].x, v[j].y - v[i].y }, w{ p.x - v[i].x, p.y - v[i].y };
				double const t = std::clamp(Dot(w, e) / Dot(e, e), 0.0, 1.0);
				nearest = std::min(nearest, std::hypot(w.x - e.x * t, w.y - e.y * t));
				if ((v[i].y > p.y) != (v[j].y > p.y) && p.x < e.x * (p.y - v[i].y) / e.y + v[i].x) inside = !inside;
			}
			return inside ? -nearest : nearest;
		}

		double Box(Point p, double left, double top, double right, double bottom)
		{
			double const x = std::max(left - p.x, p.x - right), y = std::max(top - p.y, p.y - bottom);
			return x > 0 && y > 0 ? std::hypot(x, y) : std::max(x, y);
		}

		constexpr double PinHead = 20, PinRadius = 13, PinTip = 56;

		double Distance(MarkShape shape, Point p)
		{
			switch (shape)
			{
			case MarkShape::Disc: return std::hypot(p.x - 32, p.y - 32) - 22;
			case MarkShape::Pin:
			{
				// The tip's two sides touch the round head.
				double const h = PinTip - PinHead, rise = PinRadius * PinRadius / h, out = PinRadius * std::sqrt(1 - PinRadius * PinRadius / (h * h));
				double const head = std::hypot(p.x - 32, p.y - PinHead) - PinRadius;
				double const tip = Outside<3>({ { { 32 - out, PinHead + rise }, { 32 + out, PinHead + rise }, { 32, PinTip } } }, p);
				return std::max(std::min(head, tip), 4.5 - std::hypot(p.x - 32, p.y - PinHead));
			}
			case MarkShape::Arrow: return Outside<3>({ { { 32, 5 }, { 43, 19 }, { 21, 19 } } }, p);
			case MarkShape::Traveler: return Outside<4>({ { { 32, 8 }, { 53, 54 }, { 32, 44 }, { 11, 54 } } }, p);
			// For stations; they lie on a disc, so they stay within its middle.
			case MarkShape::Bolt: return Outside<6>({ { { 36, 4 }, { 13, 36 }, { 29, 36 }, { 26, 60 }, { 51, 26 }, { 34, 26 } } }, p);
			case MarkShape::Pump:
			{
				double const body = Box(p, 10, 8, 38, 56), window = Box(p, 17, 15, 31, 28);
				double const hose = std::min({ Box(p, 36, 34, 48, 39), Box(p, 44, 34, 49, 50), Box(p, 44, 46, 56, 51), Box(p, 51, 18, 56, 51) });
				return std::min(std::max(body, -window), hose);
			}
			case MarkShape::Molecule: return std::min({ Box(p, 8, 10, 16, 48), Box(p, 28, 10, 36, 48), Box(p, 8, 25, 36, 33), Box(p, 41, 36, 56, 41), Box(p, 51, 36, 56, 49), Box(p, 41, 45, 56, 50), Box(p, 41, 45, 46, 58), Box(p, 41, 54, 57, 59) }); // H2
			default: return std::abs(p.y - 32) - 10;
			}
		}
	}

	void DrawMarkShapes(uint8_t* pixels)
	{
		for (int s = 0; s < int(MarkShape::Count); ++s) for (int y = 0; y < MarkCell; ++y) for (int x = 0; x < MarkCell; ++x)
			pixels[y * AtlasSize + s * MarkCell + x] = uint8_t(std::clamp(std::lround(127.5 - Distance(MarkShape(s), { x + 0.5, y + 0.5 }) * 127.5 / 8), 0L, 255L));
	}

	namespace
	{
		struct Uv { float u0, v0, u1, v1; };
		Uv Cell(MarkShape shape)
		{
			constexpr float t = 1.0f / AtlasSize;
			float const x = float(shape) * MarkCell;
			return { (x + 0.5f) * t, 0.5f * t, (x + MarkCell - 0.5f) * t, (MarkCell - 0.5f) * t };
		}
	}

	void AddMark(std::vector<LabelVertex>& out, MarkShape shape, Point anchor, double size, MarkColor color, double down, double angle, bool plain)
	{
		auto const [u0, v0, u1, v1] = Cell(shape);
		double const c = std::cos(angle), s = std::sin(angle);
		for (int i = 0; i < 4; ++i)
		{
			double const x = (i & 1 ? 0.5 : -0.5) * size, y = (i & 2 ? 0.5 : -0.5) * size;
			out.push_back({ float(anchor.x), float(anchor.y), float(x * c - y * s), float(x * s + y * c + down), i & 1 ? u1 : u0, i & 2 ? v1 : v0, 0, uint8_t(color), plain });
		}
	}

	void AddPlate(std::vector<LabelVertex>& out, Point anchor, double left, double top, double right, double bottom, MarkColor color)
	{
		auto const [u0, v0, u1, v1] = Cell(MarkShape::Disc);
		for (int i = 0; i < 4; ++i) // the middle of the disc is ink all over
			out.push_back({ float(anchor.x), float(anchor.y), float(i & 1 ? right : left), float(i & 2 ? bottom : top), (u0 + u1) / 2, (v0 + v1) / 2, 0, uint8_t(color), 1 });
	}

	std::optional<uint32_t> Marks::OtherAt(Point at, double within) const
	{
		auto const Away = [&](std::vector<Point> const& line) {
			double nearest = 1;
			for (size_t i = 1; i < line.size(); ++i)
			{
				Point const e{ line[i].x - line[i - 1].x, line[i].y - line[i - 1].y }, w{ at.x - line[i - 1].x, at.y - line[i - 1].y };
				double const l = Dot(e, e), t = l > 0 ? std::clamp(Dot(w, e) / l, 0.0, 1.0) : 0;
				nearest = std::min(nearest, std::hypot(w.x - e.x * t, w.y - e.y * t));
			}
			return nearest;
		};
		std::optional<uint32_t> found;
		double best = others.empty() ? 0 : std::min(within, Away(route) - within / 4);
		for (auto const& o : others) if (double const d = Away(o.line); d < best) { best = d; found = o.index; }
		return found;
	}

	void Marks::Build(Camera const& camera, std::vector<LabelVertex>& out) const
	{
		double const scale = camera.Scale(), dpi = camera.dpi;
		auto const plane = [&](Point p) { return Point{ (p.x - camera.center.x) * scale, (p.y - camera.center.y) * scale }; };
		auto const [u0, v0, u1, v1] = Cell(MarkShape::Bar);
		float const u = (u0 + u1) / 2;
		double const c = std::cos(camera.bearing), s = std::sin(camera.bearing), lean = std::cos(camera.pitch);
		auto const stroke = [&](Point a, Point b, double half, MarkColor color, bool plain = false) {
			// Across the line as the screen shows it, leaving out what the perspective adds.
			double const dx = b.x - a.x, dy = b.y - a.y, x = dx * c + dy * s, y = (-dx * s + dy * c) * lean, l = std::hypot(x, y);
			if (l < 1e-6) return;
			for (int k = 0; k < 4; ++k)
			{
				Point const& at = k & 1 ? b : a;
				double const side = k & 2 ? half : -half, on = plain ? (k & 1 ? 0.5 : -0.5) * dpi : 0; // a bit longer, so that a slight bend leaves no gap
				out.push_back({ float(at.x), float(at.y), float(-y / l * side + x / l * on), float(x / l * side + y / l * on), u, k & 2 ? v1 : v0, 0, uint8_t(color), plain });
			}
		};
		// What the screen shows of the world, and a bit around it.
		double const edge = 24 * dpi / scale;
		Point low = camera.center, high = camera.center;
		for (auto const& corner : { Point{ 0, 0 }, Point{ camera.width, 0 }, Point{ camera.width, camera.height }, Point{ 0, camera.height } })
		{
			Point const p = camera.ToWorld(corner);
			low = { std::min(low.x, p.x), std::min(low.y, p.y) };
			high = { std::max(high.x, p.x), std::max(high.y, p.y) };
		}
		auto const seen = [&](Point a, Point b) {
			return (a.x < high.x + edge || b.x < high.x + edge) && (a.x > low.x - edge || b.x > low.x - edge) && (a.y < high.y + edge || b.y < high.y + edge) && (a.y > low.y - edge || b.y > low.y - edge);
		};
		auto const way = [&](std::vector<Point> const& points, MarkColor color, double least, size_t most, size_t first = 0, Point const* from = nullptr) {
			if (first >= points.size()) return;
			double const wide = (guided ? 9 : 5) * dpi, half = wide / 2 * MarkCell / 20; // the bar fills 20 of its rows
			Point start = from ? *from : points[first], last = plane(start);
			double before = 0;
			size_t count = 0;
			bool away = false;
			for (size_t i = first + 1; i < points.size() && count < most; start = points[i++])
			{
				if (!seen(start, points[i])) { away = true; continue; } // most of a long route, in every frame
				if (std::exchange(away, false)) last = plane(start);
				Point const p = plane(points[i]);
				double const dx = p.x - last.x, dy = p.y - last.y;
				if (dx * dx + dy * dy < least * least * dpi * dpi && i + 1 < points.size()) continue;
				double const now = std::atan2(dy, dx);
				if (std::abs(std::remainder(now - before, 2 * Pi)) > 0.15) AddMark(out, MarkShape::Disc, last, wide / DiscShare, color, 0, 0, true);
				stroke(last, p, half, color, true);
				before = now;
				++count;
				last = p;
			}
		};
		for (auto const& o : others) way(o.line, MarkColor::Other, 6, 220);
		for (auto const& t : tracks) way(t, MarkColor::Accent, 4, 1200);
		way(route, MarkColor::Here, 3, 1200, guided ? passed : 0, guided && onRoute && here ? &*here : nullptr);
		for (auto const& r : rides)
		{
			auto const color = MarkColor(int(MarkColor::Rides) + r.vehicle);
			if (r.vehicle) { way(r.line, color, 3, 700); continue; }
			// A walk is dotted.
			double left = 0;
			size_t count = 0;
			for (size_t i = 1; i < r.line.size() && count < 300; ++i)
			{
				Point const a = plane(r.line[i - 1]), b = plane(r.line[i]);
				double const l = std::hypot(b.x - a.x, b.y - a.y), step = 9 * dpi;
				if (!seen(r.line[i - 1], r.line[i])) continue;
				for (; left < l && count < 300; left += step, ++count) AddMark(out, MarkShape::Disc, { a.x + (b.x - a.x) * left / l, a.y + (b.y - a.y) * left / l }, 5.5 * dpi / DiscShare, color);
				left -= l;
			}
		}
		for (auto const& r : rides)
		{
			auto const color = MarkColor(int(MarkColor::Rides) + r.vehicle);
			Point last{ 1e9, 1e9 };
			for (size_t i = 0; i < r.stops.size(); ++i)
			{
				bool const end = !i || i + 1 == r.stops.size(); // where someone gets on or off
				Point const at = plane(r.stops[i]);
				if (!end && (std::hypot(at.x - last.x, at.y - last.y) < 16 * dpi || !seen(r.stops[i], r.stops[i]))) continue;
				last = at;
				AddMark(out, MarkShape::Disc, at, (end ? 14 : 8) * dpi / DiscShare, color, 0, 0, !end);
				AddMark(out, MarkShape::Disc, at, (end ? 8 : 4) * dpi / DiscShare, MarkColor::White, 0, 0, true);
			}
		}
		for (auto const& p : stops) AddMark(out, MarkShape::Disc, plane(p), 13 * dpi / DiscShare, MarkColor::Text);
		// The first ones matter most; what would lie upon them waits until the map is closer.
		std::vector<Point> shown;
		for (auto const& p : dots)
		{
			auto const at = plane(p.at);
			bool const station = IsStation(p.category);
			if (std::any_of(shown.begin(), shown.end(), [&](auto const& s) { return std::hypot(s.x - at.x, s.y - at.y) < (station ? 17 : 11) * dpi; })) continue;
			shown.push_back({ at.x, at.y });
			AddMark(out, MarkShape::Disc, at, (station ? 18 : 11) * dpi / DiscShare, p.category == Category::Other ? MarkColor::Accent : MarkColor(int(MarkColor::Kinds) + int(p.category) - 1));
			if (station) AddMark(out, p.category == Category::Fuel ? MarkShape::Pump : p.category == Category::Charging ? MarkShape::Bolt : MarkShape::Molecule, at, 18 * 0.66 * dpi, MarkColor::OnKind, 0, 0, true);
		}
		if (here && guided)
		{
			double const angle = std::isnan(heading) ? 0 : heading - camera.bearing;
			AddMark(out, MarkShape::Traveler, plane(*here), 62 * dpi, MarkColor::Text, 0, angle);
			AddMark(out, MarkShape::Traveler, plane(*here), 44 * dpi, MarkColor::Here, 0, angle);
		}
		else if (here)
		{
			Point const at = plane(*here);
			// The circle lies on the map, so its corners are places there.
			double const meters = 40075016.686 / std::cosh(Pi * (1 - 2 * here->y)) / scale, r = accuracy / meters;
			if (r > 14 * dpi)
			{
				auto const [l, t, r1, b] = Cell(MarkShape::Disc);
				for (int i = 0; i < 4; ++i)
					out.push_back({ float(at.x + (i & 1 ? r : -r) / DiscShare), float(at.y + (i & 2 ? r : -r) / DiscShare), 0, 0, i & 1 ? r1 : l, i & 2 ? b : t, 0, uint8_t(MarkColor::Around), {} });
			}
			if (!std::isnan(heading)) AddMark(out, MarkShape::Arrow, at, 42 * dpi, MarkColor::Here, 0, heading - camera.bearing);
			AddMark(out, MarkShape::Disc, at, 16 * dpi / DiscShare, MarkColor::Here);
		}
		for (size_t i = 1; i < line.size(); ++i) stroke(plane(line[i - 1]), plane(line[i]), 3.2 * 1.5 * dpi, MarkColor::Accent);
		for (auto const& p : line) AddMark(out, MarkShape::Disc, plane(p), 9 * dpi / DiscShare, MarkColor::Accent);
		if (pin && !(platforms && camera.zoom >= PlatformsOpen)) AddMark(out, MarkShape::Pin, plane(*pin), 48 * dpi, MarkColor::Accent, -(PinTip - 32) / MarkCell * 48 * dpi);
	}
}
