// Chooses which names fit on the screen and where their letters go.
#pragma once
#include "Cover.h"
#include "Tile.h"
#include <memory>

namespace carto
{
	// One letter as a picture in the glyph atlas. Its box is relative to the middle of the name, in font units of 1 DIP size.
	struct Glyph { float x, y, width, height, u0, v0, u1, v1; };

	struct Shape { std::vector<Glyph> glyphs; float width{}, height{}; };

	struct Shaper
	{
		virtual ~Shaper() = default;
		// wrap: may break into lines. The result stays valid as long as the shaper.
		virtual Shape const& Get(std::string const& text, bool strong, bool wrap) = 0;
	};

	// The anchor lies on the map, in pixels from LabelSet::center at LabelSet::zoom. The offset is in screen pixels;
	// with turns set it turns with the map.
	struct LabelVertex { float ax, ay, ox, oy, u, v; uint8_t turns, color, unused[2]; };

	struct LabelSet
	{
		Point center;
		double zoom{}, bearing{};
		std::vector<LabelVertex> vertices; // four to a letter
		size_t names{};
	};

	struct NamedTile { TileId id; std::shared_ptr<TileMesh const> mesh; };

	LabelSet PlaceLabels(Camera const& camera, std::vector<NamedTile> const& tiles, Shaper& shaper);
}
