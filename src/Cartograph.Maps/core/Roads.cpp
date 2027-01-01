#include "Roads.h"
#include "Cursor.h"
#include <algorithm>
#include <cmath>
#include <cstring>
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
			Block b{ at, 0, c.Small(), c.Small(), 0, 0, 0, 0 };
			for (auto const v : { &b.x, &b.y, &b.width, &b.height }) *v = c.Small();
			at += b.size;
			roads->m_blocks.push_back(b);
		}
		for (auto& b : roads->m_blocks) { b.shapesAt = at; at += b.shapesSize; }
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
		if (m_nodes.size() > 400) m_nodes.clear(); // about 6 MB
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

		struct End { Way way; double part; Point at; }; // on an arc in its drawn direction, this far along it

		struct Pathfinder
		{
			std::vector<std::shared_ptr<Roads>> const& regions;
			Travel by;
			std::function<bool()> const& stop;

			struct Seen { std::shared_ptr<Roads::Nodes const> block; Roads::Node node; Roads::Arc const* Arcs() const { return block->arcs.data() + node.first; } };
			struct Label { Way way; uint32_t parent; float cost; bool done; };
			static constexpr uint32_t None = ~0u;

			// The block of the last node is mostly the block of the next one.
			std::shared_ptr<Roads::Nodes const> last;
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
			std::vector<End> Snap(Point p)
			{
				std::vector<std::pair<double, End>> best;
				double nearest = 2000;
				for (uint32_t region = 0; region < regions.size(); ++region)
				{
					auto& roads = *regions[region];
					std::vector<std::pair<double, size_t>> order;
					for (size_t b = 0; b < roads.Blocks(); ++b) if (double const d = roads.Distance(b, p); d <= nearest + 1) order.push_back({ d, b });
					std::sort(order.begin(), order.end());
					for (auto const& [distance, b] : order)
					{
						if (distance > nearest + 1) break;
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
								if (here > nearest + 1) continue;
								nearest = std::min(nearest, here);
								best.push_back({ here, { { region, uint32_t(b * Roads::PerBlock + n), i }, length > 0 ? along / length : 0, at } });
							}
					}
				}
				std::sort(best.begin(), best.end(), [](auto const& a, auto const& b) { return a.first < b.first; });
				std::vector<End> ends;
				for (auto const& [d, e] : best)
					if (d <= nearest + 1 && ends.size() < 16) ends.push_back(e);
				return ends;
			}

			struct Leg { std::vector<Way> ways; double seconds{}; double from{}, to{}; }; // from, to: parts of the first and the last one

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

				struct Goal { Way way; double seconds, part; };
				std::vector<Goal> ends;
				double bestCost = NoWay, bestTo = 0;
				uint32_t bestParent = None;
				Way bestWay{};
				for (auto const& g : goals)
				{
					auto const arc = See(g.way.region, g.way.node).Arcs()[g.way.arc];
					if (double const s = Seconds(g.way, arc); s < NoWay) ends.push_back({ g.way, s * g.part, g.part });
					if (auto const r = Reverse(g.way)) { auto const back = See(r->region, r->node).Arcs()[r->arc]; if (double const s = Seconds(*r, back); s < NoWay) ends.push_back({ *r, s * (1 - g.part), 1 - g.part }); }
				}
				std::vector<std::pair<Way, double>> froms; // where on the arc it starts
				auto const Begin = [&](Way const& w, double part) {
					auto const arc = See(w.region, w.node).Arcs()[w.arc];
					double const s = Seconds(w, arc);
					if (s >= NoWay) return;
					froms.push_back({ w, part });
					for (auto const& e : ends) if (e.way == w && e.part >= part && s * (e.part - part) < bestCost) { bestCost = s * (e.part - part); bestWay = w; bestTo = e.part; bestParent = None; }
					Reach(w, s * (1 - part), None, ToPoint(See(w.region, arc.to).node));
				};
				for (auto const& s : starts) { Begin(s.way, s.part); if (auto const r = Reverse(s.way)) Begin(*r, 1 - s.part); }

				for (uint32_t count = 0; !open.empty(); ++count)
				{
					auto const [estimate, index] = open.top();
					open.pop();
					if (estimate >= bestCost) break;
					auto const label = labels[index];
					if (label.done || table[Slot(label.way)] != index) continue;
					labels[index].done = true;
					if (count % 1024 == 0 && stop && stop()) return {};

					auto const arc = See(label.way.region, label.way.node).Arcs()[label.way.arc];
					uint32_t region = label.way.region, node = arc.to, back = None;
					auto at = See(region, node);
					if (at.node.outside)
						for (uint32_t r = 0; r < regions.size(); ++r)
							if (r != region) if (auto const other = regions[r]->Find(at.node.x, at.node.y)) if (auto const there = See(r, *other); !there.node.outside) { region = r; node = *other; at = there; break; }
					// The road it came on, here under the numbers of this region.
					auto const tail = See(label.way.region, label.way.node).node;
					for (uint32_t i = 0; i < at.node.count && back == None; ++i)
						if (auto const& a = at.Arcs()[i]; a.decimeters == arc.decimeters && a.back != arc.back)
							if (auto const other = See(region, a.to).node; other.x == tail.x && other.y == tail.y) back = i;
					if (by == Travel::Car && at.node.closed) continue;
					Point const here = ToPoint(at.node);
					double const cost = label.cost + (at.node.lights ? by == Travel::Car ? 10 : 5 : 0);
					double const middle = all || by != Travel::Car ? 0 : std::min(Left(here), std::hypot(here.x - begin.x, here.y - begin.y) * k);
					for (uint32_t i = 0; i < at.node.count; ++i)
					{
						auto const a = at.Arcs()[i];
						Way const next{ region, node, i };
						double const seconds = Seconds(next, a);
						if (seconds >= NoWay || (i == back && at.node.count > 1)) continue;
						double const now = cost + (i == back && by == Travel::Car ? 60 : 0); // turning round at a dead end
						// Far from both ends, small roads only cost time.
						if (middle > 6000)
						{
							auto const kind = ProfileOf(next, a).kind;
							if (kind > RoadKind::Secondary && kind != RoadKind::Link && kind != RoadKind::Ferry && (kind != RoadKind::Tertiary || middle > 25000)) continue;
							if (kind == RoadKind::Secondary && middle > 70000) continue;
						}
						if (by == Travel::Car && back != None && !at.block->bans.empty() && std::binary_search(at.block->bans.begin(), at.block->bans.end(), std::array{ node << 8 | back, i })) continue;
						for (auto const& e : ends) if (e.way == next && now + e.seconds < bestCost) { bestCost = now + e.seconds; bestWay = next; bestTo = e.part; bestParent = index; }
						Reach(next, now + seconds, index, ToPoint(See(region, a.to).node));
					}
				}
				if (bestCost >= NoWay) return {};
				Leg leg;
				leg.seconds = bestCost;
				leg.to = bestTo;
				leg.ways.push_back(bestWay);
				for (uint32_t i = bestParent; i != None; i = labels[i].parent) leg.ways.push_back(labels[i].way);
				std::reverse(leg.ways.begin(), leg.ways.end());
				for (auto const& [way, part] : froms) if (way == leg.ways[0]) leg.from = part;
				return leg;
			}

			static double Bearing(Point a, Point b) { return std::atan2(b.x - a.x, a.y - b.y) * 180 / Pi; }
			static double Bend(double from, double to) { return std::remainder(to - from, 360); }
			// The direction some meters into a line: its first bit is often drawn crooked.
			static double Out(Ring const& line)
			{
				size_t i = 1;
				while (i + 1 < line.size() && Apart(line[0], line[i]) < 12) ++i;
				return Bearing(line[0], line[i]);
			}
			static std::string_view Plain(std::string_view name) { return name.substr(0, name.find(" (")); } // without the number of the road
			static Turn TurnOf(double bend)
			{
				double const a = std::abs(bend);
				return a < 25 ? Turn::Straight : a > 165 ? Turn::Back : bend < 0 ? a < 55 ? Turn::SlightLeft : a < 125 ? Turn::Left : Turn::SharpLeft : a < 55 ? Turn::SlightRight : a < 125 ? Turn::Right : Turn::SharpRight;
			}

			void Write(Leg const& leg, Route& route)
			{
				double heading = 0;
				int exits = 0;
				bool round = false;
				std::string name;
				auto const Begin = [&](Turn turn) { route.steps.push_back({ turn, 0, name, 0, 0, route.line.empty() ? 0 : route.line.size() - 1 }); };
				for (size_t i = 0; i < leg.ways.size(); ++i)
				{
					auto const& w = leg.ways[i];
					auto const seen = See(w.region, w.node);
					auto const arc = seen.Arcs()[w.arc];
					auto const& profile = ProfileOf(w, arc);
					auto line = Line(w);
					double const out = Out(line);
					auto const before = name;
					name = Name(w);
					if (!i) { if (route.line.empty()) route.line.push_back(line[0]); Begin(Turn::Start); }
					else
					{
						double const bend = Bend(heading, out);
						// Where else one could have gone, as the crow flies.
						double nearest = 180, other = 0;
						bool leaves = false;
						size_t choices = 0;
						for (uint32_t a = 0; a < seen.node.count; ++a)
						{
							if (a == w.arc) continue;
							Way const o{ w.region, w.node, a };
							auto const& way = seen.Arcs()[a];
							if (Seconds(o, way) >= NoWay) continue;
							double const b = Bend(heading, Bearing(ToPoint(seen.node), ToPoint(See(w.region, way.to).node)));
							if (std::abs(b) > 165) continue; // where it came from
							++choices;
							leaves |= !ProfileOf(o, way).roundabout;
							if (std::abs(b) < std::abs(nearest)) { nearest = b; other = b; }
						}
						if (profile.roundabout)
						{
							if (!round) { round = true; exits = 0; Begin(Turn::Roundabout); }
							else if (leaves) ++exits;
						}
						else if (round)
						{
							round = false;
							route.steps.back().exit = exits + 1;
							route.steps.back().name = name;
						}
						else if (profile.kind == RoadKind::Ferry && route.steps.back().turn != Turn::Ferry) Begin(Turn::Ferry);
						else
						{
							bool const same = Plain(name) == Plain(before);
							auto turn = TurnOf(bend);
							if (turn == Turn::Straight && choices && std::abs(nearest) < 35 && !same) turn = bend < other ? Turn::SlightLeft : Turn::SlightRight;
							bool const tell = turn == Turn::Back || (choices && turn != Turn::Straight && (!same || (std::abs(bend) > 55 && std::abs(nearest) < std::abs(bend)))) || (!same && !name.empty());
							if (tell) Begin(turn);
						}
					}
					heading = Out({ line.rbegin(), line.rend() }) + 180;
					// Only the part of the first and last road that is used.
					double const from = i ? 0 : leg.from, to = i + 1 < leg.ways.size() ? 1 : leg.to;
					if (from > 0 || to < 1) line = Cut(line, from, to);
					if (!i && route.line.size() == 1 && route.steps.size() == 1) route.line[0] = line[0];
					route.line.insert(route.line.end(), line.begin() + 1, line.end());
					double const meters = arc.decimeters / 10. * (to - from), seconds = Seconds(w, arc) * (to - from) + (i && seen.node.lights ? by == Travel::Car ? 10 : 5 : 0);
					route.steps.back().meters += meters;
					route.steps.back().seconds += seconds;
					route.meters += meters;
					route.seconds += seconds;
				}
				name.clear();
				Begin(Turn::Arrive);
				// A name that changes again at once is not worth a word.
				for (size_t i = route.steps.size() - 1; i-- > 1;)
				{
					auto const& s = route.steps[i];
					if (s.turn != Turn::Straight || s.meters > 60 || route.steps[i + 1].turn != Turn::Straight) continue;
					route.steps[i - 1].meters += s.meters;
					route.steps[i - 1].seconds += s.seconds;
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

	std::optional<Route> FindRoute(std::vector<std::shared_ptr<Roads>> const& regions, std::vector<Point> const& through, Travel by, std::function<bool()> const& stop)
	{
		Pathfinder finder{ regions, by, stop, {} };
		Route route;
		std::vector<End> from;
		for (size_t i = 0; i < through.size(); ++i)
		{
			auto to = finder.Snap(through[i]);
			if (to.empty()) return {};
			if (i)
			{
				auto leg = finder.Search(from, to, false);
				if (!leg && !(stop && stop())) leg = finder.Search(from, to, true);
				if (!leg) return {};
				finder.Write(*leg, route);
			}
			from = std::move(to);
		}
		return route.line.empty() ? std::nullopt : std::optional(std::move(route));
	}
}
