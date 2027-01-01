#include "Style.h"
#include <algorithm>
#include <cmath>

namespace carto
{
	namespace
	{
		constexpr Color Rgb(uint32_t v) { return { (v >> 16 & 255) / 255.f, (v >> 8 & 255) / 255.f, (v & 255) / 255.f, 1 }; }

		constexpr Theme Dark{
			Rgb(0x0B0D10), Rgb(0xE8EAED), Rgb(0xA3A9B1), Rgb(0x7FA3BF), Rgb(0x0B0D10),
			{ Rgb(0), Rgb(0x111418), Rgb(0x122018), Rgb(0x14283A), Rgb(0x1B1F25), Rgb(0x1A1E24) },
			Rgb(0x14283A), Rgb(0x262C34), Rgb(0x5A6270), Rgb(0x343B45), Rgb(0x464E5A), Rgb(0x0B0D10),
			Rgb(0x2E343C), Rgb(0x3A424D), Rgb(0x46505C), Rgb(0x566170), Rgb(0x6D7888),
			Rgb(0xFF5C9E), Rgb(0x4DA3FF),
			{ Rgb(0xF29B4B), Rgb(0xE0C04A), Rgb(0x4FBF95), Rgb(0xB79AE8) }
		};
		constexpr Theme Light{
			Rgb(0xF6F5F2), Rgb(0x23272C), Rgb(0x5F666E), Rgb(0x3F6F92), Rgb(0xFFFFFF),
			{ Rgb(0), Rgb(0xEFEDE8), Rgb(0xDCEBD3), Rgb(0xB5D3E7), Rgb(0xE3E2DF), Rgb(0xE6E2DB) },
			Rgb(0xB5D3E7), Rgb(0xD5D0C7), Rgb(0x9A9FA6), Rgb(0xDAD6CE), Rgb(0xB9BCC0), Rgb(0xD3CFC7),
			Rgb(0xFFFFFF), Rgb(0xFFFFFF), Rgb(0xFFFFFF), Rgb(0xFFF3CF), Rgb(0xFFDF9E),
			Rgb(0xC8186A), Rgb(0x1A73E8),
			{ Rgb(0xC75B12), Rgb(0x8A6D00), Rgb(0x14795A), Rgb(0x6F4BB8) }
		};

		// A width that grows by the same factor with every zoom step between two zooms.
		float Grow(double zoom, double z0, double w0, double z1, double w1)
		{
			if (zoom < z0) return 0;
			double const t = std::min(1.0, (zoom - z0) / (z1 - z0));
			double const beyond = zoom > z1 ? std::exp2(zoom - z1) : 1;
			return float(w0 * std::pow(w1 / w0, t) * beyond);
		}

		bool Any(std::string_view v, std::initializer_list<std::string_view> list) { return std::find(list.begin(), list.end(), v) != list.end(); }
	}

	Theme const& GetTheme(bool dark) { return dark ? Dark : Light; }

	size_t GetLinePasses(Theme const& t, double z, LinePasses& out, uint32_t layers)
	{
		size_t n = 0;
		auto const add = [&](Line line, Color color, float width) { if (width > 0.05f) out[n++] = { line, color, width }; };
		// A tunnel is as wide as its road, in a paler color, so that no road seems to end. The rim grows in with the width.
		auto const pale = [&](Color c) { return Color{ (c.r + t.land.r) / 2, (c.g + t.land.g) / 2, (c.b + t.land.b) / 2 }; };
		auto const road = [&](Line line, Color color, float width, bool casing) {
			if (!casing) add(line, color, width);
			else if (width > 1.5f) add(line, line < Line::Path ? pale(t.casing) : t.casing, width + std::min(1.6f, width - 1.5f));
		};
		float const service = Grow(z, 14, 0.6, 18, 7), minor = Grow(z, 12.5, 0.5, 18, 13), medium = Grow(z, 9.5, 0.5, 18, 18);
		float const major = Grow(z, 7, 0.5, 18, 22), motorway = Grow(z, 5, 0.5, 18, 24);

		add(Line::WaterEdge, t.fills[size_t(Fill::Water)], 1);
		add(Line::Waterway, t.waterway, Grow(z, 9, 0.6, 18, 10));
		add(Line::BuildingEdge, t.buildingEdge, z >= 15 && (layers & Layers::Buildings) ? 0.8f : 0);
		float const rail = Grow(z, 10, 0.5, 18, 3);
		add(Line::RailTunnel, pale(t.rail), rail);
		for (bool const casing : { true, false })
		{
			road(Line::ServiceTunnel, pale(t.service), service, casing);
			road(Line::MinorTunnel, pale(t.minor), minor, casing);
			road(Line::MediumTunnel, pale(t.medium), medium, casing);
			road(Line::MajorTunnel, pale(t.major), major, casing);
			road(Line::MotorwayTunnel, pale(t.motorway), motorway, casing);
		}
		if (layers & Layers::Paths) add(Line::Path, t.path, Grow(z, 14.5, 0.6, 18, 2.5));
		for (bool const casing : { true, false })
		{
			road(Line::Service, t.service, service, casing);
			road(Line::Minor, t.minor, minor, casing);
			road(Line::Medium, t.medium, medium, casing);
			road(Line::Major, t.major, major, casing);
			road(Line::Motorway, t.motorway, motorway, casing);
		}
		add(Line::Rail, t.rail, rail);
		add(Line::Boundary, t.boundary, z < 6 ? 0.8f : 1.2f);
		return n;
	}

