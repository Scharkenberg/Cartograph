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

	Whereabouts Places::Find(Point center, double zoom, std::vector<NamedTile> const& tiles)
	{
		struct Best { double score = 1; std::string const* text{}; };
		Best quarter, town, state, country;
		double const km = 40075 / std::cosh(Pi * (1 - 2 * center.y)); // per world width, at this latitude
		auto const weigh = [&](Best& best, Text kind, Point at, std::string const& text) {
			double const score = std::hypot(at.x - center.x, at.y - center.y) * km / Reach(kind);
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
		if (zoom >= 12.5 && quarter.text)
		{
			found.place = *quarter.text;
			if (town.text && *town.text != found.place) found.region = *town.text;
		}
		else if (zoom >= 7) { if (town.text) found.place = *town.text; }
		else if (zoom >= 4.5 && state.text) found.place = *state.text;
		else if (country.text) found.place = *country.text;
		return found;
	}

	std::optional<Address> Places::AddressOf(Point at, std::vector<NamedTile> const& tiles)
	{
		double const meters = 40075016.686 / std::cosh(Pi * (1 - 2 * at.y)); // per world width, at this latitude
		double nearest = 80;
		std::string const* street{};
		bool seen = false;
		for (auto const& [id, mesh] : tiles)
		{
			double const side = 1 / std::exp2(id.z), unit = side / TileExtent;
			double const x = (at.x / side - id.x) * TileExtent, y = (at.y / side - id.y) * TileExtent;
			seen = seen || (id.z >= 13 && x >= 0 && y >= 0 && x < TileExtent && y < TileExtent);
			for (auto const& name : mesh->names)
			{
				if (name.kind != Text::Road) continue;
				for (size_t i = 1; i < name.line.size(); ++i)
				{
					auto const a = name.line[i - 1], b = name.line[i];
					double const dx = b.x - a.x, dy = b.y - a.y, length = dx * dx + dy * dy;
					double const t = length > 0 ? std::clamp(((x - a.x) * dx + (y - a.y) * dy) / length, 0.0, 1.0) : 0;
					double const away = std::hypot(a.x + t * dx - x, a.y + t * dy - y) * unit * meters;
					if (away < nearest) { nearest = away; street = &name.text; }
				}
			}
		}
		if (!seen) return {};
		auto const around = Find(at, 14, tiles);
		// With no quarter nearby, the place is the town itself.
		return Address{ street ? *street : std::string(), around.place, around.region };
	}
}
