#include "Roads.h"
#include "Cursor.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <numeric>
#include <queue>

namespace carto
{
	namespace
	{
		constexpr double World = 40'075'017, NoWay = 1e18;
		double Scale(Point p) { return World / std::cosh(Pi * (1 - 2 * p.y)); } // meters for the width of the world, right there
		Point ToPoint(uint32_t x, uint32_t y) { return { x / Guide::Steps, y / Guide::Steps }; }
		Point ToPoint(Roads::Node const& n) { return ToPoint(n.x, n.y); }
		double Apart(Point a, Point b) { return std::hypot(a.x - b.x, a.y - b.y) * Scale(a); }
		[[noreturn]] void Damaged() { throw std::runtime_error("damaged region data"); }
	}

	std::shared_ptr<Roads> Roads::Open(Guide::Read read)
	{
		auto const first = read(0, sizeof(GuideHead));
		GuideHead head;
		if (first.size() != sizeof head) Damaged();
		std::memcpy(&head, first.data(), sizeof head);
		if (head.mark != GuideHead::Mark || !head.roads) return nullptr;
		auto const roads = std::make_shared<Roads>();
		auto const data = Unzip(read(head.at + head.size, head.roads));
		Cursor c{ data };
		for (uint32_t n = c.Count(); n; --n)
		{
			Profile p;
			uint8_t v[8];
			for (auto& b : v) b = uint8_t(c.Small());
			p = { RoadKind(v[0]), v[1], v[2], v[3], v[4], v[5], v[6] };
			if (v[7] != 0) Damaged();
			roads->m_profiles.push_back(p);
		}
		uint64_t at = head.at + head.size + head.roads;
		for (uint32_t n = c.Count(); n; --n)
		{
			Block b{ at, 0, c.Small(), c.Small(), 0, 0, 0, 0, 0, 0 };
			for (auto const v : { &b.x, &b.y, &b.width, &b.height }) *v = c.Small();
			at += b.size;
			roads->m_blocks.push_back(b);
		}
		for (auto& b : roads->m_blocks) { b.shapesAt = at; at += b.shapesSize; }
		if (!c.Ends())
		{
			roads->m_knows = true;
			for (auto& p : roads->m_profiles) p.is = uint8_t(c.Small());
			for (auto& b : roads->m_blocks) { b.heightsAt = at; at += b.heightsSize = c.Small(); roads->m_hasHeights |= b.heightsSize > 0; }
			if (!c.Ends()) for (auto& p : roads->m_profiles) { p.limit = uint8_t(c.Small()); p.limitBack = uint8_t(c.Small()); }
		}
		roads->m_read = std::move(read);
		return roads;
	}

	std::shared_ptr<Roads::Nodes const> Roads::Load(size_t index)
	{
		if (auto const it = m_nodes.find(index); it != m_nodes.end()) return it->second;
		auto const& b = m_blocks.at(index);
		auto const data = Unzip(m_read(b.at, b.size));
		auto const loaded = std::make_shared<Nodes>();
		uint64_t const all = uint64_t(m_blocks.size()) * PerBlock;
		uint32_t node = uint32_t(index * PerBlock);
		for (Cursor c{ data }; !c.Ends(); ++node)
		{
			uint32_t const x = b.x + c.Small(), y = b.y + c.Small(), flags = c.Small(), count = flags >> 4;
			if (count > 255 || loaded->nodes.size() == PerBlock) Damaged();
			loaded->nodes.push_back({ x, y, uint32_t(loaded->arcs.size()), uint8_t(count), (flags & 1) != 0, (flags & 2) != 0, (flags & 4) != 0 });
			for (uint32_t i = 0; i < count; ++i)
			{
				int64_t const to = int64_t(node) + c.Signed();
				uint32_t const length = c.Small(), profile = c.Small();
				if (to < 0 || uint64_t(to) >= all || profile >> 1 >= m_profiles.size()) Damaged();
				loaded->arcs.push_back({ uint32_t(to), length, uint16_t(profile >> 1), (profile & 1) != 0 });
			}
			if (flags & 8) for (uint32_t n = c.Count(); n; --n) { uint32_t const from = c.Small(); loaded->bans.push_back({ node << 8 | from, c.Small() }); }
		}
		if (m_nodes.size() > 1000) m_nodes.clear(); // about 15 MB
		return m_nodes[index] = loaded;
	}

	std::shared_ptr<std::vector<Roads::Shape> const> Roads::Shapes(size_t index)
	{
		if (auto const it = m_shapes.find(index); it != m_shapes.end()) return it->second;
		auto const nodes = Load(index);
		auto const& b = m_blocks.at(index);
		auto const data = Unzip(m_read(b.shapesAt, b.shapesSize));
		Cursor c{ data };
		std::vector<std::string> names;
		for (uint32_t n = c.Count(); n; --n) names.emplace_back(c.Text());
		auto const shapes = std::make_shared<std::vector<Shape>>(nodes->arcs.size());
		for (auto const& n : nodes->nodes)
			for (uint32_t i = n.first; i < n.first + n.count; ++i)
			{
				if (nodes->arcs[i].back) continue;
				auto& s = (*shapes)[i];
				s.name = names.at(c.Small());
				int64_t x = n.x, y = n.y;
				for (uint32_t points = c.Count(); points; --points) { x += c.Signed(); y += c.Signed(); s.between.push_back({ double(x) / Guide::Steps, double(y) / Guide::Steps }); }
			}
		if (m_shapes.size() > 40) m_shapes.clear();
		return m_shapes[index] = shapes;
	}

	std::shared_ptr<Roads::Heights const> Roads::HeightsOf(size_t index)
	{
		if (auto const it = m_heights.find(index); it != m_heights.end()) return it->second;
		auto const& b = m_blocks.at(index);
		if (!b.heightsSize) return nullptr;
		auto const nodes = Load(index);
		auto const data = Unzip(m_read(b.heightsAt, b.heightsSize));
		Cursor c{ data };
		auto const heights = std::make_shared<Heights>();
		int64_t height = 0;
		for (size_t n = 0; n < nodes->nodes.size(); ++n) { height += c.Signed(); heights->nodes.push_back(int16_t(height)); }
		size_t const drawn = size_t(std::count_if(nodes->arcs.begin(), nodes->arcs.end(), [](Arc const& a) { return !a.back; }));
		if (data.size() - c.at != drawn * 2) Damaged();
		heights->arcs.resize(nodes->arcs.size());
		for (size_t i = 0, k = c.at; i < nodes->arcs.size(); ++i)
			if (!nodes->arcs[i].back) { heights->arcs[i] = { Grades[std::min<size_t>(data[k] >> 4, Grades.size() - 1)], Grades[std::min<size_t>(data[k] & 15, Grades.size() - 1)], data[k + drawn] }; ++k; }
		if (m_heights.size() > 1000) m_heights.clear();
		return m_heights[index] = heights;
	}

