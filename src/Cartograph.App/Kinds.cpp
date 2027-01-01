#include "Kinds.h"
#include <algorithm>
#include <cwctype>

using namespace winrt;
using Windows::UI::Color;

std::wstring Kind(std::wstring kind)
{
	static constexpr std::pair<std::wstring_view, wchar_t const*> words[]{
		{ L"alcohol", L"Wine and spirits" }, { L"atm", L"Cash machine" }, { L"attraction", L"Sight" }, { L"beauty", L"Beauty salon" }, { L"beer", L"Pub" }, { L"biergarten", L"Beer garden" },
		{ L"books", L"Bookshop" }, { L"car", L"Car dealer" }, { L"chemist", L"Drugstore" }, { L"convenience", L"Convenience store" }, { L"doctors", L"Doctor" }, { L"doityourself", L"DIY store" },
		{ L"dry_cleaning", L"Dry cleaner" }, { L"fast_food", L"Fast food" }, { L"fuel", L"Filling station" }, { L"halt", L"Railway stop" }, { L"information", L"Tourist information" }, { L"jewelry", L"Jeweller" },
		{ L"mall", L"Shopping center" }, { L"neighborhood", L"Quarter" }, { L"pitch", L"Sports ground" }, { L"post_box", L"Letter box" }, { L"station", L"Railway station" }, { L"subway_entrance", L"Subway entrance" },
		{ L"ticket", L"Ticket office" }, { L"townhall", L"Town hall" }, { L"variety_store", L"Variety store" } };
	for (auto const& [word, text] : words) if (kind == word) return text;
	// Shops are called by what they sell.
	static constexpr std::wstring_view goods[]{ L"antiques", L"art", L"bag", L"bicycle", L"chocolate", L"clothes", L"coffee", L"computer", L"cosmetics", L"electronics", L"fabric", L"furniture", L"gift", L"hardware",
		L"mobile_phone", L"music", L"musical_instrument", L"outdoor", L"perfumery", L"pet", L"photo", L"second_hand", L"shoes", L"sports", L"stationery", L"tea", L"tobacco", L"toys", L"video_games", L"watches", L"wine" };
	if (std::find(std::begin(goods), std::end(goods), kind) != std::end(goods)) kind += L"_shop";
	std::replace(kind.begin(), kind.end(), L'_', L' ');
	if (!kind.empty()) kind[0] = static_cast<wchar_t>(std::towupper(kind[0]));
	return kind;
}

KindLook LookOf(Cartograph::Maps::Spot const& spot)
{
	constexpr Color food{ 255, 199, 91, 18 }, fuel{ 255, 138, 109, 0 }, stops{ 255, 20, 121, 90 }, toilets{ 255, 111, 75, 184 }, shop{ 255, 38, 110, 170 }, health{ 255, 192, 40, 59 },
		park{ 255, 62, 125, 50 }, culture{ 255, 138, 90, 60 }, plain{ 255, 95, 102, 110 }, pin{ 255, 200, 24, 106 };
	struct Group { wchar_t const* icon; Color color; std::wstring_view words; }; // the words between spaces
	static constexpr Group groups[]{
		{ L"KindCafe", food, L" cafe bakery ice_cream confectionery coffee tea " },
		{ L"KindFood", food, L" restaurant fast_food bar pub beer biergarten food_court " },
		{ L"KindFuel", fuel, L" fuel charging_station " },
		{ L"KindTrain", stops, L" station halt railway subway subway_entrance " },
		{ L"KindStop", stops, L" bus bus_stop bus_station tram_stop tram stop ferry_terminal platform " },
		{ L"KindToilets", toilets, L" toilets " },
		{ L"KindParking", shop, L" parking bicycle_parking motorcycle_parking " },
		{ L"KindHotel", shop, L" hotel hostel motel guest_house lodging apartment chalet " },
		{ L"KindHealth", health, L" hospital pharmacy doctors doctor clinic dentist veterinary chemist " },
		{ L"KindMoney", plain, L" bank atm bureau_de_change " },
		{ L"KindSchool", plain, L" school university college kindergarten library " },
		{ L"KindWorship", culture, L" place_of_worship church cathedral chapel mosque synagogue temple " },
		{ L"KindCulture", culture, L" museum theatre cinema arts_centre gallery townhall courthouse castle monument memorial " },
		{ L"KindSight", culture, L" attraction viewpoint artwork information zoo theme_park " },
		{ L"KindPark", park, L" park garden playground forest wood nature_reserve picnic_site camp_site pitch golf_course " },
		{ L"KindTown", plain, L" country state city town village suburb hamlet quarter neighborhood neighbourhood " } };
	static constexpr std::wstring_view neither = L" water post_box police fire_station recycling waste_basket bench drinking_water fountain shelter telephone office ";
	std::wstring const kind(spot.Kind), word = L" " + kind + L" ";
	if (kind.empty()) return { L"KindPin", pin };
	if (kind == L"road")
	{
		std::wstring_view const name = spot.Name;
		bool const house = std::any_of(name.begin(), name.end(), [](wchar_t c) { return c >= L'0' && c <= L'9'; });
		return { house ? L"KindHouse" : L"KindRoad", plain };
	}
	for (auto const& g : groups) if (g.words.find(word) != g.words.npos) return { g.icon, g.color };
	if (neither.find(word) != neither.npos) return { L"KindPin", plain };
	return { L"KindShop", shop }; // OpenStreetMap has hundreds of words for shops
}
