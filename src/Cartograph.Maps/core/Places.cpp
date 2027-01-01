#include "Places.h"
#include <algorithm>
#include <cmath>

namespace carto
{
	namespace
	{
		// How far from its name a place may reach, in km. Names are points, so this is a guess.
		double Reach(Text kind)
		{
			switch (kind)
			{
			case Text::Country: return 600;
			case Text::State: return 150;
			case Text::City: return 20;
			case Text::Town: return 8;
			case Text::Village: return 3;
			case Text::Suburb: return 2.5;
			case Text::Quarter: return 1.2;
			default: return 0;
			}
		}
	}

	Whereabouts Places::Find(Camera const& camera, std::vector<NamedTile> const& tiles)
	{
		struct Best { double score = 1; std::string const* text{}; };
		Best quarter, town, state, country;
		double const km = 40075 / std::cosh(Pi * (1 - 2 * camera.center.y)); // per world width, at this latitude
		auto const weigh = [&](Best& best, Text kind, Point at, std::string const& text) {
			double const score = std::hypot(at.x - camera.center.x, at.y - camera.center.y) * km / Reach(kind);
			if (score < best.score) best = { score, &text };
		};

		for (auto const& [id, mesh] : tiles)
		{
			double const side = 1 / std::exp2(id.z);
			for (auto const& name : mesh->names)
			{
				if (!Reach(name.kind) || name.line.empty()) continue;
				Point const at{ (id.x + name.line[0].x / TileExtent) * side, (id.y + name.line[0].y / TileExtent) * side };
				if (name.kind == Text::City || name.kind == Text::Town)
				{
					bool const known = std::any_of(m_towns.begin(), m_towns.end(), [&](Town const& t) { return t.text == name.text && std::hypot(t.at.x - at.x, t.at.y - at.y) < 1e-4; });
					if (!known) m_towns.push_back({ name.kind, at, name.text });
				}
				else weigh(name.kind == Text::Country ? country : name.kind == Text::State ? state : quarter, name.kind, at, name.text);
			}
		}
		if (m_towns.size() > 300) m_towns.erase(m_towns.begin(), m_towns.end() - 200);
		for (auto const& t : m_towns) weigh(town, t.kind, t.at, t.text);

		Whereabouts found;
		if (camera.zoom >= 12.5 && quarter.text)
		{
			found.place = *quarter.text;
			if (town.text && *town.text != found.place) found.region = *town.text;
		}
		else if (camera.zoom >= 7) { if (town.text) found.place = *town.text; }
		else if (camera.zoom >= 4.5 && state.text) found.place = *state.text;
		else if (country.text) found.place = *country.text;
		return found;
	}
}