	double Roads::Distance(size_t block, Point p) const
	{
		auto const& b = m_blocks[block];
		auto const a = ToPoint(b.x, b.y), e = ToPoint(b.x + b.width, b.y + b.height);
		return Apart(p, { std::clamp(p.x, a.x, e.x), std::clamp(p.y, a.y, e.y) });
	}

	std::optional<uint32_t> Roads::Find(uint32_t x, uint32_t y)
	{
		for (size_t i = 0; i < m_blocks.size(); ++i)
		{
			auto const& b = m_blocks[i];
			if (x < b.x || y < b.y || x - b.x > b.width || y - b.y > b.height) continue;
			auto const block = Load(i);
			for (size_t n = 0; n < block->nodes.size(); ++n) if (block->nodes[n].x == x && block->nodes[n].y == y) return uint32_t(i * PerBlock + n);
		}
		return {};
	}

	namespace
	{
		struct Way { uint32_t region, node, arc; auto operator<=>(Way const&) const = default; }; // an arc, as seen from the node where it starts

		struct End { Way way; double part; Point at; double away{}; }; // on an arc in its drawn direction, this far along it; away: seconds to walk there

		struct Pathfinder
		{
			std::vector<std::shared_ptr<Roads>> const& regions;
			Travel by;
			std::function<bool()> const& stop;
			// To find another way: these roads cost more, and so does coming back to them.
			struct Dear { std::unordered_map<uint64_t, float> ways; double back{}; };
			Dear const* dear{};
			Avoid avoid{};
			double heading{ std::numeric_limits<double>::quiet_NaN() }; // in degrees, where the first way starts

			struct Seen { std::shared_ptr<Roads::Nodes const> block; Roads::Node node; Roads::Arc const* Arcs() const { return block->arcs.data() + node.first; } };
			struct Label { Way way; uint32_t parent; float cost; bool done; };
			static constexpr uint32_t None = ~0u;

			// The block of the last node is mostly the block of the next one.
			std::shared_ptr<Roads::Nodes const> last{};
			uint32_t lastRegion = None, lastBlock = None;

			Seen See(uint32_t region, uint32_t node)
			{
				uint32_t const block = node / Roads::PerBlock;
				if (region != lastRegion || block != lastBlock) { last = regions[region]->Load(block); lastRegion = region; lastBlock = block; }
				return { last, last->nodes.at(node % Roads::PerBlock) };
			}
			Roads::Profile const& ProfileOf(Way const& w, Roads::Arc const& a) const { return regions[w.region]->Profiles()[a.profile]; }
			double Seconds(Way const& w, Roads::Arc const& a) const
			{
				auto const speed = ProfileOf(w, a).Speed(by, a.back);
				return speed ? a.decimeters * 0.36 / speed : NoWay;
			}
			std::shared_ptr<Roads::Heights const> lastHeights{};
			uint32_t heightsRegion = None, heightsBlock = None;
			Roads::Heights const* HeightsOf(uint32_t region, uint32_t node)
			{
				uint32_t const block = node / Roads::PerBlock;
				if (region != heightsRegion || block != heightsBlock) { lastHeights = regions[region]->HeightsOf(block); heightsRegion = region; heightsBlock = block; }
				return lastHeights.get();
			}
			std::optional<Roads::Slope> SlopeOf(Way const& w)
			{
				auto const from = See(w.region, w.node);
				bool const back = from.Arcs()[w.arc].back;
				auto const drawn = back ? Reverse(w) : w;
				auto const* const heights = drawn ? HeightsOf(drawn->region, drawn->node) : nullptr;
				if (!heights) return {};
				auto slope = heights->arcs.at(See(drawn->region, drawn->node).node.first + drawn->arc);
				if (back) std::swap(slope.up, slope.down);
				return slope;
			}
			double HeightOf(uint32_t region, uint32_t node)
			{
				auto const* const heights = HeightsOf(region, node);
				return heights ? heights->nodes.at(node % Roads::PerBlock) : 0;
			}
			// What of it is to be avoided, by the bits of Avoid; towards: driven to the node of the way.
			uint8_t Against(Way const& w, Roads::Arc const& a, bool towards = false)
			{
				if (!avoid) return 0;
				auto const& profile = ProfileOf(w, a);
				unsigned const is = (profile.is | (profile.kind == RoadKind::Motorway ? Avoid::Motorways : profile.kind == RoadKind::Ferry ? Avoid::Ferries : profile.kind == RoadKind::Steps ? Avoid::Steps : 0)) & avoid.what;
				if ((!avoid.up && !avoid.down) || profile.kind == RoadKind::Ferry) return uint8_t(is);
				auto const slope = SlopeOf(w);
				if (!slope) return uint8_t(is);
				auto const up = towards ? slope->down : slope->up, down = towards ? slope->up : slope->down;
				return uint8_t(is | ((avoid.up && up > avoid.up) || (avoid.down && down > avoid.down) ? Avoid::Steep : 0));
			}
			// Times as much as the time it takes. Near the ends there is often no other way than a path: no use in searching the whole
			// country for one.
			static double Price(uint8_t against, double toEnd)
			{
				return !against ? 1 : against & (Avoid::Tolls | Avoid::Motorways | Avoid::Ferries) ? 1000 : toEnd < 300 ? 4 : 10;
			}
			// A ship along a river or lake goes a few times a day, and not in winter: nobody walks by way of it unless there is no other.
			// A ferry to the other side is short.
			double Ship(Way const& w, Roads::Arc const& a) const { return by != Travel::Car && a.decimeters > 5000 && ProfileOf(w, a).kind == RoadKind::Ferry ? 4 : 1; }
			// The same road, as seen from its other end.
			std::optional<Way> Reverse(Way const& w)
			{
				auto const arc = See(w.region, w.node).Arcs()[w.arc];
				auto const end = See(w.region, arc.to);
				for (uint32_t i = 0; i < end.node.count; ++i)
				{
					auto const& a = end.Arcs()[i];
					if (a.to == w.node && a.decimeters == arc.decimeters && a.profile == arc.profile && a.back != arc.back) return Way{ w.region, arc.to, i };
				}
				return {};
			}
			Ring Line(Way const& w)
			{
				auto const from = See(w.region, w.node);
				auto const arc = from.Arcs()[w.arc];
				auto const to = See(w.region, arc.to);
				Ring line{ ToPoint(from.node) };
				if (auto const drawn = arc.back ? Reverse(w) : w)
				{
					auto const shapes = regions[w.region]->Shapes(drawn->node / Roads::PerBlock);
					auto const& s = shapes->at(See(w.region, drawn->node).node.first + drawn->arc).between;
					if (arc.back) line.insert(line.end(), s.rbegin(), s.rend());
					else line.insert(line.end(), s.begin(), s.end());
				}
				line.push_back(ToPoint(to.node));
				return line;
			}
			std::string Name(Way const& w)
			{
				auto const drawn = See(w.region, w.node).Arcs()[w.arc].back ? Reverse(w) : w;
				return drawn ? regions[w.region]->Shapes(drawn->node / Roads::PerBlock)->at(See(w.region, drawn->node).node.first + drawn->arc).name : std::string();
			}

