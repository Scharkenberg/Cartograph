// What kinds of places there are: OpenStreetMap's words, and the classes of the OpenMapTiles schema, in the categories of the map.
#include "Style.h"
#include "Index.h"
#include <algorithm>
#include <optional>
#include <unordered_map>

namespace carto
{
	namespace
	{
		std::vector<std::string_view> Split(std::string_view text, char by)
		{
			std::vector<std::string_view> parts;
			for (size_t at = 0; at < text.size();)
			{
				size_t const end = std::min(text.find(by, at), text.size());
				if (end > at) parts.push_back(text.substr(at, end - at));
				at = end + 1;
			}
			return parts;
		}

		constexpr std::pair<Category, std::string_view> Kinds[]{
			{ Category::Other, "road house here place water country state city town village suburb hamlet quarter neighborhood neighbourhood isolated_dwelling locality island square" }, // no places to go through a list for
			{ Category::Services, "taxi post post_office post_box parcel_locker police fire_station townhall town_hall courthouse embassy school kindergarten childcare college university recycling drinking_water water_point car_repair car_wash "
				"car_rental bicycle_rental bicycle_repair_station driving_school information tourist_office cemetery grave_yard" },
			{ Category::Food, "restaurant fast_food cafe bar beer pub biergarten ice_cream bakery food_court pastry coffee confectionery canteen hookah_lounge juice_bar tea" },
			{ Category::Fuel, "fuel" },
			{ Category::Charging, "charging_station" },
			{ Category::Hydrogen, "hydrogen_station" },
			{ Category::Stops, "bus railway bus_stop tram_stop station halt bus_station ferry_terminal subway_entrance train_station_entrance aerialway_station aerodrome airport terminal" },
			{ Category::Toilets, "toilets" },
			{ Category::Parking, "parking parking_entrance parking_space bicycle_parking motorcycle_parking rest_area services" },
			{ Category::Health, "hospital pharmacy doctors doctor clinic dentist veterinary chemist optician hearing_aids medical_supply nursing_home social_facility physiotherapist psychotherapist alternative laboratory midwife podiatrist "
				"speech_therapist occupational_therapist healthcare rehabilitation blood_donation counselling centre defibrillator massage audiologist birthing_centre hospice dialysis" },
			{ Category::Money, "bank atm bureau_de_change money_transfer payment_terminal payment_centre money_lender pawnbroker" },
			{ Category::Lodging, "hotel hostel motel guest_house lodging apartment chalet camp_site caravan_site alpine_hut wilderness_hut" },
			{ Category::Leisure, "park garden playground pitch climbing_rock sports_centre stadium swimming_pool swimming_area swimming water_park fitness_centre fitness_station golf_course golf miniature_golf horse_riding ice_rink marina slipway track dance "
				"bowling_alley adult_gaming_centre amusement_arcade beach beach_resort sauna spa_resort picnic_site picnic_table bbq firepit dog_park nature_reserve bird_hide fishing escape_game trampoline_park disc_golf_course tanning_salon "
				"bathing_place public_bath sports_hall resort leisure outdoor_seating shelter recreation_ground common hackerspace boat_rental casino gambling nightclub" },
			{ Category::Culture, "museum theatre cinema arts_centre gallery art_gallery library planetarium community_centre events_venue concert_hall music_venue conference_centre exhibition_centre public_bookcase studio cultural_centre music_school" },
			{ Category::Sights, "attraction castle railway_station monument memorial artwork viewpoint zoo theme_park aquarium place_of_worship church cathedral chapel mosque synagogue temple monastery ruins fort landmark archaeological_site manor tower "
				"wayside_cross wayside_shrine boundary_stone city_gate citywalls building battlefield tomb wreck mine mine_shaft aircraft locomotive tank ship stone pillory cannon historic peak volcano cave_entrance waterfall spring hot_spring "
				"rock cliff arch geyser windmill watermill lighthouse obelisk bridge observatory water_tower tree_row fountain" },
			{ Category::Shops, "shop grocery clothing_store alcohol_shop laundry music car supermarket convenience clothes fashion shoes books book butcher florist hairdresser beauty mobile_phone jewelry greengrocer newsagent stationery tobacco "
				"perfumery gift computer hifi garden_centre car_parts motorcycle travel_agency bookmaker lottery department_store mall furniture electronics hardware doityourself kiosk sports toys bicycle alcohol antiques appliance art baby_goods "
				"bag bathroom_furnishing bed beverages boat boutique brewing_supplies camera candles cannabis caravan carpet charity cheese chocolate collector copyshop cosmetics craft curtain dairy deli doors dry_cleaning e-cigarette electrical "
				"energy erotic fabric farm fireplace fishing_shop flooring frame frozen_food fuel_shop funeral_directors games garden_furniture gas general glaziery glass groundskeeping hairdresser_supply haberdashery health_food herbalist "
				"hunting interior_decoration kitchen leather lighting locksmith locksmiths marketplace military_surplus model musical_instrument nutrition_supplements outdoor paint party pasta pawnbroker_shop pet pet_grooming photo photographer "
				"pottery printer_ink printing pyrotechnics radiotechnics religion scuba_diving seafood second_hand security sewing spices storage_rental swimming_pool_shop tailor tattoo ticket tiles trade trailer truck tyres vacuum_cleaner "
				"variety_store video video_games vending_machine watches water_sports weapons wholesale window_blind wine winery wool outpost rental tool_hire catalogue agrarian household_linen houseware country_store" }
		};

