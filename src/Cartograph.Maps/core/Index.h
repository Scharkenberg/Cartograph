// The names of every tile the map has read, packed into one block per tile, and a search through such blocks. The blocks go
// into a file, so places that were on the screen once are found again without a network.
#pragma once
#include "Tile.h"
#include "Cover.h"

namespace carto
{
	struct BlockHead
	{
		static constexpr uint32_t Mark = 0x314E4D43; // changes with the format
		uint32_t mark{ Mark }, size{}, day{}; // size: bytes that follow; day: since 1970
		int32_t z{}, x{}, y{};
		TileId Tile() const { return { z, x, y }; }
	};

	// With its head in front. Below zoom 14 only towns and waters are kept: the rest is in the tiles of zoom 14.
	std::vector<uint8_t> MakeBlock(TileId id, uint32_t day, TileMesh const& mesh);

	// Small letters without accents, so that "Strasse" finds "Straße" and "munchen" finds "München".
	void Fold(std::string_view text, std::string& out);

	struct Found { Point at; std::string name, kind; double score{}; bool wide{}; std::string town; bool numbered{}; }; // the town where it is known; numbered: a street with known house numbers

	struct Finder
	{
		Finder(std::string_view query, Point center);
		Finder(Wanted category, Point center, double meters) : m_center(center), m_wanted(category), m_reach(meters) {} // all of them, the nearest first
		bool Empty() const { return m_words.empty() && m_wanted.category == Category::Other; }
		void Scan(TileId id, std::span<uint8_t const> names);
		// The best first, each place once.
		std::vector<Found> Take(size_t most);

	private:
		void Tidy(size_t most);
		std::vector<std::string> m_words;
		Point m_center;
		Wanted m_wanted;
		double m_reach{};
		std::vector<Found> m_found;
		std::string m_name, m_kind;
	};

	// Along the surface of the earth, in meters.
	double Meters(Point a, Point b);
}