	TextStyle const& GetTextStyle(Text kind)
	{
		static constexpr std::array<TextStyle, size_t(Text::Count)> styles{ {
			{ 0, 99, 0, false, false },
			{ 15, 1, 7, true, false },   // Country
			{ 12, 4, 9, false, false },  // State
			{ 17, 3, 14, true, false },  // City
			{ 15, 7, 15.5, true, false },// Town
			{ 13, 10, 17, false, false },// Village
			{ 13, 11, 17, false, false },// Suburb
			{ 12, 13, 18, false, false },// Quarter
			{ 12, 3, 20, false, true },  // Water
			{ 12, 12, 20, false, false },// MajorRoad
			{ 11.5f, 14.5, 20, false, false },// Road
			{ 11.5f, 15.5, 20, false, false },// Poi
			{ 10, 15.5, 20, false, false }  // Number
		} };
		return styles[size_t(kind)];
	}

	void FromProtomaps(Protomaps const& p, uint64_t type, std::string_view& layer, Attributes& a, int& rank)
	{
		auto detail = p.detail;
		if (detail.ends_with("_link")) detail.remove_suffix(5);
		if (p.tunnel) a.brunnel = "tunnel";
		if (layer == "water")
		{
			if (p.kind == "playa") layer = {}; // a dry lake
			else if (type == 2) layer = "waterway";
			else if (type == 1) { layer = "water_name"; rank = p.minZoom; }
		}
		else if (layer == "landcover") a.cls = Any(p.kind, { "forest", "grassland" }) ? "wood" : std::string_view{};
		else if (layer == "landuse")
		{
			if (Any(p.kind, { "runway", "taxiway" })) layer = "aeroway";
			else if (Any(p.kind, { "park", "garden", "forest", "wood", "grass", "meadow", "wetland", "golf_course", "nature_reserve", "national_park", "protected_area", "recreation_ground", "dog_park", "playground", "village_green" })) a.cls = "park";
			else a.cls = p.kind;
		}
		else if (layer == "buildings") layer = p.kind == "building" ? "building" : p.kind == "address" ? "housenumber" : ""; // the parts of a building lie within it
		else if (layer == "boundaries")
		{
			layer = "boundary";
			a.adminLevel = p.kind == "country" ? 2 : p.kind == "region" ? 4 : 99;
		}
		else if (layer == "roads")
		{
			layer = p.kind == "aeroway" ? "aeroway" : "transportation";
			if (p.kind == "highway") a.cls = "motorway";
			else if (p.kind == "major_road") a.cls = Any(detail, { "trunk", "primary", "secondary", "tertiary" }) ? detail : "primary";
			else if (p.kind == "minor_road") a.cls = Any(detail, { "service", "driveway", "parking_aisle", "alley", "drive-through", "emergency_access" }) ? "service" : "minor";
			else if (p.kind == "rail") a.cls = detail == "disused" ? "" : "rail";
			else if (p.kind == "path") a.cls = Any(detail, { "pier", "corridor" }) ? "" : "path";
		}
		else if (layer == "places")
		{
			layer = "place";
			rank = std::clamp(20 - p.population, 0, 99);
			if (p.kind == "country") a.cls = "country";
			else if (p.kind == "region") a.cls = "state";
			else if (p.kind == "macrohood") a.cls = "suburb";
			else if (p.kind == "neighbourhood") a.cls = "neighbourhood";
			else if (p.kind == "locality") a.cls = Any(detail, { "city", "town", "village" }) ? detail : "hamlet";
		}
		else if (layer == "pois")
		{
			layer = "poi";
			a.subclass = p.kind;
			a.cls = Any(p.kind, { "bus_stop", "bus_station" }) ? "bus" : Any(p.kind, { "station", "halt", "tram_stop", "subway_entrance" }) ? "railway" : p.kind == "pub" ? "beer" : p.kind;
			// The zoom from which each is worth a name; PlaceLabels asks for at most 10, 30 and 255.
			rank = p.minZoom <= 15 ? std::max(0, p.minZoom - 5) : p.minZoom == 16 ? 20 : 40;
		}
		else layer = {};
	}

	Fill FillFor(std::string_view layer, Attributes const& a)
	{
		if (layer == "water") return Fill::Water;
		if (layer == "building") return Fill::Building;
		if (layer == "park") return Fill::Green;
		if (layer == "landcover") return Any(a.cls, { "wood", "grass", "wetland" }) ? Fill::Green : Fill::None;
		if (layer == "landuse")
		{
			if (Any(a.cls, { "cemetery", "pitch", "park", "golf", "zoo", "theme_park" })) return Fill::Green;
			if (Any(a.cls, { "residential", "suburb", "neighbourhood", "commercial", "industrial", "retail", "hospital", "school", "university", "college", "railway", "military" })) return Fill::Built;
		}
		if (layer == "aeroway") return Fill::Runway;
		return Fill::None;
	}

