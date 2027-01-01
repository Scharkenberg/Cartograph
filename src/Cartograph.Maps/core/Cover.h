// Which tiles to show: a walk down the tile tree that stops where a tile is large enough on the screen.
#pragma once
#include "Camera.h"
#include <cstdint>
#include <functional>
#include <vector>

namespace carto
{
	struct TileId
	{
		int z{}, x{}, y{};
		bool operator==(TileId const&) const = default;
		uint64_t Key() const { return uint64_t(z) << 58 | uint64_t(x) << 29 | uint64_t(y); }
	};

	struct Cover
	{
		std::vector<TileId> wanted; // what this view needs, nearest to the center first
		std::vector<TileId> shown;  // what to draw now from the tiles that are ready; they never overlap
	};

	// A tile that is stored on the device knows how far down its region goes; for others `stored` gives 0, and the server's
	// highest zoom counts. It also does below a region that had to leave out the last zooms.
	Cover FindCover(Camera const& camera, int maxTileZoom, std::function<bool(TileId)> const& ready, std::function<int(TileId)> const& stored = {});
}
