// A part of the world in one file, to use without the network: a head, one number per tile that says where it lies, and then
// the tiles as the server sent them. A tile's place in the list follows from its number, so nothing has to be searched.
#pragma once
#include "Cover.h"
#include <optional>
#include <span>

namespace carto
{
	struct Area { double south{}, west{}, north{}, east{}; }; // degrees

	using Ring = std::vector<Point>;
	using Outline = std::vector<std::vector<Ring>>; // polygons, each with its outer ring and its holes
	Area AreaOf(Outline const& outline);

	struct RegionHead
	{
		// "CGM1". The last letter is the version: an app that writes another one must go on reading this, because a map takes
		// long to download.
		static constexpr uint32_t Mark = 0x314D4743;
		uint32_t mark{ Mark }, maxZoom{}, fromCarto{}, paused{};
		Area area;
		char name[96]{};   // UTF-8, ends with a zero
		char source[32]{}; // the id in the list of ready-made regions, or nothing
	};
	static_assert(sizeof(RegionHead) == 176);

	// All tiles that touch an area, from the whole world down to the highest zoom.
	struct RegionPlan
	{
		RegionPlan() = default;
		RegionPlan(Area const& area, int maxZoom);
		std::optional<uint32_t> Find(TileId t) const;
		TileId At(uint32_t index) const;
		std::vector<bool> Touching(Outline const& outline) const; // for each tile, whether any of the outline is on it
		uint32_t count{};

	private:
		struct Level { int x, y, width, height; uint32_t first; };
		std::vector<Level> m_levels;
	};

	// Where a tile lies in the file. Zero: not loaded yet. Size zero: the server has none there. Place zero: outside the region.
	struct Stored
	{
		uint64_t value{};
		static constexpr uint64_t Outside = 1;
		bool IsHere() const { return At() > 0; }
		static Stored Make(uint64_t at, size_t size) { return { at << 24 | size }; }
		uint64_t At() const { return value >> 24; }
		uint32_t Size() const { return uint32_t(value & 0xFFFFFF); }
	};

	// Unpacks gzip; anything else comes back as it is. Throws std::runtime_error when the data is damaged.
	std::vector<uint8_t> Unzip(std::span<uint8_t const> data);
}
