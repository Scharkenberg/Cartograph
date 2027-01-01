// Says which place the middle of the view is in, from the names that the map has loaded anyway.
#pragma once
#include "Labels.h"
#include <string>
#include <vector>

namespace carto
{
	struct Whereabouts
	{
		std::string place, region; // the nearest fitting name, and the town around it when that is another one
		bool operator==(Whereabouts const&) const = default;
	};

	struct Places
	{
		Whereabouts Find(Camera const& camera, std::vector<NamedTile> const& tiles);

	private:
		// Towns seen so far: close up, the tile that names the town is often outside the view.
		struct Town { Text kind; Point at; std::string text; };
		std::vector<Town> m_towns;
	};
}
