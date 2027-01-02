#include "Labels.h"
#include "Transit.h"
#include <tuple>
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

		// In pixels. An even number, because the small letters of Segoe UI are half as high: their tops and feet are then both sharp.
		double PixelSize(TextStyle const& style, double dpi) { return std::max(1L, std::lround(style.size * dpi / 2)) * 2.0; }
		// The same for the same name wherever it comes from, and otherwise as good as random.
		uint32_t Mix(std::string_view text)
		{
			uint32_t h = 2166136261u;
			for (char const c : text) h = (h ^ uint8_t(c)) * 16777619u;
			return h;
		}

		// Which of these stay when they have to be this far apart: those that come before every other one that close. They are
		// sorted by what comes first. Nothing here depends on what else is on the screen or on what was there before, so moving the
		// map changes none of them, and zooming in only ever adds some.
		template <class T> std::vector<T> Thin(std::vector<T> const& all, double apart)
		{
			std::vector<T> kept;
			std::unordered_map<uint64_t, std::vector<Point>> cells;
			auto const key = [](int32_t x, int32_t y) { return uint64_t(uint32_t(x)) << 32 | uint32_t(y); };
			for (auto const& one : all)
			{
				Point const p = one.anchor;
				int32_t const x = int32_t(std::floor(p.x / apart)), y = int32_t(std::floor(p.y / apart));
				bool lone = true;
				for (int32_t i = 0; i < 9 && lone; ++i)
					if (auto const it = cells.find(key(x + i % 3 - 1, y + i / 3 - 1)); it != cells.end())
						lone = std::none_of(it->second.begin(), it->second.end(), [&](Point o) { return std::hypot(o.x - p.x, o.y - p.y) < apart; });
				cells[key(x, y)].push_back(p);
				if (lone) kept.push_back(one);
			}
			return kept;
		}

		// What moves a line of text to the nearest row of pixels.
		double ToRow(double y) { return std::round(y) - y; }

		struct Candidate { Name const* name; TileId tile; double importance; };

		constexpr double StreetZoom = 14; // from there on people look for streets
		constexpr double LinesZoom = 17.25, FewGoalsZoom = 18, GoalsZoom = 19; // from there on a platform tells its lines, where they go if it has few, and where many go
	}

	std::string InLines(std::string const& name)
	{
		if (size_t const end = name.find('\n'); end != name.npos) return name.substr(0, end) + "\n" + InLines(name.substr(end + 1)); // that stays
		constexpr int Most = 18; // letters in a line
		auto const Letters = [&](size_t from, size_t to) { return int(std::count_if(name.begin() + std::ptrdiff_t(from), name.begin() + std::ptrdiff_t(to), [](char c) { return (c & 0xC0) != 0x80; })); };
		int const all = Letters(0, name.size());
		if (all <= Most) return name;
		struct Cut { size_t end, next; double cost; size_t before; }; // the best way to end a line here
		std::vector<Cut> cuts{ { 0, 0, 0, 0 } };
		for (size_t i = 1, word = 0; i <= name.size(); ++i)
		{
			bool const last = i == name.size(), space = !last && name[i] == ' ', hyphen = !last && name[i - 1] == '-' && name[i] != ' ' && i - word > 3;
			if (!last && !space && !hyphen) continue;
			// "am", "St." and "An der" belong to what follows, and a hyphen holds more than a space.
			double const loose = last ? 0 : hyphen ? 30 : name[i - 1] == '-' || name[i - 1] == '(' ? 400 : name[i - 1] == '.' || Letters(word, i) <= 3 ? 150 : 0;
			double const wanted = double(all) / ((all + Most - 1) / Most);
			Cut best{ i, space ? i + 1 : i, 1e18, 0 };
			for (size_t c = 0; c < cuts.size(); ++c)
			{
				double const length = Letters(cuts[c].next, i), off = length - wanted, over = std::max(0.0, length - Most);
				double const cost = cuts[c].cost + off * off + over * over * 8 + loose;
				if (cost < best.cost) { best.cost = cost; best.before = c; }
			}
			cuts.push_back(best);
			word = best.next;
		}
		std::string lines;
		for (size_t c = cuts.size() - 1; c; c = cuts[c].before)
		{
			auto const from = cuts[cuts[c].before].next;
			lines = name.substr(from, cuts[c].end - from) + (lines.empty() ? "" : "\n") + lines;
		}
		return lines;
	}

	std::vector<uint64_t> MarkFresh(LabelSet& set, std::vector<uint64_t> const& before)
	{
		std::vector<uint64_t> keys;
		for (size_t i = 0; i < set.parts.size(); ++i)
		{
			auto const [key, first] = set.parts[i];
			keys.push_back(key);
			if (before.empty() || std::binary_search(before.begin(), before.end(), key)) continue;
			size_t const end = i + 1 < set.parts.size() ? set.parts[i + 1].first : set.vertices.size();
			for (size_t v = first; v < end; ++v) set.vertices[v].fresh = 1;
		}
		std::sort(keys.begin(), keys.end());
		return keys;
	}

	LabelSet PlaceLabels(Camera const& camera, std::vector<NamedTile> const& tiles, Shaper& shaper, Wanted highlight, uint32_t layers, Numbers const& numbers, std::vector<Note> const& notes, std::function<bool(NamedTile const&, Poi const&)> const& replaced, std::optional<Point> open, double textSize)
	{
		LabelSet out{ camera.center, camera.zoom, camera.bearing, {}, 0, {}, {} };
		double const scale = camera.Scale(), dpi = camera.dpi;

		std::vector<Candidate> candidates;
		for (auto const& tile : tiles) for (auto const& name : tile.mesh->names)
		{
			auto const& style = GetTextStyle(name.kind);
			if (camera.zoom < style.minZoom || camera.zoom > style.maxZoom) continue;
			if (name.kind == Text::RoadNumber && camera.zoom < (name.rank == 0 ? 7 : name.rank == 1 ? 9.5 : 12)) continue;
			double importance = double(name.kind) * 100 + name.rank;
			// Among streets their names come first. Then the numbers, and ponds and fountains last.
			if (camera.zoom >= StreetZoom && name.kind == Text::RoadNumber) importance = double(Text::Poi) * 100 + name.rank;
			if (camera.zoom >= StreetZoom && name.kind == Text::Water && name.line.size() == 1) importance = double(Text::Poi) * 100 + 50;
			candidates.push_back({ &name, tile.id, importance });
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
		auto const begin = [&](std::string_view text, int part, std::optional<Point> at = {}, std::optional<size_t> first = {}) {
			uint64_t key = Mix(text) * 31ull + uint64_t(part);
			if (at) key = (key * 1099511628211ull ^ uint64_t(std::lround(at->x * 67108864))) * 1099511628211ull ^ uint64_t(std::lround(at->y * 67108864));
			out.parts.push_back({ key, first.value_or(out.vertices.size()) });
		};
		auto const repeated = [&](Candidate const& c, Point p) {
			auto const it = placed.find(c.name->text);
			if (it == placed.end()) return false;
			double const apart = (c.name->kind == Text::RoadNumber && camera.zoom >= StreetZoom ? 420 : c.name->kind >= Text::RoadNumber ? 260 : 1e9) * dpi;
			return std::any_of(it->second.begin(), it->second.end(), [&](Point o) { return std::hypot(o.x - p.x, o.y - p.y) < apart; });
		};

		// Places are dots with the name below. One rule for all of them, whoever they come from: what people travel to and find
		// their way by, such as railway stations and hospitals, begins at one zoom, everything else at a closer one, and small things closer still. What was
		// chosen begins much further out. Where they are too close together, the more prominent one stays; close up, all are there.
		// The name is there when it has room, the dot always.
		// A stop of a timetable is one dot from afar. Close up, or while it is open, each of its platforms is there instead, whatever
		// is next to it, because that is where people have to go.
		struct Dot { TileMesh const* mesh; Poi const* poi; Point anchor, at; int grade{}; uint32_t mix{}; char const* letters{}; std::optional<MarkShape> symbol{}; };
		auto const isPlatform = [](Poi const& p) { return p.category == Category::Stops && p.energies && p.rank == Transit::PlatformRank; };
		auto const numberOf = [](std::string_view name) {
			auto const at = name.rfind(' ');
			auto const before = name.substr(0, at == name.npos ? 0 : at);
			return before.ends_with(", Track") || before.ends_with(", Platform") || before.ends_with(", Pier") ? std::string(name.substr(at + 1)) : std::string();
		};
		bool const some = highlight.category != Category::Other;
		auto const& placeStyle = GetTextStyle(Text::Poi);
		Wanted const stations{ Category::Stations, highlight.energies };
		auto const sizeOf = [&](Dot const& d) { return (isPlatform(*d.poi) ? 17 : IsStation(d.poi->category) ? camera.zoom >= 12 ? 18 : 14 : d.letters || d.symbol ? 16 : !some ? 7 : camera.zoom >= 12 ? 11 : 8) * dpi; };
		double const margin = 60 * dpi; // those just outside count, too
		std::vector<Dot> dots;
		auto const write = [&](Shape const& shape, Dot const& d, double size, double down, uint8_t color, uint8_t plain) {
			for (auto const& g : shape.glyphs) for (int i = 0; i < 4; ++i)
				out.vertices.push_back({ float(d.anchor.x), float(d.anchor.y), float((g.x + (i & 1 ? g.width : 0)) * size), float((g.y + (i & 2 ? g.height : 0)) * size + down), i & 1 ? g.u1 : g.u0, i & 2 ? g.v1 : g.v0, 0, color, plain });
		};
		auto const placeDots = [&] {
			if (!some && camera.zoom < LandmarkZoom) return;
			std::string opened; // the stop with the pin
			double least = std::max(2 * dpi, scale * std::cosh(Pi * (1 - 2 * camera.center.y)) / 40'075'017);
			if (open && camera.zoom >= PlatformsOpen) for (auto const& tile : tiles) for (auto const& p : tile.mesh->pois) if (p.category == Category::Stops && p.energies)
			{
				double const side = std::exp2(-tile.id.z), away = std::hypot((tile.id.x + p.x / double(TileExtent)) * side - open->x, (tile.id.y + p.y / double(TileExtent)) * side - open->y) * scale;
				if (away < least) { least = away; opened = StopOf(tile.mesh->NameOf(p)); }
			}
			std::vector<Dot> platforms;
			std::vector<Dot> regional; // the region's stations, also those that are not shown
			for (auto const& tile : tiles)
			{
				double const side = scale / std::exp2(tile.id.z);
				Point const origin{ tile.id.x * side - camera.center.x * scale, tile.id.y * side - camera.center.y * scale };
				for (auto const& p : tile.mesh->pois)
				{
					Point const anchor{ origin.x + p.x * side / TileExtent, origin.y + p.y * side / TileExtent };
					if (tile.mesh->fromRegion && IsStation(p.category)) regional.push_back({ tile.mesh.get(), &p, anchor, {} });
					auto const kind = tile.mesh->KindOf(p);
					// Everyone who rides needs the stops, so they come with the first places.
					int const own = Grade(kind), grade = (p.category == Category::Stops ? std::min(own, 1) : own) + !p.nameSize;
					if (!some && camera.zoom < PlaceZoom(grade)) continue;
					bool const urgent = !grade && p.category == Category::Health && (layers & Layers::Places); // a hospital, also where the layer with every doctor is off
					if (some ? !highlight.Has(p.category, p.energies) : (!(layers & LayerOf(p.category)) && !urgent) || (IsStation(p.category) && !stations.Has(p.category, p.energies))) continue;
					// Without a name, those that people look for anyway.
					bool const plain = IsStation(p.category) || p.category == Category::Toilets || p.category == Category::Parking || p.category == Category::Money || p.category == Category::Leisure;
					if (!p.nameSize && !some && !plain) continue;
					Point const at = camera.ToScreen(world(anchor));
					if (at.x < -margin || at.y < -margin || at.x > camera.width + margin || at.y > camera.height + margin) continue;
					if (replaced && !tile.mesh->fromRegion && p.category == Category::Stops && replaced(tile, p)) continue;
					// A railway station comes before the bus station next to it.
					bool const rail = !own && (kind == "station" || kind == "railway_station" || kind == "halt" || kind == "railway");
					Dot dot{ tile.mesh.get(), &p, anchor, at, grade, rail ? 0 : Mix(tile.mesh->NameOf(p)) };
					// What it is shows on its disc. Among chosen places that says nothing, and small things stay small.
					if (IsStation(p.category) || isPlatform(p) || (!some && own < SmallThing))
					{
						dot.letters = p.category == Category::Parking ? "P" : p.category == Category::Toilets ? "WC" : p.category == Category::Money ? "\u20AC" : nullptr;
						if (!dot.letters) dot.symbol = SymbolOf(p.category, kind);
					}
					if (p.category == Category::Stops && p.energies)
					{
						// Another stop of this name is far away.
						double const from = !opened.empty() && StopOf(tile.mesh->NameOf(p)) == opened ? std::max(camera.zoom * 4, Transit::PlatformZoom * 4.0) : camera.zoom * 4;
						if (isPlatform(p) && from >= p.energies) platforms.push_back(dot);
						else if (!isPlatform(p) && from < p.energies) dots.push_back(dot);
						continue;
					}
					dots.push_back(dot);
				}
			}
			// What a region knows, too, is shown as the region has it, or not at all. Stations often have another name or are of another kind there.
			std::unordered_map<std::string_view, std::vector<Dot const*>> known;
			for (auto const& d : dots) if (d.mesh->fromRegion && !IsStation(d.poi->category)) known[d.mesh->NameOf(*d.poi)].push_back(&d);
			if (!known.empty() || !regional.empty())
			{
				double const near = 60 / (40'075'017 / std::cosh(Pi * (1 - 2 * camera.center.y)) / scale); // meters, in pixels
				std::vector<Dot> kept;
				for (auto const& d : dots)
				{
					if (!d.mesh->fromRegion)
					{
						auto const close = [&](Dot const& o) { return std::hypot(o.anchor.x - d.anchor.x, o.anchor.y - d.anchor.y) < near; };
						if (IsStation(d.poi->category))
						{
							if (std::any_of(regional.begin(), regional.end(), [&](Dot const& o) { return close(o) && (o.poi->category == d.poi->category || o.mesh->NameOf(*o.poi) == d.mesh->NameOf(*d.poi)); })) continue;
						}
						else if (auto const it = known.find(d.mesh->NameOf(*d.poi)); it != known.end() && std::any_of(it->second.begin(), it->second.end(), [&](Dot const* o) {
							return o->poi->category == d.poi->category && close(*o); })) continue;
					}
					kept.push_back(d);
				}
				dots = std::move(kept);
			}
			std::sort(dots.begin(), dots.end(), [](Dot const& a, Dot const& b) { return std::tuple(a.grade, a.mix, a.anchor.x, a.anchor.y) < std::tuple(b.grade, b.mix, b.anchor.x, b.anchor.y); });
			bool const wide = !some || highlight.category == Category::Stations || IsStation(highlight.category);
			// Further out there is room for the name of nearly every one, and close up all are there.
			double const room = some ? 0 : std::clamp((17 - camera.zoom) / 2, 0., 1.) * 24;
			dots = Thin(dots, (camera.zoom >= 18 ? wide ? 19 : 12 : wide ? 26 + room : 16) * dpi);
			// The one of a stop that is nearest to the middle comes first and gets its name: at the edges the app's panels may lie over it.
			auto const off = [&](Dot const& d) { return std::hypot(d.at.x - camera.width / 2, d.at.y - camera.height / 2); };
			std::sort(platforms.begin(), platforms.end(), [&](Dot const& a, Dot const& b) { return std::tuple(off(a), a.mix) < std::tuple(off(b), b.mix); });
			dots.insert(dots.begin(), platforms.begin(), platforms.end());
			std::erase_if(dots, [&](Dot const& d) {
				double const half = sizeOf(d) / 2;
				Box const spot{ d.at.x - half, d.at.y - half, d.at.x + half, d.at.y + half };
				if (!isPlatform(*d.poi) && !taken.Free(spot)) return true; // below the name of a town
				taken.Take(spot);
				return false;
			});
			for (auto const& d : dots)
			{
				double const dot = sizeOf(d);
				begin(d.mesh->NameOf(*d.poi), 1, world(d.anchor));
				auto const number = isPlatform(*d.poi) ? numberOf(d.mesh->NameOf(*d.poi)) : std::string(d.letters ? d.letters : "");
				auto const color = MarkColor(int(MarkColor::Kinds) + int(d.poi->category) - 1);
				// The number of a track is on a square, that of a tram or bus platform on a disc: a main station has both.
				if (isPlatform(*d.poi) && d.symbol == MarkShape::Train && !number.empty())
				{
					double const left = std::round(d.at.x - dot / 2) - d.at.x, top = std::round(d.at.y - dot / 2) - d.at.y, side = std::round(dot);
					AddPlate(out.vertices, d.anchor, left, top, left + side, top + side, color);
				}
				else AddMark(out.vertices, MarkShape::Disc, d.anchor, dot / DiscShare, color);
				if (!number.empty())
				{
					double const size = PixelSize({ .size = number == "WC" ? 7.f : 10.f }, dpi);
					Shape const& shape = shaper.Get(number, true, false);
					float top = 1e9f, bottom = -1e9f; // in the middle of the disc, by its ink
					for (auto const& g : shape.glyphs) { top = std::min(top, g.y); bottom = std::max(bottom, g.y + g.height); }
					write(shape, d, size, std::round(-(top + bottom) / 2 * size), uint8_t(MarkColor::OnKind), 1);
				}
				else if (d.symbol) AddMark(out.vertices, *d.symbol, d.anchor, dot * 0.66, MarkColor::OnKind, 0, 0, true);
			}
		};
		// Those that people find their way by, platforms too, have their names before the roads do, and all other places after them.
		auto const isMain = [&](Dot const& d) { return !d.grade || isPlatform(*d.poi); };
		// Which lines leave from a platform, as small signs in the color of their vehicle. Very close up each one has a row that
		// tells where it goes. They stand below the platform or else above it, and where neither has room its card tells them.
		auto const nameLines = [&](Dot const& d, double& half, double& above, double& below) {
			if (camera.zoom < LinesZoom) return;
			struct Sign { uint8_t by; std::string name; std::vector<std::string> goals; };
			std::vector<Sign> signs;
			std::string_view rest = d.mesh->poiText.c_str() + d.poi->text + d.poi->nameSize + d.poi->kindSize;
			for (size_t end; (end = rest.find('\n')) != rest.npos; rest.remove_prefix(end + 1))
			{
				auto line = rest.substr(0, end);
				Sign sign{ uint8_t(line[0] - '0'), {}, {} };
				line.remove_prefix(1);
				size_t tab = line.find('\t');
				sign.name = line.substr(0, tab);
				while (tab != line.npos)
				{
					line.remove_prefix(tab + 1);
					tab = line.find('\t');
					std::string const goal(line.substr(0, tab));
					if (!sign.goals.empty() && sign.goals.back().size() + goal.size() < 26) sign.goals.back() += ", " + goal;
					else { if (!sign.goals.empty()) sign.goals.back() += ","; sign.goals.push_back(goal); }
				}
				signs.push_back(std::move(sign));
			}
			if (signs.empty()) return;
			double const size = PixelSize({ .size = 9 }, dpi * textSize), gap = std::round(2 * dpi), high = std::round(size * 1.3), row = high + gap;
			struct Piece { Shape const* shape; double left, top, width; uint8_t color; }; // in pixels from the corner of them all; a color: that of its plate
			auto const wide = [&](Shape const& shape) { return std::max(high, std::round(shape.width * size + 6 * dpi)); };
			for (bool const goals : { true, false })
			{
				if (goals && (camera.zoom < (signs.size() > 3 ? GoalsZoom : FewGoalsZoom) || signs.size() > 8)) continue;
				std::vector<Piece> pieces;
				double width = 0, height = 0;
				if (goals)
				{
					double column = 0;
					for (auto const& s : signs) column = std::max(column, wide(shaper.Get(s.name, true, false)));
					for (auto const& s : signs)
					{
						Shape const& shape = shaper.Get(s.name, true, false);
						pieces.push_back({ &shape, 0, height, column, uint8_t(int(MarkColor::Rides) + s.by) });
						for (size_t g = 0; g < s.goals.size(); ++g)
						{
							Shape const& words = shaper.Get(s.goals[g], false, false);
							pieces.push_back({ &words, column + 2 * gap, height + double(g) * row, words.width * size, 0 });
							width = std::max(width, column + 2 * gap + words.width * size);
						}
						width = std::max(width, column);
						height += double(std::max<size_t>(s.goals.size(), 1)) * row;
					}
				}
				else
				{
					constexpr size_t Most = 12;
					double left = 0;
					size_t begin = 0; // of the row
					std::vector<double> widths;
					auto const close = [&] { for (; begin < pieces.size(); ++begin) widths.push_back(left - gap); width = std::max(width, left - gap); height += row; left = 0; };
					for (size_t i = 0; i < signs.size(); ++i)
					{
						bool const last = i == Most - 1 && signs.size() > Most; // how many more there are
						Shape const& shape = shaper.Get(last ? "+" + std::to_string(signs.size() - i) : signs[i].name, true, false);
						double const own = wide(shape);
						if (left && left + own > 92 * dpi) close();
						pieces.push_back({ &shape, left, height, own, uint8_t(last ? 0 : int(MarkColor::Rides) + signs[i].by) });
						left += own + gap;
						if (last) break;
					}
					close();
					for (size_t i = 0; i < pieces.size(); ++i) pieces[i].left += std::round((width - widths[i]) / 2);
				}
				height -= gap;
				for (double const top : { below + gap, -above - gap - height })
				{
					Box const box{ d.at.x - width / 2 - gap, d.at.y + top, d.at.x + width / 2 + gap, d.at.y + top + height };
					if (!taken.Free(box)) continue;
					taken.Take(box);
					begin(d.mesh->NameOf(*d.poi), goals ? 3 : 4, world(d.anchor));
					double const x = std::round(d.at.x - width / 2) - d.at.x, y = std::round(d.at.y + top) - d.at.y;
					for (auto const& p : pieces)
					{
						double const left = x + p.left, line = y + p.top;
						if (p.color) AddPlate(out.vertices, d.anchor, left, line, left + p.width, line + high, MarkColor(p.color));
						double const middle = left + p.width / 2, foot = line + std::round(high / 2 + size * 0.35);
						for (auto const& g : p.shape->glyphs) for (int i = 0; i < 4; ++i)
							out.vertices.push_back({ float(d.anchor.x), float(d.anchor.y), float((g.x + (i & 1 ? g.width : 0)) * size + middle), float((g.y - g.base + (i & 2 ? g.height : 0)) * size + foot),
								i & 1 ? g.u1 : g.u0, i & 2 ? g.v1 : g.v0, 0, uint8_t(p.color ? MarkColor::White : MarkColor::Muted), uint8_t(p.color ? 1 : 0) });
					}
					half = std::max(half, width / 2);
					(top < 0 ? above : below) = top < 0 ? -top : top + height;
					return;
				}
			}
		};
		auto const nameDots = [&](bool main) {
			double const size = PixelSize(placeStyle, dpi * textSize);
			std::unordered_map<std::string, std::vector<Point>> stops; // where their names are
			for (auto const& d : dots)
			{
				auto const* const mesh = d.mesh;
				auto const* const poi = d.poi;
				Point const anchor = d.anchor, at = d.at;
				if (!some && isMain(d) != main) continue;
				double const dot = sizeOf(d);
				std::string name(mesh->NameOf(*poi)), text = name;
				if (isPlatform(*poi))
				{
					// One of them tells the name of the stop.
					std::string const stop = StopOf(name);
					text = onScreen(at) && std::none_of(stops[stop].begin(), stops[stop].end(), [&](Point o) { return std::hypot(o.x - at.x, o.y - at.y) < 400 * dpi; }) ? stop : std::string();
				}
				if (poi->category == Category::Fuel)
				{
					// Where a price comes from, the place is often a bit off.
					double nearest = 120 / 40'075'017. * std::cosh(Pi * (1 - 2 * camera.center.y));
					Note const* note = nullptr;
					auto const p = world(anchor);
					for (auto const& n : notes) if (double const away = std::hypot(n.at.x - p.x, n.at.y - p.y); away < nearest) { nearest = away; note = &n; }
					if (note) text = text.empty() ? note->text : note->text + "\n" + text;
				}
				double half = dot / 2, above = dot / 2, below = dot / 2;
				if (!text.empty() && out.names < 160 && camera.zoom >= 13) // further out the towns keep their names
				{
					Shape const& shape = shaper.Get(text, placeStyle.strong, true);
					double const hw = shape.width * size / 2 + 3 * dpi, top = at.y + dot / 2 + dpi, height = shape.height * size;
					Box const box{ at.x - hw, top, at.x + hw, top + height };
					double const air = some || isPlatform(*poi) ? 0 : 3 * dpi; // around it, so that names don't run together
					if (!shape.glyphs.empty() && taken.Free({ box.l - air, box.t, box.r + air, box.b + air }))
					{
						taken.Take(box);
						begin(text, 2, world(anchor));
						if (isPlatform(*poi)) stops[text].push_back(at);
						for (auto const& g : shape.glyphs) for (int i = 0; i < 4; ++i)
							out.vertices.push_back({ float(anchor.x), float(anchor.y), float((g.x + (i & 1 ? g.width : 0)) * size), float((g.y + (i & 2 ? g.height : 0)) * size + top - at.y + height / 2 + ToRow(top + height / 2 + g.base * size)),
								i & 1 ? g.u1 : g.u0, i & 2 ? g.v1 : g.v0, 0, uint8_t(some ? 0 : 1), {} });
						half = std::max(hw, half + 1e-6);
						below = top + height - at.y;
						++out.names;
					}
				}
				if (isPlatform(*poi)) nameLines(d, half, above, below);
				if (onScreen(at)) out.spots.push_back({ world(anchor), float(-half), float(-above), float(half), float(below), std::move(name), std::string(mesh->KindOf(*poi)) });
			}
		};
		// After the names of towns and before those of roads. Close up, the chosen places come before the towns, too.
		bool dotted = some && camera.zoom >= 13;
		if (dotted) { placeDots(); nameDots(true); }

		for (auto const& c : candidates)
		{
			if (!dotted && c.importance >= double(Text::Water) * 100) { dotted = true; placeDots(); nameDots(true); }
			if (out.names >= 120) break;
			auto const& style = GetTextStyle(c.name->kind);
			double const side = scale / std::exp2(c.tile.z), size = PixelSize(style, dpi * textSize);
			Point const origin{ c.tile.x * side - camera.center.x * scale, c.tile.y * side - camera.center.y * scale };
			auto const plane = [&](TilePoint p) { return Point{ origin.x + p.x * side / TileExtent, origin.y + p.y * side / TileExtent }; };
			uint8_t const color = style.onWater ? 2 : c.name->kind >= Text::Quarter ? 1 : 0;
			auto const corners = [&](Glyph const& g, Point anchor, double x, double y, double cs, double sn, bool turns, double down = 0) {
				for (int i = 0; i < 4; ++i)
				{
					double const px = (x + (i & 1 ? g.width : 0)) * size, py = (y + (i & 2 ? g.height : 0)) * size + down;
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
				begin(c.name->text, 5);
				for (auto const& g : shape.glyphs) corners(g, anchor, g.x, g.y, 1, 0, false, ToRow(at.y + g.base * size));
				out.spots.push_back({ world(anchor), float(-hw), float(-hh), float(hw), float(hh), c.name->text, std::string(KindName(c.name->kind)) });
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
			bool const isNumber = c.name->kind == Text::RoadNumber;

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
			double const step = isNumber && camera.zoom >= StreetZoom ? 75 * dpi : std::max(300 * dpi, width * 2); // the numbers give way to the names
			for (int k = 0; k < 40; ++k)
			{
				double const shift = (k + 1) / 2 * step;
				if (shift > length / 2) break;
				double const middle = length / 2 + (k & 1 ? shift : -shift);
				Point direction;
				Point const center = along(middle, direction), at = camera.ToScreen(world(center));
				if (!onScreen(at) || repeated(c, at)) continue;
				if (isNumber)
				{
					// As on the road: white on blue, black on yellow or on white, with a thin rim. Its edges are on whole pixels.
					double const rim = std::max(1.0, std::round(dpi)), hw = std::round(width / 2 + 4 * dpi), hh = std::round(size * 0.62), x = std::round(at.x) - at.x, y = std::round(at.y) - at.y;
					Box const box{ at.x - hw - rim, at.y - hh - rim, at.x + hw + rim, at.y + hh + rim };
					if (!taken.Free(box)) continue;
					taken.Take(box);
					begin(c.name->text, 6);
					auto const ink = c.name->rank == 0 ? MarkColor::White : MarkColor::SignInk;
					AddPlate(out.vertices, center, x - hw - rim, y - hh - rim, x + hw + rim, y + hh + rim, ink);
					AddPlate(out.vertices, center, x - hw, y - hh, x + hw, y + hh, c.name->rank == 0 ? MarkColor::SignBlue : c.name->rank == 1 ? MarkColor::SignYellow : MarkColor::White);
					float top = 1e9f, bottom = -1e9f;
					for (auto const& g : shape.glyphs) { top = std::min(top, g.y); bottom = std::max(bottom, g.y + g.height); }
					double const down = y + std::round(-(top + bottom) / 2 * size);
					for (auto const& g : shape.glyphs) for (int i = 0; i < 4; ++i)
						out.vertices.push_back({ float(center.x), float(center.y), float((g.x + (i & 1 ? g.width : 0)) * size + x), float((g.y + (i & 2 ? g.height : 0)) * size + down), i & 1 ? g.u1 : g.u0, i & 2 ? g.v1 : g.v0, 0, uint8_t(ink), 1 });
					placed[c.name->text].push_back(at);
					++out.names;
					continue;
				}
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
				begin(c.name->text, 7, {}, mark);
				++out.names;
			}
		}
		if (!dotted) { placeDots(); nameDots(true); }
		if (!some) nameDots(false);

		auto const& style = GetTextStyle(Text::Number);
		if (!(layers & Layers::HouseNumbers) || camera.zoom < style.minZoom) return out;
		struct House { std::string_view text; Point anchor, at; };
		std::vector<House> houses;
		auto const add = [&](std::string_view text, Point anchor) {
			Point const at = camera.ToScreen(world(anchor));
			if (at.x > -margin && at.y > -margin && at.x < camera.width + margin && at.y < camera.height + margin) houses.push_back({ text, anchor, at });
		};
		for (auto const& tile : tiles)
		{
			double const side = scale / std::exp2(tile.id.z);
			Point const origin{ tile.id.x * side - camera.center.x * scale, tile.id.y * side - camera.center.y * scale };
			for (auto const& n : tile.mesh->numbers) add(tile.mesh->TextOf(n), { origin.x + n.x * side / TileExtent, origin.y + n.y * side / TileExtent });
		}
		for (auto const& [text, at] : numbers) add(text, { (at.x - camera.center.x) * scale, (at.y - camera.center.y) * scale });
		std::sort(houses.begin(), houses.end(), [](House const& a, House const& b) { return std::tuple(Mix(a.text), a.anchor.x, a.anchor.y) < std::tuple(Mix(b.text), b.anchor.x, b.anchor.y); });
		double const size = PixelSize(style, dpi * textSize);
		// From further out they stand closer together than one can read, so fewer are shown.
		double const apart = std::clamp(17 - camera.zoom, 0., 1.5) * 8 * dpi;
		auto const color = uint8_t(camera.zoom < 17 ? MarkColor::Faint : MarkColor::Muted);
		houses = Thin(houses, 14 * dpi + apart * 2);
		size_t count = 0;
		for (auto const& h : houses)
		{
			if (count >= 800) break;
			auto& same = placed[h.text]; // a house and the shops in it all carry its number
			if (std::any_of(same.begin(), same.end(), [&](Point o) { return std::hypot(o.x - h.at.x, o.y - h.at.y) < 40 * dpi; })) continue;
			Shape const& shape = shaper.Get(std::string(h.text), style.strong, false);
			double const hw = shape.width * size / 2 + 2 * dpi + apart, hh = shape.height * size / 2 + apart / 2;
			Box const box{ h.at.x - hw, h.at.y - hh, h.at.x + hw, h.at.y + hh };
			if (shape.glyphs.empty() || !taken.Free(box)) continue;
			taken.Take(box);
			same.push_back(h.at);
			begin(h.text, 8, world(h.anchor));
			for (auto const& g : shape.glyphs) for (int i = 0; i < 4; ++i)
				out.vertices.push_back({ float(h.anchor.x), float(h.anchor.y), float((g.x + (i & 1 ? g.width : 0)) * size), float((g.y + (i & 2 ? g.height : 0)) * size + ToRow(h.at.y + g.base * size)),
					i & 1 ? g.u1 : g.u0, i & 2 ? g.v1 : g.v0, 0, color, {} });
			++count;
		}
		out.names += count;
		return out;
	}
}