			// The nearest road that can be used; several where they meet. A road across a border is in two regions.
			std::vector<End> Snap(Point p, double around = 1)
			{
				std::vector<std::pair<double, End>> best;
				double nearest = 2000;
				for (uint32_t region = 0; region < regions.size(); ++region)
				{
					auto& roads = *regions[region];
					std::vector<std::pair<double, size_t>> order;
					for (size_t b = 0; b < roads.Blocks(); ++b) if (double const d = roads.Distance(b, p); d <= nearest + around) order.push_back({ d, b });
					std::sort(order.begin(), order.end());
					for (auto const& [distance, b] : order)
					{
						if (distance > nearest + around) break;
						auto const block = roads.Load(b);
						auto const shapes = roads.Shapes(b);
						for (uint32_t n = 0; n < block->nodes.size(); ++n)
							for (uint32_t i = 0; i < block->nodes[n].count; ++i)
							{
								auto const& arc = block->arcs[block->nodes[n].first + i];
								auto const& profile = roads.Profiles()[arc.profile];
								if (arc.back || (!profile.Speed(by, false) && !profile.Speed(by, true))) continue;
								Point a = ToPoint(block->nodes[n]);
								double const k = Scale(p);
								double along = 0, length = 0, here = NoWay;
								Point at{};
								auto const& between = (*shapes)[block->nodes[n].first + i].between;
								for (size_t s = 0; s <= between.size(); ++s)
								{
									Point const e = s < between.size() ? between[s] : ToPoint(See(region, arc.to).node);
									double const dx = e.x - a.x, dy = e.y - a.y, l2 = dx * dx + dy * dy, l = std::sqrt(l2);
									double const t = l2 > 0 ? std::clamp(((p.x - a.x) * dx + (p.y - a.y) * dy) / l2, 0., 1.) : 0;
									Point const q{ a.x + dx * t, a.y + dy * t };
									if (double const d = std::hypot(p.x - q.x, p.y - q.y) * k; d < here) { here = d; along = length + l * t; at = q; }
									length += l;
									a = e;
								}
								if (here > nearest + around) continue;
								nearest = std::min(nearest, here);
								best.push_back({ here, { { region, uint32_t(b * Roads::PerBlock + n), i }, length > 0 ? along / length : 0, at, 0 } });
							}
					}
				}
				std::sort(best.begin(), best.end(), [](auto const& a, auto const& b) { return a.first < b.first; });
				std::vector<End> ends;
				for (auto const& [d, e] : best)
					if (d <= nearest + around && ends.size() < (around > 1 ? 250 : 16))
					{
						ends.push_back(e);
						if (around > 1) ends.back().away = (d - nearest) * 1.5;
					}
				return ends;
			}

			// Where an arc ends, under the numbers of the region that the place is in, and the arc as seen from there.
			struct Arrival { uint32_t region, node, back; Seen at; };
			Arrival Arrive(Way const& w)
			{
				auto const from = See(w.region, w.node);
				auto const arc = from.Arcs()[w.arc];
				Arrival a{ w.region, arc.to, None, See(w.region, arc.to) };
				if (a.at.node.outside)
					for (uint32_t r = 0; r < regions.size(); ++r)
						if (r != w.region) if (auto const other = regions[r]->Find(a.at.node.x, a.at.node.y)) if (auto const there = See(r, *other); !there.node.outside) { a = { r, *other, None, there }; break; }
				for (uint32_t i = 0; i < a.at.node.count && a.back == None; ++i)
					if (auto const& b = a.at.Arcs()[i]; b.decimeters == arc.decimeters && b.back != arc.back)
						if (auto const other = See(a.region, b.to).node; other.x == from.node.x && other.y == from.node.y) a.back = i;
				return a;
			}
			static bool Banned(Arrival const& a, uint32_t from, uint32_t to)
			{
				return !a.at.block->bans.empty() && std::binary_search(a.at.block->bans.begin(), a.at.block->bans.end(), std::array{ a.node << 8 | from, to });
			}
			static uint64_t Key(Way const& w) { return uint64_t(w.region) << 40 | uint64_t(w.node) << 8 | w.arc; }
			double Lights(Roads::Node const& n) const { return n.lights ? by == Travel::Car ? 10 : 5 : 0; }

			struct Leg { std::vector<Way> ways; double price{}; double from{}, to{}; }; // from, to: parts of the first and the last one