		// Phrases, folded as Fold does it, and the kinds they mean. The umlauts are also there as two letters.
		constexpr std::pair<std::string_view, std::string_view> Phrases[]{
			{ "gas station|petrol station|filling station|petrol|diesel|tankstelle|tanken", "fuel" }, { "charging|charger|ev charging|ladesaule|ladesaeule|ladestation", "charging_station" }, { "hydrogen|wasserstoff", "hydrogen_station" },
			{ "parkplatz|parkhaus|car park|parking lot", "parking" }, { "rastplatz|raststatte|raststaette|rest stop", "rest_area services" }, { "toilet|wc|restroom|toilette|klo", "toilets" }, { "geldautomat|cash machine|cash", "atm" },
			{ "sparkasse", "bank atm" }, { "apotheke", "pharmacy" }, { "drugstore", "pharmacy chemist" }, { "drogerie", "chemist" }, { "arzt|doctor|hausarzt", "doctors clinic" }, { "zahnarzt", "dentist" }, { "tierarzt|vet", "veterinary" },
			{ "krankenhaus|klinik", "hospital clinic" }, { "defibrillator|aed", "defibrillator" }, { "optiker", "optician" },
			{ "backerei|baeckerei|backer|baecker", "bakery" }, { "imbiss|takeaway|doner|doener", "fast_food" }, { "essen|food", "restaurant fast_food" }, { "kneipe", "pub bar" }, { "eis|eisdiele|ice cream", "ice_cream" }, { "biergarten|beer garden", "biergarten" },
			{ "supermarkt|groceries|lebensmittel|einkaufen", "supermarket convenience" }, { "fleischer|metzger", "butcher" }, { "friseur|barber", "hairdresser" }, { "baumarkt|diy", "doityourself hardware" }, { "buchhandlung|bookshop|bookstore", "books" },
			{ "blumen|flowers", "florist" }, { "kleidung", "clothes" }, { "fahrradladen|fahrrad|bike shop", "bicycle" }, { "einkaufszentrum|shopping center|shopping centre", "mall" }, { "getranke|getraenke", "beverages alcohol" },
			{ "werkstatt|autowerkstatt|garage|car repair", "car_repair" }, { "waschanlage|car wash", "car_wash" }, { "autovermietung|car rental", "car_rental" }, { "fahrradverleih|bike rental", "bicycle_rental" },
			{ "post|postamt|post office", "post_office" }, { "briefkasten|mailbox|letterbox", "post_box" }, { "packstation|parcel locker", "parcel_locker" }, { "polizei", "police" }, { "feuerwehr|fire station", "fire_station" }, { "rathaus|town hall|city hall", "townhall" },
			{ "recycling|glascontainer|wertstoffhof", "recycling" }, { "trinkwasser|drinking water", "drinking_water water_point" }, { "schule", "school" }, { "kindergarten|kita", "kindergarten childcare" }, { "universitat|universitaet", "university" },
			{ "spielplatz", "playground" }, { "schwimmbad|freibad|hallenbad|pool|swimming", "swimming_pool water_park sports_centre" }, { "fitness|fitnessstudio|gym", "fitness_centre" }, { "sportplatz", "pitch sports_centre" }, { "picknick|picnic", "picnic_site picnic_table" },
			{ "bibliothek|bucherei|buecherei", "library" }, { "kino|movies", "cinema" }, { "theater", "theatre" }, { "aussicht|aussichtspunkt", "viewpoint" }, { "burg|schloss", "castle" }, { "kirche", "place_of_worship church" }, { "denkmal", "memorial monument" },
			{ "sehenswurdigkeit|sehenswuerdigkeit|sights", "attraction castle monument viewpoint" }, { "campingplatz|camping|campground", "camp_site caravan_site" }, { "jugendherberge", "hostel" }, { "pension", "guest_house" }, { "friedhof|cemetery", "cemetery grave_yard" },
			{ "taxi", "taxi" }, { "touristinformation|tourist information", "tourist_office" } };
	}

	std::optional<Category> KnownCategory(std::string_view kind)
	{
		static auto const all = [] {
			std::unordered_map<std::string_view, Category> map;
			for (auto const& [category, words] : Kinds) for (auto const word : Split(words, ' ')) map.try_emplace(word, category);
			return map;
		}();
		auto const it = all.find(kind);
		return it != all.end() ? std::optional(it->second) : std::nullopt;
	}

