// Turns one vector tile (Mapbox Vector Tile, already unzipped) into triangles and names. Done once per tile.
#pragma once
#include "Style.h"
#include <span>
#include <string>
#include <vector>

namespace carto
{
	constexpr int TileExtent = 4096;

	// Fill: a = color index. Walls: a, b = decimeters above the ground, low and high byte. Line: a, b = offset across the line, c = along its round end, d = across; 128 is zero, 63 is one.
	struct Vertex { int16_t x, y; uint8_t a, b, c, d; };

	// Line::None and Buildings: fills. Walls come in cells, CellsAcross by CellsAcross to a tile, so that only those in view are drawn.
	constexpr int CellsAcross = 4;
	struct Batch { Line line; uint8_t cell; uint32_t firstIndex, indexCount, baseVertex; };

	struct TilePoint { float x, y; };

	struct Name { Text kind; int rank; std::string text; std::vector<TilePoint> line; }; // one point, or the way of a road

	// A shop, a stop or the like. There are thousands in the middle of a city, so they stay small.
	struct Poi { int16_t x, y; uint32_t text; Category category; uint8_t rank, nameSize, kindSize; uint16_t energies; }; // energies: of a station

	struct HouseNumber { int16_t x, y; uint32_t text; uint8_t size; };

	struct TileMesh
	{
		std::vector<Vertex> vertices;
		std::vector<uint16_t> indices;
		std::vector<Batch> batches; // fills first, then by line
		std::vector<Name> names;
		std::vector<Poi> pois;
		std::vector<HouseNumber> numbers;
		std::string poiText; // of the places and the numbers
		bool fromRegion{}; // nothing but the places that a region knows here; they replace those of the tile

		std::string_view NameOf(Poi const& p) const { return std::string_view(poiText).substr(p.text, p.nameSize); } // may be empty
		std::string_view TextOf(HouseNumber const& n) const { return std::string_view(poiText).substr(n.text, n.size); }
		std::string_view KindOf(Poi const& p) const { return std::string_view(poiText).substr(p.text + p.nameSize, p.kindSize); } // as in OpenStreetMap: "bus_stop"
	};

	// Throws std::runtime_error when the data is damaged. walls: for buildings that stand up when the map is tilted.
	TileMesh BuildTile(std::span<uint8_t const> data, bool walls = false);
}