			std::optional<Leg> Search(std::vector<End> const& starts, std::vector<End> const& goals, bool all)
			{
				Point const begin = starts[0].at, target = goals[0].at;
				double const k = std::min(Scale(begin), Scale(target)) * 0.995;
				double const fastest = by == Travel::Car ? 115 / 3.6 : by == Travel::Bike ? 20 / 3.6 : 5 / 3.6;
				auto const Left = [&](Point p) { return std::hypot(p.x - target.x, p.y - target.y) * k; };

				std::vector<Label> labels;
				std::vector<uint32_t> table(1 << 12, None);
				using Entry = std::pair<float, uint32_t>;
				std::priority_queue<Entry, std::vector<Entry>, std::greater<>> open;
				auto const Slot = [&](Way const& w) {
					uint64_t h = (uint64_t(w.node) << 16 ^ uint64_t(w.region) << 8 ^ w.arc) * 0x9E3779B97F4A7C15ull;
					size_t i = size_t(h >> 32) & (table.size() - 1);
					while (table[i] != None && labels[table[i]].way != w) i = (i + 1) & (table.size() - 1);
					return i;
				};
				auto const Reach = [&](Way const& w, double cost, uint32_t parent, Point end) {
					size_t const slot = Slot(w);
					if (table[slot] != None && (labels[table[slot]].done || labels[table[slot]].cost <= float(cost))) return;
					table[slot] = uint32_t(labels.size());
					labels.push_back({ w, parent, float(cost), false });
					open.push({ float(cost + Left(end) / fastest), uint32_t(labels.size() - 1) });
					if (labels.size() * 2 < table.size()) return;
					table.assign(table.size() * 2, None);
					for (uint32_t i = 0; i < labels.size(); ++i) table[Slot(labels[i].way)] = i; // later ones are better ones
				};

				struct Goal { Way way; double seconds, part, away; };
				std::vector<Goal> ends;
				double bestCost = NoWay, bestTo = 0;
				uint32_t bestParent = None;
				Way bestWay{};
				for (auto const& g : goals)
				{
					auto const arc = See(g.way.region, g.way.node).Arcs()[g.way.arc];
					if (double const s = Seconds(g.way, arc) * Ship(g.way, arc) * Price(Against(g.way, arc), 0); s < NoWay) ends.push_back({ g.way, s * g.part, g.part, g.away });
					if (auto const r = Reverse(g.way)) { auto const back = See(r->region, r->node).Arcs()[r->arc]; if (double const s = Seconds(*r, back) * Ship(*r, back) * Price(Against(*r, back), 0); s < NoWay) ends.push_back({ *r, s * (1 - g.part), 1 - g.part, g.away }); }
				}
				std::vector<std::pair<Way, double>> froms; // where on the arc it starts
				auto const Begin = [&](Way const& w, double part, double away) {
					auto const arc = See(w.region, w.node).Arcs()[w.arc];
					double const s = Seconds(w, arc) * Ship(w, arc) * Price(Against(w, arc), 0);
					if (s >= NoWay) return;
					froms.push_back({ w, part });
					for (auto const& e : ends) if (e.way == w && e.part >= part && s * (e.part - part) + away + e.away < bestCost) { bestCost = s * (e.part - part) + away + e.away; bestWay = w; bestTo = e.part; bestParent = None; }
					Reach(w, s * (1 - part) + away, None, ToPoint(See(w.region, arc.to).node));
				};
				auto const Round = [&](Way const& w, double part) { // what it takes to turn round first
					if (std::isnan(heading) || by == Travel::Foot) return 0.;
					auto const rest = Cut(Line(w), std::min(part, 0.999), 1);
					return std::abs(Bend(heading, Out(rest))) > 110 ? by == Travel::Car ? 60. : 15. : 0.;
				};
				for (auto const& s : starts)
				{
					Begin(s.way, s.part, s.away + Round(s.way, s.part));
					if (auto const r = Reverse(s.way)) Begin(*r, 1 - s.part, s.away + Round(*r, 1 - s.part));
				}

				for (uint32_t count = 0; !open.empty(); ++count)
				{
					auto const [estimate, index] = open.top();
					open.pop();
					if (estimate >= bestCost) break;
					auto const label = labels[index];
					if (label.done || table[Slot(label.way)] != index) continue;
					labels[index].done = true;
					if (count % 1024 == 0 && stop && stop()) return {};

					auto const arrival = Arrive(label.way);
					auto const& [region, node, back, at] = arrival;
					if (by == Travel::Car && at.node.closed) continue;
					Point const here = ToPoint(at.node);
					double const cost = label.cost + Lights(at.node);
					double const middle = all || by != Travel::Car ? 0 : std::min(Left(here), std::hypot(here.x - begin.x, here.y - begin.y) * k);
					for (uint32_t i = 0; i < at.node.count; ++i)
					{
						auto const a = at.Arcs()[i];
						Way const next{ region, node, i };
						double seconds = Seconds(next, a);
						if (seconds >= NoWay || (i == back && at.node.count > 1)) continue;
						double now = cost + (i == back && by == Travel::Car ? 60 : 0); // turning round at a dead end
						seconds *= Ship(next, a);
						if (avoid) seconds *= Price(Against(next, a), std::min(Left(here), std::hypot(here.x - begin.x, here.y - begin.y) * k));
						if (dear)
							if (auto const it = dear->ways.find(Key(next)); it != dear->ways.end())
							{
								seconds *= it->second;
								if (!dear->ways.contains(Key(label.way))) now += dear->back;
							}
						// Far from both ends, small roads only cost time.
						if (middle > 6000)
						{
							auto const kind = ProfileOf(next, a).kind;
							if (kind > RoadKind::Secondary && kind != RoadKind::Link && kind != RoadKind::Ferry && (kind != RoadKind::Tertiary || middle > 25000)) continue;
							if (kind == RoadKind::Secondary && middle > 70000) continue;
						}
						if (by == Travel::Car && back != None && Banned(arrival, back, i)) continue;
						for (auto const& e : ends) if (e.way == next && now + e.seconds + e.away < bestCost) { bestCost = now + e.seconds + e.away; bestWay = next; bestTo = e.part; bestParent = index; }
						Reach(next, now + seconds, index, ToPoint(See(region, a.to).node));
					}
				}
				if (bestCost >= NoWay) return {};
				Leg leg;
				leg.price = bestCost;
				leg.to = bestTo;
				leg.ways.push_back(bestWay);
				for (uint32_t i = bestParent; i != None; i = labels[i].parent) leg.ways.push_back(labels[i].way);
				std::reverse(leg.ways.begin(), leg.ways.end());
				for (auto const& [way, part] : froms) if (way == leg.ways[0]) leg.from = part;
				return leg;
			}