	Line LineFor(std::string_view layer, Attributes const& a)
	{
		bool const tunnel = a.brunnel == "tunnel";
		if (layer == "waterway") return tunnel || a.intermittent ? Line::None : Line::Waterway;
		if (layer == "boundary") return a.maritime || a.adminLevel > 4 ? Line::None : Line::Boundary;
		if (layer == "aeroway") return Line::Minor;
		if (layer != "transportation") return Line::None;
		if (Any(a.cls, { "rail", "transit" })) return tunnel ? Line::RailTunnel : Line::Rail;
		if (Any(a.cls, { "path", "track" })) return Line::Path; // in an underpass too: the road above is drawn over it
		bool const known = Any(a.cls, { "motorway", "trunk", "primary", "secondary", "tertiary", "minor", "service", "raceway", "busway" });
		if (!known) return Line::None; // ferries, piers, roads under construction
		if (a.cls == "motorway") return tunnel ? Line::MotorwayTunnel : Line::Motorway;
		if (Any(a.cls, { "trunk", "primary" })) return tunnel ? Line::MajorTunnel : Line::Major;
		if (Any(a.cls, { "secondary", "tertiary" })) return tunnel ? Line::MediumTunnel : Line::Medium;
		if (a.cls == "service") return tunnel ? Line::ServiceTunnel : Line::Service;
		return tunnel ? Line::MinorTunnel : Line::Minor;
	}

	Text TextFor(std::string_view layer, Attributes const& a)
	{
		if (layer == "water_name") return Text::Water;
		if (layer == "transportation_name")
		{
			if (Any(a.cls, { "motorway", "trunk", "primary", "secondary" })) return Text::MajorRoad;
			return Any(a.cls, { "tertiary", "minor", "service" }) ? Text::Road : Text::None;
		}
		if (layer != "place") return Text::None;
		if (a.cls == "country") return Text::Country;
		if (Any(a.cls, { "state", "province" })) return Text::State;
		if (a.cls == "city") return Text::City;
		if (a.cls == "town") return Text::Town;
		if (a.cls == "village") return Text::Village;
		if (a.cls == "suburb") return Text::Suburb;
		return Any(a.cls, { "quarter", "neighbourhood", "hamlet" }) ? Text::Quarter : Text::None;
	}

	Category CategoryFor(Attributes const& a)
	{
		if (Any(a.cls, { "restaurant", "fast_food", "cafe", "bar", "beer", "ice_cream", "bakery" }) || Any(a.subclass, { "food_court", "biergarten", "bakery" })) return Category::Food;
		if (a.cls == "fuel" || Any("charging_station", { a.cls, a.subclass })) return Category::Fuel;
		if (Any(a.cls, { "bus", "railway" }) || a.subclass == "ferry_terminal") return Category::Stops;
		if (Any("toilets", { a.cls, a.subclass })) return Category::Toilets;
		// OpenMapTiles has classes of shops; the Protomaps schema has OpenStreetMap's own words.
		if (Any(a.cls, { "shop", "grocery", "clothing_store", "alcohol_shop", "laundry", "music", "car", "supermarket", "convenience", "clothes", "fashion", "shoes", "books", "butcher", "florist", "hairdresser",
			"beauty", "optician", "mobile_phone", "jewelry", "greengrocer", "newsagent", "stationery", "tobacco", "perfumery", "gift", "computer", "hifi", "garden_centre", "car_parts", "car_repair",
			"motorcycle", "travel_agency", "bookmaker", "lottery", "chemist", "department_store", "mall", "furniture", "electronics", "hardware", "doityourself", "kiosk", "sports", "toys", "bicycle" })) return Category::Shops;
		if (Any(a.cls, { "attraction", "castle", "art_gallery", "museum", "monument", "memorial", "artwork", "viewpoint", "gallery", "zoo", "theme_park", "aquarium", "place_of_worship", "theatre", "ruins", "fort", "landmark", "archaeological_site" })) return Category::Sights;
		return Category::Other;
	}

	Category CategoryOf(std::string_view kind)
	{
		if (Any(kind, { "restaurant", "fast_food", "cafe", "bar", "pub", "biergarten", "ice_cream", "bakery", "food_court" })) return Category::Food;
		if (Any(kind, { "fuel", "charging_station" })) return Category::Fuel;
		if (Any(kind, { "bus_stop", "tram_stop", "station", "railway_station", "halt", "bus_station", "ferry_terminal" })) return Category::Stops;
		return kind == "toilets" ? Category::Toilets : Category::Other;
	}

	std::string_view KindName(Text kind)
	{
		static constexpr std::array<std::string_view, size_t(Text::Count)> names{ "", "country", "state", "city", "town", "village", "suburb", "neighborhood", "water", "road", "road", "place", "house" };
		return names[size_t(kind)];
	}
}
