// Turns one vector tile (Mapbox Vector Tile, already unzipped) into triangles and names. Done once per tile.
#pragma once
#include "Style.h"
#include <span>
#include <string>
#include <vector>

namespace carto
{
	constexpr int TileExtent = 4096;

	// Fill: a = color index. Line: a, b = offset across the line, c = along its round end, d = across; 128 is zero, 63 is one.
	struct Vertex { int16_t x, y; uint8_t a, b, c, d; };

	struct Batch { Line line; uint32_t firstIndex, indexCount, baseVertex; }; // Line::None: the tile's fills

	struct TilePoint { float x, y; };

	struct Name { Text kind; int rank; std::string text; std::vector<TilePoint> line; }; // one point, or the way of a road

	struct TileMesh
	{
		std::vector<Vertex> vertices;
		std::vector<uint16_t> indices;
		std::vector<Batch> batches; // fills first, then by line
		std::vector<Name> names;
	};

	// Throws std::runtime_error when the data is damaged.
	TileMesh BuildTile(std::span<uint8_t const> data);
}
