#include "Marks.h"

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

	void AddMark(std::vector<LabelVertex>& out, MarkShape shape, Point anchor, double size, MarkColor color, double down, double angle)
	{
		auto const [u0, v0, u1, v1] = Cell(shape);
		double const c = std::cos(angle), s = std::sin(angle);
		for (int i = 0; i < 4; ++i)
		{
			double const x = (i & 1 ? 0.5 : -0.5) * size, y = (i & 2 ? 0.5 : -0.5) * size;
			out.push_back({ float(anchor.x), float(anchor.y), float(x * c - y * s), float(x * s + y * c + down), i & 1 ? u1 : u0, i & 2 ? v1 : v0, 0, uint8_t(color), {} });
		}
	}

	void Marks::Build(Camera const& camera, std::vector<LabelVertex>& out) const
	{
		double const scale = camera.Scale(), dpi = camera.dpi;
		auto const plane = [&](Point p) { return Point{ (p.x - camera.center.x) * scale, (p.y - camera.center.y) * scale }; };
		if (here)
		{
			Point const at = plane(*here);
			// The circle lies on the map, so its corners are places there.
			double const meters = 40075016.686 / std::cosh(Pi * (1 - 2 * here->y)) / scale, r = accuracy / meters;
			if (r > 14 * dpi)
			{
				auto const [u0, v0, u1, v1] = Cell(MarkShape::Disc);
				for (int i = 0; i < 4; ++i)
					out.push_back({ float(at.x + (i & 1 ? r : -r) / DiscShare), float(at.y + (i & 2 ? r : -r) / DiscShare), 0, 0, i & 1 ? u1 : u0, i & 2 ? v1 : v0, 0, uint8_t(MarkColor::Around), {} });
			}
			if (!std::isnan(heading)) AddMark(out, MarkShape::Arrow, at, 42 * dpi, MarkColor::Here, 0, heading - camera.bearing);
			AddMark(out, MarkShape::Disc, at, 16 * dpi / DiscShare, MarkColor::Here);
		}
		auto const [u0, v0, u1, v1] = Cell(MarkShape::Bar);
		float const u = (u0 + u1) / 2;
		for (size_t i = 1; i < line.size(); ++i)
		{
			Point const a = plane(line[i - 1]), b = plane(line[i]);
			// Across the line as the screen shows it, leaving out what the perspective adds.
			double const c = std::cos(camera.bearing), s = std::sin(camera.bearing), dx = b.x - a.x, dy = b.y - a.y;
			double const x = dx * c + dy * s, y = (-dx * s + dy * c) * std::cos(camera.pitch), l = std::hypot(x, y), half = 3.2 * 1.5 * dpi;
			if (l < 1e-6) continue;
			for (int k = 0; k < 4; ++k)
			{
				Point const& at = k & 1 ? b : a;
				double const side = k & 2 ? half : -half;
				out.push_back({ float(at.x), float(at.y), float(-y / l * side), float(x / l * side), u, k & 2 ? v1 : v0, 0, uint8_t(MarkColor::Accent), {} });
			}
		}
		for (auto const& p : line) AddMark(out, MarkShape::Disc, plane(p), 9 * dpi / DiscShare, MarkColor::Accent);
		if (pin) AddMark(out, MarkShape::Pin, plane(*pin), 48 * dpi, MarkColor::Accent, -(PinTip - 32) / MarkCell * 48 * dpi);
	}
}
