// What the map looks like: one small table instead of a downloaded style. Layer names are those of the OpenMapTiles schema,
// which OpenFreeMap uses. CARTO uses the Protomaps schema, which is put into the same words first.
#pragma once
#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace carto
{
	// In drawing order. Buildings: the fills of houses, apart from the others so that they can be hidden. Walls: the same houses with their height.
	enum class Fill : uint8_t { None, Built, Green, Square, Water, Pier, Runway, Building, Platform, Count }; // in drawing order
	enum class Line : uint8_t { None, Buildings, Platforms, Walls, WaterEdge, Waterway, Ferry, BuildingEdge, Boundary, RailTunnel, ServiceTunnel, MinorTunnel, MediumTunnel, MajorTunnel, MotorwayTunnel, Platform, Path, Steps, Rail, Service, Minor, Medium, Major, Motorway, Count };
	enum class Text : uint8_t { None, Country, State, City, Town, Village, Suburb, Quarter, RoadNumber, Water, MajorRoad, Road, Poi, Number, Count };
	// Kinds of places, each in its own color; the same values as Highlight. Stations: what the user's car runs on, see Energy.
	enum class Category : uint8_t { Other, Food, Fuel, Stops, Toilets, Shops, Sights, Charging, Hydrogen, Parking, Health, Money, Lodging, Leisure, Culture, Services, Count, Stations = Count };

	// What a station sells, as bits. The same values as Energies.
	namespace Energy
	{
		enum : uint16_t { Petrol = 1, Diesel = 2, Lpg = 4, Cng = 8, Electric = 16, Hydrogen = 32, Type2 = 64, Ccs = 128, Chademo = 256, OtherPlug = 512 }; // a plug that is none of these, as for bikes
		constexpr uint16_t Liquid = Petrol | Diesel | Lpg | Cng, Plugs = Type2 | Ccs | Chademo | OtherPlug;
	}
	constexpr bool IsStation(Category c) { return c == Category::Fuel || c == Category::Charging || c == Category::Hydrogen; }
	// When nothing more is known than what kind of station it is.
	constexpr uint16_t EnergiesOf(Category c) { return c == Category::Fuel ? Energy::Petrol | Energy::Diesel : c == Category::Charging ? Energy::Electric : c == Category::Hydrogen ? Energy::Hydrogen : 0; }

	// Which places someone wants. The energies count for Stations only; none means all.
	struct Wanted
	{
		Category category{};
		uint16_t energies{};
		Wanted(Category c = Category::Other, uint16_t e = 0) : category(c), energies(e) {}
		bool Has(Category own, uint16_t sells) const
		{
			// A charger without the car's plug is none. Where nobody noted the plugs, it may have it.
			if ((energies & Energy::Plugs) && (sells & Energy::Plugs) && !(sells & energies & Energy::Plugs)) sells = uint16_t(sells & ~Energy::Electric);
			if (category == Category::Stations) return IsStation(own) && (!energies || (sells & energies & ~Energy::Plugs));
			// A filling station can have a charger or hydrogen, too.
			if (IsStation(category))
			{
				unsigned const all = category == Category::Fuel ? unsigned(Energy::Liquid) : EnergiesOf(category);
				return IsStation(own) && (sells & (all & energies ? all & energies : all)); // the car's fuel, if it is one of these
			}
			return own == category;
		}
	};

	// What the map shows, as bits. The same values as MapLayers.
	namespace Layers
	{
		enum : uint32_t { Food = 1, Shops = 2, Stops = 4, Sights = 8, OtherPlaces = 16, HouseNumbers = 32, Buildings = 64, Paths = 128, Stations = 256, Parking = 512, Health = 1024, Lodging = 2048, Leisure = 4096, Culture = 8192,
			Money = 16384, Toilets = 32768, All = 65535 };
		constexpr uint32_t Places = All & ~(HouseNumbers | Buildings | Paths);
		constexpr uint32_t Usual = Stops | Sights | Stations | HouseNumbers | Buildings | Paths;
	}
	constexpr uint32_t LayerOf(Category c)
	{
		switch (c)
		{
		case Category::Food: return Layers::Food;
		case Category::Shops: return Layers::Shops;
		case Category::Stops: return Layers::Stops;
		case Category::Sights: return Layers::Sights;
		case Category::Fuel: case Category::Charging: case Category::Hydrogen: return Layers::Stations;
		case Category::Parking: return Layers::Parking;
		case Category::Health: return Layers::Health;
		case Category::Lodging: return Layers::Lodging;
		case Category::Leisure: return Layers::Leisure;
		case Category::Culture: return Layers::Culture;
		case Category::Money: return Layers::Money;
		case Category::Toilets: return Layers::Toilets;
		default: return Layers::OtherPlaces;
		}
	}

	struct Color { float r{}, g{}, b{}, a{ 1 }; };

	struct TextStyle { float size; double minZoom, maxZoom; bool strong, onWater; }; // size in DIPs

	struct LinePass { Line line; Color color; float width; }; // width in DIPs, for the zoom that was asked

	struct Theme
	{
		Color land, text, mutedText, waterText, halo;
		std::array<Color, size_t(Fill::Count)> fills;
		Color roof, waterway, buildingEdge, boundary, path, rail, casing, service, minor, medium, major, motorway;
		Color accent, here; // what the user marks, and where the user is
		std::array<Color, size_t(Category::Count) - 1> kinds; // the dots, from Food on
	};

	Theme const& GetTheme(bool dark);

	// The line passes in drawing order, at this zoom; those too thin to see or hidden are left out. Returns how many.
	using LinePasses = std::array<LinePass, 32>;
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
	// In OpenStreetMap's words. What isn't on the list counts as a service.
	Category CategoryOf(std::string_view kind);
	// CARTO's tiles and older regions call every station "fuel", and only the name tells that it is hydrogen.
	std::string_view StationKind(std::string_view kind, std::string_view name);
	std::optional<Category> KnownCategory(std::string_view kind);
	int Grade(std::string_view kind); // which place stays when two are too close: 0 (what people travel to and find their way by) before 1, 2, 3 and SmallThing
	constexpr int SmallThing = 4; // rocks, statues, mailboxes: many, and in the way until one stands near them
	constexpr double LandmarkZoom = 13; // where those of grade 0 begin
	// Where the places of each grade begin: a few more with every step closer, so that the map is never a swarm of dots.
	constexpr double PlaceZoom(int grade) { return grade <= 0 ? LandmarkZoom : grade == 1 ? 15 : grade == 2 ? 15.7 : grade == 3 ? 16.4 : 17; }

	// Whether a place of this kind is one that timetables know: no taxi rank, and no way down to the platforms.
	bool IsStop(std::string_view kind);
	// For comparing the names of stops: "Dresden, Hbf." and "Dresden Hauptbahnhof" have the same key.
	std::string StopKey(std::string_view name);
	// The timetables shorten the city in front of long names: "DD Bautzner/Rothenburger Str.".
	std::string WholeName(std::string name);
	// A stop as a train's passengers know it: "Prösen Ost" for "Prösen, Ost Bhf", since a train stops at stations only. Keeps "Großenhain Cottbuser Bahnhof".
	std::string TrainStop(std::string name);
	// Of keys: 2 the same as the full name or the one without its city, 1 one within the other, 0 neither.
	int MatchStop(std::string const& wanted, std::string const& full, std::string const& brief);
	// The kinds that a folded search text names, in English or German: "gas station", "baeckerei". Mostly none.
	std::vector<std::string_view> KindsNamed(std::string_view folded);
	std::string_view KindName(Text kind); // "city", "road"
}
