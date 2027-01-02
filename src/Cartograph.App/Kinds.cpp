#include "Kinds.h"
#include <algorithm>
#include <cwctype>

using namespace winrt;
using Windows::UI::Color;
using Cartograph::Maps::Highlight;

std::wstring Kind(std::wstring kind)
{
	static constexpr std::pair<std::wstring_view, wchar_t const*> words[]{
		{ L"alcohol", L"Liquor store" }, { L"archaeological_site", L"Archaeological site" }, { L"arts_centre", L"Arts center" }, { L"artwork", L"Public art" }, { L"atm", L"ATM" },
		{ L"attraction", L"Attraction" }, { L"bbq", L"Barbecue" }, { L"beauty", L"Beauty salon" }, { L"beer", L"Pub" }, { L"beverages", L"Beverage store" }, { L"biergarten", L"Beer garden" },
		{ L"books", L"Bookstore" }, { L"bureau_de_change", L"Currency exchange" }, { L"butcher", L"Butcher" }, { L"cafe", L"Caf\u00E9" }, { L"camp_site", L"Campground" }, { L"car", L"Car dealer" },
		{ L"car_parts", L"Auto parts store" }, { L"car_repair", L"Auto repair" }, { L"caravan_site", L"RV park" }, { L"cemetery", L"Cemetery" }, { L"centre", L"Medical center" },
		{ L"chemist", L"Drugstore" }, { L"common", L"Public space" }, { L"community_centre", L"Community center" }, { L"convenience", L"Convenience store" }, { L"copyshop", L"Copy shop" },
		{ L"defibrillator", L"AED" }, { L"department_store", L"Department store" }, { L"doctors", L"Doctor" }, { L"doityourself", L"DIY store" }, { L"dry_cleaning", L"Dry cleaner" },
		{ L"e-cigarette", L"Vape shop" }, { L"fast_food", L"Fast food" }, { L"firepit", L"Fire pit" }, { L"fitness_centre", L"Gym" }, { L"fitness_station", L"Outdoor gym" }, { L"florist", L"Florist" },
		{ L"fuel", L"Gas station" }, { L"garden_centre", L"Garden center" }, { L"grave_yard", L"Graveyard" }, { L"greengrocer", L"Produce store" }, { L"guest_house", L"Guesthouse" },
		{ L"hairdresser", L"Hairdresser" }, { L"halt", L"Train stop" }, { L"hearing_aids", L"Hearing aids" }, { L"hifi", L"Hi-fi store" }, { L"hydrogen_station", L"Hydrogen station" },
		{ L"information", L"Information board" }, { L"jewelry", L"Jewelry store" }, { L"laundry", L"Laundry" }, { L"mall", L"Shopping center" }, { L"motorcycle", L"Motorcycle dealer" },
		{ L"nature_reserve", L"Nature reserve" }, { L"neighborhood", L"Neighborhood" }, { L"newsagent", L"Newsstand" }, { L"optician", L"Optician" }, { L"parcel_locker", L"Parcel locker" },
		{ L"pitch", L"Sports ground" }, { L"place_of_worship", L"Place of worship" }, { L"post", L"Post office" }, { L"post_box", L"Mailbox" }, { L"public_bookcase", L"Public bookcase" },
		{ L"rest_area", L"Rest area" }, { L"services", L"Service area" }, { L"social_facility", L"Social services" }, { L"sports_centre", L"Sports center" }, { L"station", L"Train station" }, { L"railway", L"Train station" },
		{ L"railway_station", L"Historic station" }, { L"subway_entrance", L"Subway entrance" }, { L"train_station_entrance", L"Station entrance" }, { L"swimming_area", L"Swimming area" }, { L"theatre", L"Theater" }, { L"ticket", L"Ticket office" }, { L"townhall", L"Town hall" },
		{ L"tourist_office", L"Tourist information" }, { L"track", L"Running track" }, { L"travel_agency", L"Travel agency" }, { L"tyres", L"Tire shop" }, { L"variety_store", L"Variety store" }, { L"vending_machine", L"Vending machine" },
		{ L"water_point", L"Drinking water" }, { L"wayside_cross", L"Wayside cross" }, { L"wayside_shrine", L"Wayside shrine" } };
	for (auto const& [word, text] : words) if (kind == word) return text;
	// Shops are called by what they sell.
	static constexpr std::wstring_view goods[]{ L"antiques", L"art", L"bag", L"bicycle", L"chocolate", L"clothes", L"coffee", L"computer", L"cosmetics", L"electronics", L"fabric", L"furniture", L"gift", L"hardware",
		L"mobile_phone", L"music", L"musical_instrument", L"outdoor", L"perfumery", L"pet", L"photo", L"second_hand", L"shoes", L"sports", L"stationery", L"tea", L"tobacco", L"toys", L"video_games", L"watches", L"wine" };
	if (std::find(std::begin(goods), std::end(goods), kind) != std::end(goods)) kind += L"_shop";
	std::replace(kind.begin(), kind.end(), L'_', L' ');
	if (!kind.empty()) kind[0] = static_cast<wchar_t>(std::towupper(kind[0]));
	return kind;
}

