// What the map looks like: one small table instead of a downloaded style. Layer names are those of the OpenMapTiles schema,
// which OpenFreeMap uses. CARTO uses the Protomaps schema, which is put into the same words first.
#pragma once
#include <array>
#include <cstdint>
#include <string_view>

namespace carto
{
	// In drawing order. Buildings: the fills of houses, apart from the others so that they can be hidden.
	enum class Fill : uint8_t { None, Built, Green, Water, Runway, Building, Count };
	enum class Line : uint8_t { None, Buildings, WaterEdge, Waterway, BuildingEdge, Boundary, RailTunnel, ServiceTunnel, MinorTunnel, MediumTunnel, MajorTunnel, MotorwayTunnel, Path, Rail, Service, Minor, Medium, Major, Motorway, Count };
	enum class Text : uint8_t { None, Country, State, City, Town, Village, Suburb, Quarter, Water, MajorRoad, Road, Poi, Number, Count };
	// Kinds of places. The map can highlight those up to Toilets, each in its own color.
	enum class Category : uint8_t { Other, Food, Fuel, Stops, Toilets, Shops, Sights };
	constexpr bool CanHighlight(Category c) { return c > Category::Other && c <= Category::Toilets; }

	// What the map shows, as bits. The same values as MapLayers.
	namespace Layers
	{
		enum : uint32_t { Food = 1, Shops = 2, Stops = 4, Sights = 8, OtherPlaces = 16, HouseNumbers = 32, Buildings = 64, Paths = 128, All = 255 };
		constexpr uint32_t Usual = Stops | Sights | HouseNumbers | Buildings | Paths;
	}
	constexpr uint32_t LayerOf(Category c)
	{
		return c == Category::Food ? Layers::Food : c == Category::Shops ? Layers::Shops : c == Category::Stops ? Layers::Stops : c == Category::Sights ? Layers::Sights : Layers::OtherPlaces;
	}

	struct Color { float r{}, g{}, b{}, a{ 1 }; };

	struct TextStyle { float size; double minZoom, maxZoom; bool strong, onWater; }; // size in DIPs

	struct LinePass { Line line; Color color; float width; }; // width in DIPs, for the zoom that was asked

	struct Theme
	{
		Color land, text, mutedText, waterText, halo;
		std::array<Color, size_t(Fill::Count)> fills;
		Color waterway, buildingEdge, boundary, path, rail, casing, service, minor, medium, major, motorway;
		Color accent, here; // what the user marks, and where the user is
		std::array<Color, 4> kinds; // dots: food, fuel, stops, toilets
	};

	Theme const& GetTheme(bool dark);

	// The line passes in drawing order, at this zoom; those too thin to see or hidden are left out. Returns how many.
	using LinePasses = std::array<LinePass, 28>;
	size_t GetLinePasses(Theme const& theme, double zoom, LinePasses& out, uint32_t layers = Layers::All);

	TextStyle const& GetTextStyle(Text kind);

	struct Attributes { std::string_view cls, subclass, brunnel; int adminLevel{ 99 }; bool maritime{}, intermittent{}; };
	// What a feature of the Protomaps schema says; there, every feature has a kind.
	struct Protomaps { std::string_view kind, detail, cuisine; int minZoom{ 16 }, population{}; bool tunnel{}; };
	// Changes layer, attributes and rank to what OpenMapTiles would say. type: 1 point, 2 line, 3 area.
	void FromProtomaps(Protomaps const& p, uint64_t type, std::string_view& layer, Attributes& a, int& rank);

	Fill FillFor(std::string_view layer, Attributes const& a);
	Line LineFor(std::string_view layer, Attributes const& a);
	Text TextFor(std::string_view layer, Attributes const& a);
	Category CategoryFor(Attributes const& a);
	Category CategoryOf(std::string_view kind); // of a place in a region, in OpenStreetMap's words
	std::string_view KindName(Text kind); // "city", "road"
}
