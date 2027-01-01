// What lies along a line, within some meters of it.
#pragma once
#include "Index.h"
#include <algorithm>
#include <optional>
#include <unordered_map>

namespace carto
{
	struct Corridor
	{
		Corridor(std::vector<Point> const& line, double meters)
		{
			double const meter = std::cosh(Pi * (1 - 2 * line.at(0).y)) / 40'075'017, step = std::max(meters / 4, 50.) * meter;
			m_reach = meters * meter;
			m_meter = meter;
			for (size_t i = 0; i < line.size(); ++i)
			{
				Point const a = line[i ? i - 1 : 0], b = line[i];
				double const length = std::hypot(b.x - a.x, b.y - a.y);
				int const n = std::max(1, int(std::ceil(length / step)));
				for (int k = i ? 1 : n; k <= n; ++k)
				{
					Point const p{ a.x + (b.x - a.x) * k / n, a.y + (b.y - a.y) * k / n };
					if (i && i + 1 < line.size() && std::hypot(p.x - m_points.back().x, p.y - m_points.back().y) < step / 2) continue;
					m_cells[Cell(p.x, p.y)].push_back(uint32_t(m_points.size()));
					m_points.push_back(p);
				}
			}
		}

		struct Near { double meters; double part; }; // how far from the line, and where along it, from 0 to 1
		// Nothing when it is farther away.
		std::optional<Near> Find(Point p) const
		{
			double best = m_reach;
			uint32_t at = ~0u;
			for (int dx = -1; dx <= 1; ++dx) for (int dy = -1; dy <= 1; ++dy)
				if (auto const c = m_cells.find(Cell(p.x + dx * m_reach, p.y + dy * m_reach)); c != m_cells.end())
					for (auto const i : c->second) if (double const d = std::hypot(p.x - m_points[i].x, p.y - m_points[i].y); d <= best) { best = d; at = i; }
			if (at == ~0u) return {};
			return Near{ best / m_meter, double(at) / double(m_points.size()) };
		}
		// Whether any of it may be in this rectangle.
		bool Touches(double left, double top, double right, double bottom) const
		{
			return std::any_of(m_points.begin(), m_points.end(), [&](Point p) { return p.x >= left - m_reach && p.x <= right + m_reach && p.y >= top - m_reach && p.y <= bottom + m_reach; });
		}

	private:
		uint64_t Cell(double x, double y) const { return uint64_t(uint32_t(x / m_reach)) << 32 | uint32_t(y / m_reach); }
		double m_reach{}, m_meter{};
		std::vector<Point> m_points;
		std::unordered_map<uint64_t, std::vector<uint32_t>> m_cells;
	};
}