			// How far it is from a route to the roads around it, or from them back to the route.
			struct Cost
			{
				double seconds{}, meters{}, price{}; // price: the seconds, and more on what is to be avoided
				Cost operator+(Cost o) const { return { seconds + o.seconds, meters + o.meters, price + o.price }; }
				Cost operator-(Cost o) const { return { seconds - o.seconds, meters - o.meters, price - o.price }; }
				Cost operator*(double k) const { return { seconds * k, meters * k, price * k }; }
				static Cost Wait(double seconds) { return { seconds, 0, seconds }; }
			};
			struct Around
			{
				struct Label { Way way; Cost cost; double limit; bool done; }; // cost: with all of the arc; limit: only this part of the arc counts
				double whole{}; // the limit that leaves all of an arc: 0 forward, 1 backward
				std::vector<Label> labels;
				std::unordered_map<uint64_t, uint32_t> table;
				// An arc of which only a part counts stands beside the same arc with all of it: that one may be reached later.
				static uint64_t Key(Way const& w, bool part) { return uint64_t(part) << 63 | Pathfinder::Key(w); }
			};
			// Forward, the arc of a label is driven away from its node, later parts of it behind the limit; backward, towards its node,
			// by way of parts before the limit. Both limits are counted in the direction of driving.
			std::optional<Cost> Length(Way const& w, bool towards, double part = 1)
			{
				auto arc = See(w.region, w.node).Arcs()[w.arc];
				arc.back ^= towards;
				double const s = Seconds(w, arc);
				if (s >= NoWay) return {};
				return Cost{ s, arc.decimeters / 10., s * Ship(w, arc) * Price(Against(w, arc, towards), NoWay) } * part;
			}
			bool Spread(Around& around, bool backward, Corridor const& corridor)
			{
				using Entry = std::pair<double, uint32_t>;
				std::priority_queue<Entry, std::vector<Entry>, std::greater<>> open;
				for (uint32_t i = 0; i < around.labels.size(); ++i) open.push({ around.labels[i].cost.price, i });
				for (uint32_t count = 0; !open.empty(); ++count)
				{
					auto const [price, index] = open.top();
					open.pop();
					auto const label = around.labels[index];
					if (label.done || price > label.cost.price) continue;
					around.labels[index].done = true;
					if (count % 1024 == 0 && stop && stop()) return false;
					auto const arrival = Arrive(label.way);
					auto const& [region, node, back, at] = arrival;
					if (by == Travel::Car && at.node.closed) continue;
					for (uint32_t i = 0; i < at.node.count; ++i)
					{
						if (i == back && at.node.count > 1) continue;
						if (by == Travel::Car && back != None && (backward ? Banned(arrival, i, back) : Banned(arrival, back, i))) continue;
						Way const next{ region, node, i };
						auto const length = Length(next, backward);
						if (!length || !corridor.Find(ToPoint(See(region, at.Arcs()[i].to).node))) continue;
						Add(around, next, label.cost + *length + Cost::Wait(Lights(at.node) + (i == back && by == Travel::Car ? 60 : 0)), around.whole, [&](uint32_t n) { open.push({ around.labels[n].cost.price, n }); });
					}
				}
				return true;
			}
			template <typename F> static void Add(Around& around, Way const& way, Cost cost, double limit, F const& added)
			{
				auto const [it, fresh] = around.table.try_emplace(Around::Key(way, limit != around.whole), uint32_t(around.labels.size()));
				if (fresh) around.labels.push_back({ way, cost, limit, false });
				else if (auto& l = around.labels[it->second]; !l.done && cost.price < l.cost.price) { l.cost = cost; l.limit = limit; }
				else return;
				added(it->second);
			}
			// The cheapest way from the route to a place, or from there back.
			std::optional<Cost> To(Around const& around, bool backward, std::vector<End> const& ends)
			{
				std::optional<Cost> best;
				auto const Try = [&](Way const& key, double part) { for (bool const some : { true, false }) {
					auto const it = around.table.find(Around::Key(key, some));
					if (it == around.table.end()) continue;
					auto const& l = around.labels[it->second];
					if (backward ? part > l.limit + 1e-9 : part < l.limit - 1e-9) continue;
					auto const spare = Length(key, backward, backward ? -part : part - 1);
					if (!spare) return;
					auto const cost = l.cost + *spare;
					if (!best || cost.price < best->price) best = cost;
				} };
				for (auto const& e : ends)
				{
					auto const other = Reverse(e.way);
					// Seen from the node where the driving starts, or, backward, where it ends.
					if (!backward) { Try(e.way, e.part); if (other) Try(*other, 1 - e.part); }
					else { Try(e.way, 1 - e.part); if (other) Try(*other, e.part); }
				}
				return best;
			}

			static double Bearing(Point a, Point b) { return std::atan2(b.x - a.x, a.y - b.y) * 180 / Pi; }
			// The fastest way from each point to the next. Empty when there is none; ends: the roads at the points.
			std::vector<Leg> Legs(std::vector<Point> const& through, std::vector<std::vector<End>>* ends = nullptr)
			{
				std::vector<Leg> legs;
				std::vector<End> from;
				for (size_t i = 0; i < through.size(); ++i)
				{
					// On the move, one may be on the other side of a divided road: look at both.
					auto to = Snap(through[i], i || std::isnan(heading) ? 1 : 20);
					if (to.empty()) return {};
					if (i)
					{
						auto leg = Search(from, to, false);
						// The nearest road may be cut off, as in a pedestrian zone: then another one close by. And then also far small roads.
						if (!leg && !(stop && stop())) leg = Search(from = Snap(through[i - 1], 300), to = Snap(through[i], 300), false);
						if (!leg && !(stop && stop())) leg = Search(from, to, true);
						if (!leg) return {};
						// Where big roads alone don't keep clear of it, small ones may.
						if (by == Travel::Car && avoid && std::any_of(leg->ways.begin(), leg->ways.end(), [&](Way const& w) { return Against(w, See(w.region, w.node).Arcs()[w.arc]); }))
							if (auto other = Search(from, to, true); other && other->price < leg->price) leg = std::move(other);
						legs.push_back(std::move(*leg));
					}
					if (ends) ends->push_back(to);
					from = std::move(to);
					if (i) heading = std::numeric_limits<double>::quiet_NaN();
				}
				return legs;
			}

			static double Bend(double from, double to) { return std::remainder(to - from, 360); }
			// The direction some meters into a line: its first bit is often drawn crooked.
			static double Out(Ring const& line)
			{
				size_t i = 1;
				while (i + 1 < line.size() && Apart(line[0], line[i]) < 12) ++i;
				return Bearing(line[0], line[i]);
			}
			static Turn TurnOf(double bend)
			{
				double const a = std::abs(bend);
				return a < 25 ? Turn::Straight : a > 165 ? Turn::Back : bend < 0 ? a < 55 ? Turn::SlightLeft : a < 125 ? Turn::Left : Turn::SharpLeft : a < 55 ? Turn::SlightRight : a < 125 ? Turn::Right : Turn::SharpRight;
			}

			struct Sign
			{
				std::string name, ref, toward;
				bool Empty() const { return name.empty() && ref.empty(); }
				bool Shares(Sign const& o) const
				{
					if (Empty() && o.Empty()) return true;
					if (!name.empty() && name == o.name) return true;
					for (size_t i = 0; i < ref.size();)
					{
						size_t const end = std::min(ref.find(';', i), ref.size());
						if ((";" + o.ref + ";").find(";" + ref.substr(i, end - i) + ";") != std::string::npos) return true;
						i = end + 1;
					}
					return false;
				}
			};
			// The regions have one text for each road: "Hamburger Straße (B 6, B 173)", "A 4", or where a ramp leads.
			static Sign Read(std::string text, RoadKind kind)
			{
				auto const IsRef = [](std::string_view t) {
					for (bool digit = false; ; t.remove_prefix(1))
					{
						if (t.empty() || t[0] == ',') { if (!digit) return false; if (t.empty()) return true; digit = false; continue; }
						if (t[0] >= '0' && t[0] <= '9') digit = true;
						else if (!(t[0] >= 'A' && t[0] <= 'Z') && t[0] != ' ' && t[0] != '/' && t[0] != '-') return false;
					}
				};
				auto const List = [](std::string t) { for (size_t i; (i = t.find(", ")) != std::string::npos;) t.replace(i, 2, ";"); return t; };
				if (IsRef(text)) return { {}, List(text), {} };
				if (size_t const i = text.rfind(" ("); i != std::string::npos && text.back() == ')')
					if (auto const inner = text.substr(i + 2, text.size() - i - 3); IsRef(inner)) return { text.substr(0, i), List(inner), {} };
				if (kind == RoadKind::Link && text.find("stra\xC3\x9F") == std::string::npos && text.find("Stra\xC3\x9F") == std::string::npos) return { {}, {}, text };
				return { text, {}, {} };
			}