	Category CategoryOf(std::string_view kind) { return kind.empty() ? Category::Other : KnownCategory(kind).value_or(Category::Services); }

	std::string_view StationKind(std::string_view kind, std::string_view name)
	{
		if (kind != "fuel") return kind;
		auto const has = [&](std::string_view word) {
			return std::search(name.begin(), name.end(), word.begin(), word.end(), [](char a, char b) { return (a >= 'A' && a <= 'Z' ? char(a + 32) : a) == b; }) != name.end();
		};
		return name.starts_with("H2") || has("wasserstoff") || has("hydrogen") ? "hydrogen_station" : kind;
	}

	int Grade(std::string_view kind)
	{
		static auto const all = [] {
			std::unordered_map<std::string_view, int> map;
			for (auto const word : Split("station halt railway bus_station ferry_terminal aerodrome airport hospital zoo theme_park stadium peak", ' ')) map.emplace(word, 0);
			for (auto const word : Split("tourist_office castle museum cathedral attraction theatre townhall town_hall university mall department_store supermarket viewpoint fuel", ' ')) map.emplace(word, 1);
			for (auto const word : Split("charging_station parking parking_entrance atm parcel_locker toilets playground pitch fitness_station bicycle_rental bicycle_repair_station picnic_site bbq garden", ' ')) map.emplace(word, 3);
			for (auto const word : Split("rock climbing_rock stone cliff tree_row artwork memorial tomb cannon pillory wayside_cross wayside_shrine boundary_stone fountain information public_bookcase outdoor_seating shelter picnic_table firepit vending_machine post_box "
				"recycling defibrillator drinking_water water_point parking_space bicycle_parking motorcycle_parking", ' ')) map.emplace(word, SmallThing);
			return map;
		}();
		auto const it = all.find(kind);
		return it != all.end() ? it->second : 2;
	}

	std::string StopKey(std::string_view name)
	{
		std::string folded, key;
		Fold(name, folded);
		for (size_t i = 0; i < folded.size();)
		{
			auto const splits = [&](char c) { return c == ' ' || c == ',' || c == '.' || c == '(' || c == ')' || c == '/'; };
			if (splits(folded[i])) { ++i; continue; }
			size_t end = i;
			while (end < folded.size() && !splits(folded[end])) ++end;
			auto word = folded.substr(i, end - i);
			if (word == "hbf") word = "hauptbahnhof";
			else if (word == "bf" || word == "bhf") word = "bahnhof";
			else if (word == "pl") word = "platz";
			else if (word == "str") word = "strasse";
			else if (word.size() > 5 && word.ends_with("str")) word += "asse";
			if (!key.empty()) key += ' ';
			key += word;
			i = end;
		}
		return key;
	}

	std::string WholeName(std::string name) { return name.starts_with("DD ") ? "Dresden" + name.substr(2) : name; }

	std::string TrainStop(std::string name)
	{
		std::erase(name, ',');
		for (std::string_view const word : { " Bahnhof", " S-Bahnhof", " Bhf" })
		{
			if (!name.ends_with(word)) continue;
			auto const rest = name.substr(0, name.size() - word.size());
			// "Cottbuser" or "oberer" need their noun, unlike "Weißwasser".
			if (!rest.empty() && !(rest.ends_with("er") && rest.find(' ') != rest.npos)) return rest;
		}
		return name;
	}

	bool IsStop(std::string_view kind)
	{
		for (std::string_view const k : { "bus_stop", "tram_stop", "station", "halt", "bus_station", "bus", "railway", "ferry_terminal" }) if (kind == k) return true;
		return false;
	}

	int MatchStop(std::string const& wanted, std::string const& full, std::string const& brief)
	{
		if (wanted.empty() || full.empty()) return 0;
		if (wanted == full || wanted == brief) return 2;
		auto const within = [](std::string const& a, std::string const& b) { return (" " + a + " ").find(" " + b + " ") != std::string::npos; };
		return within(full, wanted) || within(wanted, full) || (brief.size() > 5 && within(wanted, brief)) ? 1 : 0;
	}

	Category CategoryFor(Attributes const& a)
	{
		// The subclass is OpenStreetMap's own word; for the rarer ones a class like "shop" says enough.
		if (auto const own = KnownCategory(a.subclass)) return *own;
		return CategoryOf(a.cls);
	}

	std::vector<std::string_view> KindsNamed(std::string_view folded)
	{
		while (!folded.empty() && folded.back() == ' ') folded.remove_suffix(1);
		std::vector<std::string_view> found;
		for (auto const& [phrases, kinds] : Phrases)
		{
			// Half a word is enough once it has four letters.
			auto const list = Split(phrases, '|');
			if (std::any_of(list.begin(), list.end(), [&](std::string_view p) { return p == folded || (folded.size() >= 4 && p.substr(0, folded.size()) == folded); }))
				for (auto const k : Split(kinds, ' ')) if (std::find(found.begin(), found.end(), k) == found.end()) found.push_back(k);
		}
		return found;
	}
}
