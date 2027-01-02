// Chooses which names fit on the screen and where their letters go.
#pragma once
#include "Cover.h"
#include "Marks.h"
#include "Tile.h"
#include <functional>
#include <memory>

namespace carto
{
	// One letter as a picture in the glyph atlas. Its box is relative to the middle of the name, in font units of 1 DIP size.
	// base: where its line of text stands.
	struct Glyph { float x, y, width, height, u0, v0, u1, v1, base{}; };

	struct Shape { std::vector<Glyph> glyphs; float width{}, height{}; };

	// A long name with its line breaks: at spaces and after hyphens, never within a word nor right after a short one, and into
	// lines of similar length.
	std::string InLines(std::string const& name);

	struct Shaper
	{
		virtual ~Shaper() = default;
		// wrap: may break into lines. The result stays valid as long as the shaper.
		virtual Shape const& Get(std::string const& text, bool strong, bool wrap) = 0;
	};

	// Something on the map that can be tapped. The box is in screen pixels around the place.
	struct Spot { Point at; float left, top, right, bottom; std::string name, kind; };

	struct LabelSet
	{
		Point center;
		double zoom{}, bearing{};
		std::vector<LabelVertex> vertices; // four to a letter
		size_t names{};
		std::vector<Spot> spots;
		struct Part { uint64_t key; size_t first; }; // a name or a sign: the same key wherever the map is, and its first vertex
		std::vector<Part> parts;
	};

	// Marks what was not there `before`, so that it fades in. Returns the keys of all, sorted, for the next time.
	std::vector<uint64_t> MarkFresh(LabelSet& set, std::vector<uint64_t> const& before);

	struct NamedTile { TileId id; std::shared_ptr<TileMesh const> mesh; };

	using Numbers = std::vector<std::pair<std::string, Point>>; // of houses

	// What is written above the name of a station near this point: its price.
	struct Note { Point at; std::string text; };

	// Every place of the highlighted category gets a dot, and comes before all names. Else the layers say which places there are.
	// `replaced` tells the stops that stand in a timetable, too, which has them in a tile of its own.
	// At `open` is the pin: the platforms of a stop there are shown from any zoom on.
	// House numbers come last; `numbers` are more than those of the tiles.
	LabelSet PlaceLabels(Camera const& camera, std::vector<NamedTile> const& tiles, Shaper& shaper, Wanted highlight = {}, uint32_t layers = Layers::All, Numbers const& numbers = {}, std::vector<Note> const& notes = {}, std::function<bool(NamedTile const&, Poi const&)> const& replaced = {}, std::optional<Point> open = {}, double textSize = 1);
}
