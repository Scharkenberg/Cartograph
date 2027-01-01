// What the map looks like: one small table instead of a downloaded style. Layer names are those of the OpenMapTiles schema,
// which both CARTO and OpenFreeMap use.
#pragma once
#include <array>
#include <cstdint>
#include <string_view>

namespace carto
{
	// In drawing order.
	enum class Fill : uint8_t { None, Built, Green, Water, Runway, Building, Count };
	enum class Line : uint8_t { None, WaterEdge, Waterway, BuildingEdge, Boundary, Tunnel, Path, Rail, Service, Minor, Medium, Major, Motorway, Count };
	enum class Text : uint8_t { None, Country, State, City, Town, Village, Suburb, Quarter, Water, MajorRoad, Road, Poi, Count };
	// What the map can highlight.
	enum class Category : uint8_t { Other, Food, Fuel, Stops, Toilets };

	struct Color { float r{}, g{}, b{}, a{ 1 }; };

	struct TextStyle { float size; double minZoom, maxZoom; bool strong, onWater; }; // size in DIPs

	struct LinePass { Line line; Color color; float width; }; // width in DIPs, for the zoom that was asked

	struct Theme
	{
		Color land, text, mutedText, waterText, halo;
		std::array<Color, size_t(Fill::Count)> fills;
		Color waterway, buildingEdge, boundary, tunnel, path, rail, casing, service, minor, medium, major, motorway;
		Color accent, here; // what the user marks, and where the user is
	};

	Theme const& GetTheme(bool dark);

	// The line passes in drawing order, at this zoom; those too thin to see are left out. Returns how many.
	using LinePasses = std::array<LinePass, 20>;
	size_t GetLinePasses(Theme const& theme, double zoom, LinePasses& out);

	TextStyle const& GetTextStyle(Text kind);

	struct Attributes { std::string_view cls, subclass, brunnel; int adminLevel{ 99 }; bool maritime{}, intermittent{}; };
	Fill FillFor(std::string_view layer, Attributes const& a);
	Line LineFor(std::string_view layer, Attributes const& a);
	Text TextFor(std::string_view layer, Attributes const& a);
	Category CategoryFor(Attributes const& a);
	std::string_view KindName(Text kind); // "city", "road"
}