			void Write(Leg const& leg, Route& route)
			{
				auto const& ways = leg.ways;
				std::vector<Sign> signs;
				std::vector<RoadKind> kinds;
				for (auto const& w : ways)
				{
					kinds.push_back(ProfileOf(w, See(w.region, w.node).Arcs()[w.arc]).kind);
					signs.push_back(Read(Name(w), kinds.back()));
				}
				auto const IsBig = [](RoadKind k) { return k == RoadKind::Motorway || k == RoadKind::Trunk; };
				auto const IsSmall = [](RoadKind k) { return k >= RoadKind::Service && k <= RoadKind::Steps; };
				auto const AfterLinks = [&](size_t i) { while (i < ways.size() && kinds[i] == RoadKind::Link) ++i; return i; };
				auto const SignAt = [&](size_t i) {
					auto sign = signs[i];
					if (kinds[i] != RoadKind::Link) return sign;
					size_t const end = AfterLinks(i);
					for (size_t k = i; k < end && sign.toward.empty(); ++k) sign.toward = signs[k].toward;
					if (end < ways.size())
					{
						if (sign.toward == signs[end].name) sign.toward.clear();
						if (sign.name.empty()) sign.name = signs[end].name;
						if (sign.ref.empty()) sign.ref = signs[end].ref;
					}
					return sign;
				};

				bool const goesOn = !route.steps.empty();
				bool heights = !goesOn || route.hasHeights; // false once a height is missing
				if (goesOn) route.steps.back().turn = Turn::Stop;
				double heading = 0;
				std::array<double, size_t(RoadKind::Link) + 1> of{}; // meters of each kind in the last step
				size_t told = 0; // the steps when it began
				int exits = 0;
				double entered = 0; // the heading before a roundabout
				bool round = false, slip = false; // slip: on a short link whose end has been told with its beginning
				auto const Set = [&](Sign sign) { auto& s = route.steps.back(); s.name = std::move(sign.name); s.ref = std::move(sign.ref); s.toward = std::move(sign.toward); };
				auto const Begin = [&](Turn turn, Sign sign) { route.steps.push_back({ turn, 0, {}, {}, {}, 0, 0, route.line.empty() ? 0 : route.line.size() - 1 }); Set(std::move(sign)); };
				for (size_t i = 0; i < ways.size(); ++i)
				{
					auto const& w = ways[i];
					auto const seen = See(w.region, w.node);
					auto const arc = seen.Arcs()[w.arc];
					auto const& profile = ProfileOf(w, arc);
					auto const kind = profile.kind;
					auto line = Line(w);
					double const out = Out(line);
					if (!i) { if (route.line.empty()) route.line.push_back(line[0]); if (goesOn) Set(SignAt(i)); else Begin(Turn::Start, SignAt(i)); }
					else
					{
						double const bend = Bend(heading, out), sharp = std::abs(bend);
						// Where else one could have gone, as the crow flies. An entrance beside a street is no choice.
						double nearest = 180, other = 0;
						bool leaves = false, choice = false;
						for (uint32_t a = 0; a < seen.node.count; ++a)
						{
							if (a == w.arc) continue;
							Way const o{ w.region, w.node, a };
							auto const& way = seen.Arcs()[a];
							if (Seconds(o, way) >= NoWay) continue;
							double const b = Bend(heading, Bearing(ToPoint(seen.node), ToPoint(See(w.region, way.to).node)));
							if (std::abs(b) > 165) continue; // where it came from
							auto const& there = ProfileOf(o, way);
							leaves |= !there.roundabout;
							if (IsSmall(there.kind) && !IsSmall(kind)) continue;
							choice = true;
							if (std::abs(b) < nearest) { nearest = std::abs(b); other = b; }
						}
						auto const before = kinds[i - 1];
						bool const link = kind == RoadKind::Link, same = signs[i].Shares(signs[i - 1]) && !(link && before == RoadKind::Link);
						size_t const end = AfterLinks(i);
						std::optional<Turn> tell;
						if (profile.roundabout)
						{
							if (!round) { round = true; exits = 0; entered = heading; tell = Turn::Roundabout; }
							else if (leaves) ++exits;
						}
						else if (round)
						{
							round = false;
							route.steps.back().exit = exits + 1;
							route.steps.back().out = route.line.size() - 1;
							route.steps.back().bend = Bend(entered, out);
							Set(SignAt(i));
						}
						else if (kind == RoadKind::Ferry) { if (before != kind) tell = Turn::Ferry; }
						else if (sharp > 165) tell = Turn::Back;
						else if (slip && !link) {}
						else if (link && before != kind && (IsBig(before) || (end < ways.size() && IsBig(kinds[end]))))
						{
							if (choice) tell = sharp >= 55 ? TurnOf(bend) : bend < other ? Turn::RampLeft : Turn::RampRight;
						}
						else if (link && before != kind && end < ways.size())
						{
							// The link that cuts a corner: what counts is the road at its end.
							auto const turn = TurnOf(Bend(heading, Out(Line(ways[end]))));
							if (choice && turn != Turn::Straight) { tell = turn; slip = true; }
						}
						else if (!link && before == RoadKind::Link && sharp < 55) { if (IsBig(kind)) tell = Turn::Merge; }
						else if (choice)
						{
							if (sharp >= 55) { if (!same || nearest < sharp + 35) tell = TurnOf(bend); }
							else if (sharp >= 25) { if (nearest < (same ? sharp : 60)) tell = TurnOf(bend); }
							else if (!same && nearest < 35) tell = bend < other ? Turn::SlightLeft : Turn::SlightRight;
						}
						if (!link) slip = false;
						if (tell) Begin(*tell, SignAt(i));
						else if (auto& s = route.steps.back(); s.name.empty() && s.ref.empty() && s.toward.empty() && s.meters < 300) Set(SignAt(i)); // a short bit without a name
						else if (s.ref.empty() && !link) s.ref = signs[i].ref; // it becomes a numbered road further on
					}
					heading = Out({ line.rbegin(), line.rend() }) + 180;
					// Only the part of the first and last road that is used.
					double const from = i ? 0 : leg.from, to = i + 1 < ways.size() ? 1 : leg.to;
					if (from > 0 || to < 1) line = Cut(line, from, to);
					if (!i && route.line.size() == 1 && route.steps.size() == 1) route.line[0] = line[0];
					if (uint8_t const limit = arc.back ? profile.limitBack : profile.limit; by == Travel::Car && (route.limits.empty() || route.limits.back().second != limit)) route.limits.emplace_back(route.line.size() - 1, limit);
					route.line.insert(route.line.end(), line.begin() + 1, line.end());
					double const meters = arc.decimeters / 10. * (to - from), seconds = Seconds(w, arc) * (to - from) + (i && seen.node.lights ? by == Travel::Car ? 10 : 5 : 0);
					if (told != route.steps.size()) { told = route.steps.size(); of = {}; }
					of[size_t(kind)] += meters;
					route.steps.back().kind = RoadKind(std::max_element(of.begin(), of.end()) - of.begin());
					route.steps.back().meters += meters;
					route.steps.back().seconds += seconds;
					if (unsigned const against = Against(w, arc)) for (size_t bit = 0; bit < 8; ++bit) if (against >> bit & 1) route.against[bit] += meters;
					route.unknown |= ((avoid.what & 15) && !regions[w.region]->KnowsRoads()) || ((avoid.up || avoid.down) && !regions[w.region]->KnowsHeights());
					// A driver doesn't ask for them, and reading them takes time.
					if (auto const slope = by == Travel::Car && !avoid.up && !avoid.down ? std::nullopt : SlopeOf(w); !slope) heights = false;
					else if (kind != RoadKind::Ferry)
					{
						double const start = HeightOf(w.region, w.node), rise = HeightOf(w.region, arc.to) - start;
						if (route.profile.empty()) route.profile.emplace_back(0, start + rise * from);
						route.profile.emplace_back(route.meters + meters, start + rise * to);
						route.climb += (std::max(0., rise) + slope->more) * (to - from);
						route.descent += (std::max(0., -rise) + slope->more) * (to - from);
						route.up = std::max(route.up, slope->up);
						route.down = std::max(route.down, slope->down);
					}
					route.meters += meters;
					route.seconds += seconds;
				}
				route.hasHeights = heights;
				Begin(Turn::Arrive, {});

				// Two turns in one go, as at a street with two carriageways, are one.
				auto const IsTurn = [](Turn t) { return t >= Turn::SlightLeft && t <= Turn::SharpRight; };
				for (size_t i = route.steps.size() - 1; i-- > 1;)
				{
					auto& s = route.steps[i];
					auto& next = route.steps[i + 1];
					if (s.meters > 30 || !IsTurn(s.turn) || !IsTurn(next.turn)) continue;
					Ring const back(route.line.rend() - std::ptrdiff_t(s.point) - 1, route.line.rend()), on(route.line.begin() + std::ptrdiff_t(next.point), route.line.end());
					if (back.size() < 2 || on.size() < 2) continue;
					auto const turn = TurnOf(Bend(Out(back) + 180, Out(on)));
					// Across and on: a driver needs both. On foot that is only the other side of the street.
					if (turn == Turn::Straight && (by == Travel::Car || s.meters > 20)) continue;
					next.turn = turn;
					next.point = s.point;
					next.meters += s.meters;
					next.seconds += s.seconds;
					route.steps.erase(route.steps.begin() + std::ptrdiff_t(i));
					auto& before = route.steps[i - 1];
					auto const& now = route.steps[i];
					if (turn != Turn::Straight || before.name != now.name || before.ref != now.ref) continue;
					before.meters += now.meters;
					before.seconds += now.seconds;
					route.steps.erase(route.steps.begin() + std::ptrdiff_t(i));
				}
			}