std::vector<Category> const& Categories()
{
	using Cartograph::Maps::MapLayers;
	// The colors of the dots on the light map.
	static std::vector<Category> const all{
		{ Highlight::Food, MapLayers::Food, L"KindFood", { 255, 199, 91, 18 }, L"Food" },
		{ Highlight::Stations, MapLayers::Stations, L"KindFuel", { 255, 138, 109, 0 }, L"Stations" },
		{ Highlight::Fuel, MapLayers::None, L"KindFuel", { 255, 138, 109, 0 }, L"Fuel" },
		{ Highlight::Charging, MapLayers::None, L"KindCharging", { 255, 75, 127, 0 }, L"Charging" },
		{ Highlight::Hydrogen, MapLayers::None, L"KindHydrogen", { 255, 0, 122, 144 }, L"Hydrogen" },
		{ Highlight::Stops, MapLayers::Stops, L"KindStop", { 255, 20, 121, 90 }, L"Stops" },
		{ Highlight::Parking, MapLayers::Parking, L"KindParking", { 255, 59, 85, 184 }, L"Parking" },
		{ Highlight::Toilets, MapLayers::Toilets, L"KindToilets", { 255, 111, 75, 184 }, L"Toilets" },
		{ Highlight::Shops, MapLayers::Shops, L"KindShop", { 255, 38, 110, 170 }, L"Shops" },
		{ Highlight::Health, MapLayers::Health, L"KindHealth", { 255, 192, 40, 59 }, L"Health" },
		{ Highlight::Money, MapLayers::Money, L"KindMoney", { 255, 107, 93, 64 }, L"Money" },
		{ Highlight::Lodging, MapLayers::Lodging, L"KindHotel", { 255, 74, 79, 168 }, L"Hotels" },
		{ Highlight::Sights, MapLayers::Sights, L"KindSight", { 255, 138, 90, 60 }, L"Sights" },
		{ Highlight::Culture, MapLayers::Culture, L"KindCulture", { 255, 160, 58, 120 }, L"Culture" },
		{ Highlight::Leisure, MapLayers::Leisure, L"KindPark", { 255, 62, 125, 50 }, L"Leisure" },
		{ Highlight::Services, MapLayers::OtherPlaces, L"KindPost", { 255, 95, 102, 110 }, L"Services" } };
	return all;
}

std::wstring PlatformText(Cartograph::Maps::Vehicle by, hstring const& platform)
{
	if (platform.empty()) return {};
	return (by == Cartograph::Maps::Vehicle::Train || by == Cartograph::Maps::Vehicle::Suburban || by == Cartograph::Maps::Vehicle::Subway ? L"Track " : by == Cartograph::Maps::Vehicle::Ferry ? L"Pier " : L"Platform ") + std::wstring(platform);
}

int Daily(std::wstring_view name)
{
	return name == L"My car" ? 0 : name == L"Home" || name == L"Zuhause" ? 1 : name == L"Work" || name == L"Arbeit" ? 2 : 3;
}

KindLook LookOf(Cartograph::Maps::Spot const& spot)
{
	constexpr Color plain{ 255, 95, 102, 110 }, pin{ 255, 200, 24, 106 };
	std::wstring const kind(spot.Kind), word = L" " + kind + L" ";
	if (kind.empty())
	{
		static constexpr wchar_t const* icons[]{ L"KindParking", L"KindHouse", L"KindWork", L"KindPin" };
		return { icons[Daily(spot.Name)], pin };
	}
	if (kind == L"road")
	{
		std::wstring_view const name = spot.Name;
		bool const house = std::any_of(name.begin(), name.end(), [](wchar_t c) { return c >= L'0' && c <= L'9'; });
		return { house ? L"KindHouse" : L"KindRoad", plain };
	}
	// Those that have an icon of their own within their category; the words are between spaces.
	static constexpr std::pair<wchar_t const*, std::wstring_view> icons[]{
		{ L"KindCafe", L" cafe bakery ice_cream confectionery coffee tea pastry " }, { L"KindTrain", L" station halt railway subway subway_entrance " },
		{ L"KindSchool", L" school university college kindergarten childcare library driving_school music_school public_bookcase " },
		{ L"KindWorship", L" place_of_worship church cathedral chapel mosque synagogue temple monastery wayside_cross wayside_shrine cemetery grave_yard " },
		{ L"KindCulture", L" castle railway_station monument memorial ruins fort townhall town_hall courthouse archaeological_site " },
		{ L"KindPark", L" camp_site caravan_site " }, { L"KindTown", L" country state province region county municipality city town village suburb hamlet quarter neighborhood neighbourhood " },
		{ L"KindPin", L" police fire_station recycling drinking_water water_point water island locality square information embassy car_repair car_wash car_rental bicycle_rental bicycle_repair_station here " } };
	auto const category = Cartograph::Maps::MapView::CategoryOf(spot.Kind);
	KindLook look{ L"KindPin", plain };
	for (auto const& c : Categories()) if (c.is == category) look = { c.icon, c.color };
	if (category == Highlight::Services && word.find(L"post") == word.npos && word != L" parcel_locker ") look.icon = L"KindPin";
	for (auto const& [icon, kinds] : icons) if (kinds.find(word) != kinds.npos) look.icon = icon;
	return look;
}