			static Ring Cut(Ring const& line, double from, double to)
			{
				double length = 0;
				for (size_t i = 1; i < line.size(); ++i) length += std::hypot(line[i].x - line[i - 1].x, line[i].y - line[i - 1].y);
				Ring out;
				double at = 0;
				from *= length;
				to *= length;
				for (size_t i = 1; i < line.size(); ++i)
				{
					double const l = std::hypot(line[i].x - line[i - 1].x, line[i].y - line[i - 1].y);
					auto const On = [&](double d) { double const t = l > 0 ? (d - at) / l : 0; return Point{ line[i - 1].x + (line[i].x - line[i - 1].x) * t, line[i - 1].y + (line[i].y - line[i - 1].y) * t }; };
					if (out.empty() && from <= at + l) out.push_back(On(from));
					if (!out.empty()) { if (to <= at + l) { out.push_back(On(to)); return out; } out.push_back(line[i]); }
					at += l;
				}
				if (out.size() < 2) out = { line.back(), line.back() };
				return out;
			}
		};
	}

	std::optional<Route> FindRoute(std::vector<std::shared_ptr<Roads>> const& regions, std::vector<Point> const& through, Travel by, std::function<bool()> const& stop, double heading, Avoid avoid)
	{
		Pathfinder finder{ regions, by, stop, {}, avoid };
		finder.heading = heading * 180 / Pi;
		Route route;
		route.heading = heading;
		auto const legs = finder.Legs(through);
		for (size_t i = 0; i < legs.size(); ++i)
		{
			finder.Write(legs[i], route);
			// On which side it is, unless the way leads right to it.
			auto const& line = route.line;
			if (auto const& place = through[i + 1]; line.size() > 1 && Meters(line.back(), place) > 8)
				route.steps.back().bend = Pathfinder::Bend(Pathfinder::Out({ line.rbegin(), line.rend() }) + 180, Pathfinder::Bearing(line.back(), place));
		}
		route.through = through;
		route.by = by;
		route.avoid = avoid;
		return route.line.empty() ? std::nullopt : std::optional(std::move(route));
	}

	std::vector<Route> FindAlternatives(std::vector<std::shared_ptr<Roads>> const& regions, Route const& route, std::function<bool()> const& stop)
	{
		std::vector<Route> found;
		if (route.through.size() != 2) return found;
		Pathfinder finder{ regions, route.by, stop, {}, route.avoid };
		finder.heading = route.heading * 180 / Pi;
		std::vector<std::vector<End>> ends;
		auto legs = finder.Legs(route.through, &ends);
		if (legs.empty()) return found;
		auto const IsElsewhere = [](Route const& a, Route const& b) {
			Corridor const near(b.line, std::clamp(b.meters / 100, 40., 250.));
			double away = 0, all = 0;
			for (size_t i = 1; i < a.line.size(); ++i)
			{
				Point const p = a.line[i - 1], q = a.line[i];
				double const length = Apart(p, q);
				all += length;
				if (!near.Find({ (p.x + q.x) / 2, (p.y + q.y) / 2 })) away += length;
			}
			return away > all * 0.25;
		};
		// The roads that are known cost more each time, until the fastest way is another one. Those near the ends don't: going round
		// the block there is not another way.
		double const margin = std::min(route.seconds / 10, 120.);
		Pathfinder::Dear dear{ {}, std::clamp(route.seconds / 50, 15., 120.) };
		finder.dear = &dear;
		finder.heading = route.heading * 180 / Pi;
		auto leg = std::move(legs[0]);
		for (int i = 0; i < 5 && found.size() < 3; ++i)
		{
			double all = 0, at = 0;
			for (auto const& w : leg.ways) all += finder.Seconds(w, finder.See(w.region, w.node).Arcs()[w.arc]);
			for (auto const& w : leg.ways)
			{
				auto const arc = finder.See(w.region, w.node).Arcs()[w.arc];
				at += finder.Seconds(w, arc);
				if (at > margin && at < all - margin && !finder.Against(w, arc)) dear.ways.try_emplace(Pathfinder::Key(w), 1.f).first->second *= 1.4f;
			}
			auto next = finder.Search(ends[0], ends[1], false);
			if (!next) break;
			leg = std::move(*next);
			Route other;
			finder.Write(leg, other);
			other.through = route.through;
			other.by = route.by;
			other.avoid = route.avoid;
			auto const Against = [](Route const& r) { return std::accumulate(r.against.begin(), r.against.end(), 0.); };
			if (other.seconds > route.seconds * 1.4 + 60 || Against(other) > Against(route) + 50) continue;
			if (IsElsewhere(other, route) && std::all_of(found.begin(), found.end(), [&](Route const& f) { return IsElsewhere(other, f); })) found.push_back(std::move(other));
		}
		std::sort(found.begin(), found.end(), [](Route const& a, Route const& b) { return a.seconds < b.seconds; });
		return found;
	}

	std::vector<Detour> FindAlong(std::vector<std::shared_ptr<Roads>> const& regions, std::vector<std::shared_ptr<Guide>> const& guides, std::vector<Point> const& through, Travel by,
		Wanted wanted, std::string_view query, double most, std::function<bool()> const& stop, Avoid avoid)
	{
		Pathfinder finder{ regions, by, stop, {}, avoid };
		std::vector<std::vector<End>> ends;
		auto const legs = finder.Legs(through, &ends);
		if (legs.empty()) return {};
		std::vector<Route> parts(legs.size());
		std::vector<Point> line;
		for (size_t i = 0; i < legs.size(); ++i) { finder.Write(legs[i], parts[i]); line.insert(line.end(), parts[i].line.begin(), parts[i].line.end()); }

		// The places nearby. Where there are too many to measure the way to each, the nearest ones of every part of the route.
		constexpr size_t Parts = 20, Measured = 300;
		Corridor const corridor(line, std::max(most, 100.));
		struct Candidate { Found place; double part; size_t rank; };
		std::vector<Candidate> places;
		for (auto const& g : guides)
			for (auto& f : g->Along(corridor, wanted, query))
			{
				double const part = corridor.Find(f.at)->part;
				places.push_back({ std::move(f), part, 0 });
			}
		if (places.size() > Measured)
		{
			std::sort(places.begin(), places.end(), [](auto const& a, auto const& b) { return a.place.score < b.place.score; });
			std::array<size_t, Parts> counts{};
			for (auto& p : places) p.rank = counts[std::min(Parts - 1, size_t(p.part * Parts))]++;
			std::stable_sort(places.begin(), places.end(), [](auto const& a, auto const& b) { return a.rank < b.rank; });
			places.resize(Measured);
		}
		std::sort(places.begin(), places.end(), [](auto const& a, auto const& b) { return a.part < b.part; }); // neighbors need the same blocks
		std::vector<std::vector<End>> at;
		for (auto const& p : places) { if (stop && stop()) return {}; at.push_back(finder.Snap(p.place.at)); }

		std::vector<std::optional<Detour>> best(places.size());
		std::vector<double> prices(places.size());
		double before = 0;
		for (size_t i = 0; i < legs.size() && !places.empty(); ++i)
		{
			auto const& ways = legs[i].ways;
			auto const Nothing = [](uint32_t) {};
			Pathfinder::Around out{ 0, {}, {} }, home{ 1, {}, {} };
			// Along the route itself it costs what the route costs.
			std::vector<Pathfinder::Cost> lengths;
			Pathfinder::Cost whole;
			for (size_t w = 0; w < ways.size(); ++w)
			{
				double const from = w ? 0 : legs[i].from, to = w + 1 < ways.size() ? 1 : legs[i].to;
				if (w) whole = whole + Pathfinder::Cost::Wait(finder.Lights(finder.See(ways[w].region, ways[w].node).node));
				auto const all = finder.Length(ways[w], false).value();
				Pathfinder::Add(out, ways[w], whole + all * (1 - from), from, Nothing);
				whole = whole + all * (to - from);
				lengths.push_back(whole);
			}
			for (size_t w = 0; w < ways.size(); ++w)
			{
				double const to = w + 1 < ways.size() ? 1 : legs[i].to;
				auto const other = finder.Reverse(ways[w]);
				if (!other) continue;
				auto const all = finder.Length(ways[w], false, to).value();
				Pathfinder::Add(home, *other, all + (whole - lengths[w]), to, Nothing);
			}
			// It can also set out, or arrive, in the other direction.
			auto const Ends = [&](Pathfinder::Around& around, bool backward, std::vector<End> const& list) {
				auto const Try = [&](Way const& w, double part) { // part: in the direction that leads away from the node of w
					if (auto const length = finder.Length(w, backward, 1 - part)) Pathfinder::Add(around, w, *length, backward ? 1 - part : part, Nothing);
				};
				for (auto const& e : list) { Try(e.way, e.part); if (auto const r = finder.Reverse(e.way)) Try(*r, 1 - e.part); }
			};
			Ends(out, false, ends[i]);
			Ends(home, true, ends[i + 1]);
			Corridor const roads(parts[i].line, std::max(most, 100.) * 1.25 + 500);
			if (!finder.Spread(out, false, roads) || !finder.Spread(home, true, roads)) return {};
			for (size_t p = 0; p < places.size(); ++p)
			{
				auto const there = finder.To(out, false, at[p]), back = finder.To(home, true, at[p]);
				if (!there || !back) continue;
				double const meters = std::max(0., there->meters + back->meters - whole.meters), seconds = std::max(0., there->seconds + back->seconds - whole.seconds);
				double const price = there->price + back->price - whole.price;
				if (meters > most || (best[p] && prices[p] <= price)) continue;
				prices[p] = price;
				best[p] = Detour{ {}, i, meters, seconds, before + there->meters };
			}
			before += whole.meters;
		}
		std::vector<Detour> found;
		for (size_t p = 0; p < places.size(); ++p)
			if (best[p]) { best[p]->place = std::move(places[p].place); found.push_back(std::move(*best[p])); }
		std::sort(found.begin(), found.end(), [](Detour const& a, Detour const& b) { return a.from < b.from; });
		return found;
	}
}
