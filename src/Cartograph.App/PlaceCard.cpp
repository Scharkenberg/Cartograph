#include "PlaceCard.h"
#include "OpenHours.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cwchar>
#include <cwctype>
#include <ctime>
#include <vector>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.System.h>
#include <winrt/Windows.UI.Text.h>
#include <winrt/Windows.UI.Xaml.Automation.h>
#include <winrt/Windows.UI.Xaml.Markup.h>
#include <winrt/Windows.UI.Xaml.Media.h>

using namespace winrt;
using namespace Windows::UI::Xaml;
using namespace Windows::UI::Xaml::Controls;
using Cartograph::Maps::Spot;

namespace
{
	constexpr wchar_t Comma[] = L", ";

	std::wstring Get(MoreDetails const& more, wchar_t const* key)
	{
		auto const it = more.find(key);
		return it == more.end() ? std::wstring() : it->second;
	}
	bool Is(MoreDetails const& more, wchar_t const* key) { auto const v = Get(more, key); return !v.empty() && v != L"no" && v != L"none"; }

	// "italian;pizza" as "Italian, pizza".
	std::wstring Listed(std::wstring text)
	{
		std::wstring out;
		for (size_t i = 0; i < text.size(); ++i)
		{
			if (text[i] != L';') { out += text[i] == L'_' ? L' ' : text[i]; continue; }
			out += L", ";
			while (i + 1 < text.size() && text[i + 1] == L' ') ++i;
		}
		if (!out.empty()) out[0] = static_cast<wchar_t>(std::towupper(out[0]));
		return out;
	}
	void Add(std::wstring& all, std::wstring const& one, wchar_t const* between = Comma) { if (!one.empty()) all += (all.empty() ? L"" : between) + one; }
	// "Cash, cards", but "Toilets, ATM, Wi-Fi".
	void AddWord(std::wstring& all, std::wstring word)
	{
		if (word.empty()) return;
		if (!all.empty() && word.size() > 1 && std::iswlower(word[1]) && word != L"Wi-Fi") word[0] = static_cast<wchar_t>(std::towlower(word[0]));
		Add(all, word);
	}

	std::wstring Clock(int minutes)
	{
		wchar_t text[16];
		swprintf_s(text, L"%02d:%02d", minutes / 60, minutes % 60);
		return text;
	}

	struct Writer
	{
		StackPanel panel;
		ResourceDictionary look;
		Style resource(wchar_t const* name) const { return look.Lookup(box_value(name)).as<Style>(); }

		TextBlock Text(std::wstring const& text, double size = 14) const
		{
			TextBlock block;
			block.Text(text);
			block.FontSize(size);
			block.TextWrapping(TextWrapping::Wrap);
			return block;
		}
		// An icon in the column of the tile above, and what belongs to it: a template's name, or a letter of the icon font.
		Grid Row(wchar_t const* icon, UIElement const& content) const
		{
			Grid row;
			row.Padding({ 14, 4, 14, 8 });
			if (icon[0] < 0xE000)
			{
				ContentControl sign;
				sign.Template(look.Lookup(box_value(icon)).as<ControlTemplate>());
				sign.IsTabStop(false);
				sign.Opacity(0.7);
				sign.Margin({ 6, -2, 0, 0 });
				sign.HorizontalAlignment(HorizontalAlignment::Left);
				sign.VerticalAlignment(VerticalAlignment::Top);
				row.Children().Append(sign);
			}
			else
			{
				TextBlock sign;
				sign.Style(resource(L"Glyph"));
				sign.Text(icon);
				sign.Width(32);
				sign.TextAlignment(TextAlignment::Center);
				sign.HorizontalAlignment(HorizontalAlignment::Left);
				sign.VerticalAlignment(VerticalAlignment::Top);
				sign.Margin({ 0, 1, 0, 0 });
				sign.Opacity(0.7);
				row.Children().Append(sign);
			}
			if (auto const e = content.try_as<FrameworkElement>()) e.Margin({ 44, 0, 0, 0 });
			row.Children().Append(content);
			return row;
		}
		void Line(wchar_t const* icon, std::wstring const& text) const { if (!text.empty()) panel.Children().Append(Row(icon, Text(text))); }
		void Link(wchar_t const* icon, std::wstring const& text, std::wstring const& link) const
		{
			Button button;
			button.Style(resource(L"Flat"));
			button.MinHeight(40);
			auto const label = Text(text);
			label.TextTrimming(TextTrimming::CharacterEllipsis);
			label.TextWrapping(TextWrapping::NoWrap);
			auto const row = Row(icon, label);
			row.Padding({ 14, 8, 14, 8 });
			button.Content(row);
			Automation::AutomationProperties::SetName(button, text);
			button.Click([link](auto&&, auto&&) {
				try { Windows::System::Launcher::LaunchUriAsync(Windows::Foundation::Uri(link)); }
				catch (hresult_error const&) {} // not a link; already in the log
			});
			panel.Children().Append(button);
		}
		// Words on the left, numbers on the right.
		Grid Pair(std::wstring const& left, std::wstring const& right, bool strong) const
		{
			Grid pair;
			auto const name = Text(left), value = Text(right, 15);
			value.HorizontalAlignment(HorizontalAlignment::Right);
			value.FontWeight(Windows::UI::Text::FontWeights::SemiBold());
			if (strong) name.FontWeight(Windows::UI::Text::FontWeights::SemiBold());
			else value.Opacity(0.8);
			pair.Children().Append(name);
			pair.Children().Append(value);
			pair.Margin({ 0, 0, 0, 4 });
			return pair;
		}
	};

	// The fuels by OpenStreetMap's words, without those whose price is known.
	std::wstring SoldFuels(MoreDetails const& more, Station const* station)
	{
		static constexpr struct { wchar_t const* key; wchar_t const* word; uint32_t is; } fuels[]{
			{ L"fuel:octane_95", L"Super E5", E5 }, { L"fuel:e5", L"Super E5", E5 }, { L"fuel:octane_91", L"Normal", 0 }, { L"fuel:e10", L"Super E10", E10 }, { L"fuel:octane_98", L"Super 98", 0 }, { L"fuel:octane_100", L"Super 100", 0 }, { L"fuel:octane_102", L"Super 102", 0 }, { L"fuel:e85", L"E85", 0 },
			{ L"fuel:diesel", L"Diesel", Diesel }, { L"fuel:HGV_diesel", L"Truck diesel", 0 }, { L"fuel:HVO100", L"HVO100", 0 }, { L"fuel:biodiesel", L"Biodiesel", 0 }, { L"fuel:lpg", L"LPG", Lpg }, { L"fuel:cng", L"CNG", Cng }, { L"fuel:lng", L"LNG", 0 },
			{ L"fuel:h35", L"Hydrogen 350 bar", 0 }, { L"fuel:h70", L"Hydrogen 700 bar", 0 }, { L"fuel:electricity", L"Electric", Electric }, { L"fuel:adblue", L"AdBlue", 0 }, { L"fuel:adblue:canister", L"AdBlue canisters", 0 } };
		uint32_t priced = 0;
		if (station) for (auto const& p : station->prices) priced |= p.fuels;
		std::wstring all;
		for (auto const& f : fuels) if (Is(more, f.key) && !(f.is & priced) && all.find(f.word) == all.npos) Add(all, f.word);
		return all;
	}

	std::wstring Plug(std::wstring const& key)
	{
		static constexpr std::pair<std::wstring_view, wchar_t const*> plugs[]{ { L"type2", L"Type 2" }, { L"type2_cable", L"Type 2, cable" }, { L"type2_combo", L"CCS" }, { L"chademo", L"CHAdeMO" }, { L"schuko", L"Schuko" }, { L"type1", L"Type 1" },
			{ L"type1_combo", L"CCS 1" }, { L"type3c", L"Type 3C" }, { L"tesla_supercharger", L"Tesla" }, { L"tesla_supercharger_ccs", L"Tesla CCS" }, { L"tesla_destination", L"Tesla" }, { L"nacs", L"NACS" }, { L"mcs", L"MCS" },
			{ L"cee_blue", L"CEE blue" }, { L"cee_red_16a", L"CEE 16 A" }, { L"cee_red_32a", L"CEE 32 A" }, { L"cee_red_63a", L"CEE 63 A" }, { L"typee", L"Type E" } };
		for (auto const& [word, name] : plugs) if (key == word) return name;
		return Listed(key);
	}

	// "150 kW", "150000" and "22 kW;50 kW": the strongest one in kilowatts, 0 when it is not told.
	double Kilowatts(std::wstring const& power)
	{
		double most = 0;
		for (size_t at = 0; at < power.size(); at = std::min(power.find(L';', at), power.size() - 1) + 1)
			if (double const one = std::wcstod(power.c_str() + at, nullptr); std::isfinite(one)) most = std::max(most, one > 1000 ? one / 1000 : one);
		return most;
	}

	struct Socket { std::wstring name, count, power; double kilowatts; };

	// The strongest first.
	std::vector<Socket> Sockets(MoreDetails const& more)
	{
		std::vector<Socket> all;
		for (auto const& [key, count] : more)
		{
			if (!key.starts_with(L"socket:") || key.find(L':', 7) != key.npos || count == L"no" || count == L"0") continue;
			auto power = Get(more, (key + L":output").c_str());
			double const kilowatts = Kilowatts(power);
			if (!power.empty() && power.find_first_not_of(L"0123456789.") == power.npos) power += kilowatts < std::wcstod(power.c_str(), nullptr) ? L" W" : L" kW";
			all.push_back({ Plug(key.substr(7)), count.find_first_not_of(L"0123456789") == count.npos ? count : L"", Listed(power), kilowatts });
		}
		std::stable_sort(all.begin(), all.end(), [](Socket const& a, Socket const& b) { return a.kilowatts > b.kilowatts; });
		return all;
	}

	// What can stop someone from using a place: what it costs, who may, whether the car fits, and where in the building it is.
	std::wstring Terms(std::wstring_view kind, MoreDetails const& more)
	{
		std::wstring all;
		if (auto const emergency = Get(more, L"emergency"); kind == L"hospital" && emergency == L"yes") AddWord(all, L"Emergency room");
		else if (kind == L"hospital" && emergency == L"no") AddWord(all, L"No emergency room");
		auto const fee = Get(more, L"fee");
		if (fee == L"no") AddWord(all, L"Free");
		else if (!fee.empty() && fee != L"yes") AddWord(all, L"Fee " + Hours(fee)); // "Mo-Fr 08:00-18:00"
		else if (fee == L"yes" && Get(more, L"charge").empty()) AddWord(all, L"Fee");
		auto const access = Get(more, L"access");
		if (access == L"customers") AddWord(all, L"Customers only");
		else if (access == L"private" || access == L"permit") AddWord(all, L"Private");
		if (kind == L"charging_station" && Get(more, L"motorcar") == L"no") AddWord(all, Is(more, L"bicycle") ? L"Bikes only" : L"Not for cars");
		if (kind == L"parking" || kind == L"parking_entrance")
		{
			auto const built = Get(more, L"parking");
			AddWord(all, built == L"underground" ? L"Underground" : built == L"multi-storey" ? L"Parking garage" : built == L"rooftop" ? L"Rooftop" : L"");
			if (Is(more, L"park_ride")) AddWord(all, L"Park and ride");
		}
		if (auto const height = Get(more, L"maxheight"); !height.empty() && height[0] >= L'0' && height[0] <= L'9') AddWord(all, L"Up to " + height + (height.find_first_not_of(L"0123456789.") == height.npos ? L" m high" : L" high"));
		if (auto const stay = Get(more, L"maxstay"); !stay.empty() && stay != L"no" && stay != L"none") AddWord(all, L"Up to " + stay);
		if (auto const spaces = Get(more, L"capacity"); !spaces.empty() && spaces.find_first_not_of(L"0123456789") == spaces.npos) AddWord(all, spaces + (spaces == L"1" ? L" space" : L" spaces"));
		if (auto const spaces = Get(more, L"capacity:disabled"); !spaces.empty() && spaces != L"no" && spaces != L"0") AddWord(all, spaces == L"yes" ? L"Accessible spaces" : spaces + L" accessible spaces");
		if (auto const level = Listed(Get(more, L"level")); !level.empty() && level != L"0") AddWord(all, L"Level " + level);
		return all;
	}

	std::wstring Features(MoreDetails const& more)
	{
		std::wstring all;
		if (auto const stars = Get(more, L"stars"); !stars.empty()) AddWord(all, stars + L" stars");
		if (auto const rooms = Get(more, L"rooms"); !rooms.empty()) AddWord(all, rooms + L" rooms");
		auto const wheels = Get(more, L"wheelchair");
		if (wheels == L"yes" || wheels == L"designated") AddWord(all, L"Wheelchair accessible");
		else if (wheels == L"limited") AddWord(all, L"Partly wheelchair accessible");
		else if (wheels == L"no") AddWord(all, L"Not wheelchair accessible");
		auto const net = Get(more, L"internet_access");
		if (net == L"wlan" || net == L"yes" || net == L"wifi") AddWord(all, L"Wi-Fi");
		static constexpr std::pair<wchar_t const*, wchar_t const*> plain[]{ { L"outdoor_seating", L"Outdoor seating" }, { L"takeaway", L"Takeout" }, { L"delivery", L"Delivery" }, { L"drive_through", L"Drive-through" },
			{ L"reservation", L"Reservations" }, { L"breakfast", L"Breakfast" }, { L"microbrewery", L"Own brewery" }, { L"kids_area", L"Kids' area" }, { L"air_conditioning", L"Air conditioning" }, { L"swimming_pool", L"Pool" }, { L"self_service", L"Self-service" },
			{ L"car_wash", L"Car wash" }, { L"compressed_air", L"Air" }, { L"toilets", L"Toilets" }, { L"shower", L"Showers" }, { L"drinking_water", L"Drinking water" }, { L"changing_table", L"Changing table" }, { L"atm", L"ATM" },
			{ L"dispensing", L"Prescriptions" }, { L"covered", L"Covered" }, { L"supervised", L"Supervised" }, { L"tents", L"Tents" }, { L"caravans", L"RVs" }, { L"power_supply", L"Power" }, { L"organic", L"Organic" }, { L"second_hand", L"Second-hand" } };
		for (auto const& [key, word] : plain) if (Is(more, key)) AddWord(all, word);
		if (auto const dog = Get(more, L"dog"); dog == L"yes" || dog == L"leashed") AddWord(all, L"Dogs allowed");
		else if (dog == L"no") AddWord(all, L"No dogs");
		for (auto const& [key, word] : { std::pair{ L"diet:vegetarian", L"Vegetarian" }, { L"diet:vegan", L"Vegan" }, { L"diet:gluten_free", L"Gluten-free" }, { L"diet:halal", L"Halal" }, { L"diet:kosher", L"Kosher" } })
			if (Is(more, key)) AddWord(all, Get(more, key) == L"only" ? word + std::wstring(L" only") : word);
		return all;
	}

	std::wstring Payments(MoreDetails const& more)
	{
		std::wstring all;
		if (Get(more, L"payment:cash") == L"no") AddWord(all, L"No cash");
		else if (Is(more, L"payment:cash")) AddWord(all, L"Cash");
		bool cards = false;
		for (auto const key : { L"payment:cards", L"payment:credit_cards", L"payment:debit_cards", L"payment:visa", L"payment:mastercard", L"payment:girocard", L"payment:maestro", L"payment:visa_debit" }) cards |= Is(more, key);
		if (cards) AddWord(all, L"Cards");
		if (Is(more, L"payment:contactless")) AddWord(all, L"Contactless");
		if (Is(more, L"payment:app")) AddWord(all, L"App");
		if (Is(more, L"authentication:none")) AddWord(all, L"No sign-up");
		return all;
	}
}

std::wstring Hours(std::wstring_view text)
{
	if (text == L"24/7") return L"Open 24 hours";
	static constexpr std::pair<std::wstring_view, wchar_t const*> words[]{ { L"Mo", L"Mon" }, { L"Tu", L"Tue" }, { L"We", L"Wed" }, { L"Th", L"Thu" }, { L"Fr", L"Fri" }, { L"Sa", L"Sat" }, { L"Su", L"Sun" },
		{ L"PH", L"Public holidays" }, { L"SH", L"School holidays" }, { L"off", L"closed" } };
	std::wstring out;
	for (size_t at = 0; at < text.size();)
	{
		size_t end = at;
		while (end < text.size() && std::iswalpha(text[end])) ++end;
		if (end > at)
		{
			std::wstring word(text.substr(at, end - at));
			for (auto const& [from, to] : words) if (word == from) { word = to; break; }
			out += word;
			at = end;
			continue;
		}
		if (text[at] == L';')
		{
			out += L'\n';
			while (at + 1 < text.size() && text[at + 1] == L' ') ++at;
		}
		else if (text[at] == L',' && at + 1 < text.size() && text[at + 1] != L' ') out += L", ";
		else out += text[at] == L'-' ? L'\u2013' : text[at];
		++at;
	}
	return out;
}

std::wstring Gist(std::wstring_view kind, MoreDetails const& more, uint32_t chosen)
{
	if (kind == L"charging_station")
	{
		auto const sockets = Sockets(more);
		if (sockets.empty()) return Terms(kind, more);
		wchar_t text[24]{};
		auto const fits = std::find_if(sockets.begin(), sockets.end(), [&](Socket const& s) {
			return ((chosen & Ccs) && (s.name == L"CCS" || s.name == L"Tesla CCS")) || ((chosen & Type2) && s.name.starts_with(L"Type 2")) || ((chosen & Chademo) && s.name == L"CHAdeMO");
		});
		auto const& best = fits == sockets.end() ? sockets[0] : *fits;
		if (best.kilowatts > 0) swprintf_s(text, L" %.4g kW", best.kilowatts);
		return best.name + text + (Get(more, L"motorcar") == L"no" ? L", not for cars" : L"");
	}
	if (kind == L"parking" || kind == L"parking_entrance" || kind == L"toilets") return Terms(kind, more);
	return Listed(Get(more, L"cuisine"));
}

std::wstring OpenText(std::wstring_view hours, bool& open, double ahead)
{
	std::time_t const then = std::time(nullptr) + static_cast<int32_t>(ahead);
	std::tm local{};
	localtime_s(&local, &then);
	int const day = (local.tm_wday + 6) % 7;
	auto const state = IsOpen(hours, day, local.tm_hour * 60 + local.tm_min);
	if (!state) return {};
	open = state->open;
	if (state->minutes < 0) return open ? L"Open 24 hours" : L"Closed";
	static constexpr wchar_t const* days[]{ L"Mon ", L"Tue ", L"Wed ", L"Thu ", L"Fri ", L"Sat ", L"Sun " };
	std::wstring const when = (state->days && !(open && state->days == 1) ? days[(day + state->days) % 7] : L"") + Clock(state->minutes);
	return (open ? L"Open until " : L"Closed until ") + when;
}

void ShowMore(StackPanel const& sells, StackPanel const& panel, ResourceDictionary const& look, Spot const& spot, Cartograph::Maps::PlaceDetails const& details, MoreDetails const& more, Station const* station, uint32_t chosen)
{
	sells.Children().Clear();
	panel.Children().Clear();
	Writer const first{ sells, look }, w{ panel, look };

	// What it sells. What the user's car takes is in bold, and the rest stays readable: the registers ask for that.
	auto const sold = SoldFuels(more, station);
	if (station || !sold.empty())
	{
		StackPanel list;
		if (station)
		{
			for (auto const& p : station->prices) list.Children().Append(w.Pair(p.word, Euros(p.euros), (p.fuels & chosen) != 0));
			std::time_t const at = std::chrono::system_clock::to_time_t(station->at);
			std::tm local{};
			localtime_s(&local, &at);
			auto const name = w.Text(station->source->name + std::wstring(Comma) + Clock(local.tm_hour * 60 + local.tm_min), 12);
			name.Opacity(0.7);
			Button source;
			source.Style(w.resource(L"Flat"));
			source.MinHeight(28);
			source.Content(name);
			Automation::AutomationProperties::SetName(source, name.Text());
			source.Click([link = station->source->link](auto&&, auto&&) { Windows::System::Launcher::LaunchUriAsync(Windows::Foundation::Uri(link)); });
			list.Children().Append(source);
		}
		if (!sold.empty())
		{
			auto const text = w.Text(sold);
			if (station) text.Margin({ 0, 6, 0, 0 });
			list.Children().Append(text);
		}
		sells.Children().Append(w.Row(L"KindFuel", list));
	}

	// Plugs: how many, and how strong.
	StackPanel plugs;
	for (auto const& p : Sockets(more)) plugs.Children().Append(w.Pair(p.name, p.count + (p.count.empty() || p.power.empty() ? L"" : L" \u00D7 ") + p.power, false));
	if (plugs.Children().Size()) sells.Children().Append(w.Row(L"KindCharging", plugs));
	first.Line(L"KindMoney", Listed(Get(more, L"charge")));

	first.Line(L"\uE946", Terms(spot.Kind, more));
	first.Line(L"KindFood", Listed(Get(more, L"cuisine")));
	first.Line(L"KindHealth", Listed(Get(more, L"healthcare:speciality")));
	first.Line(L"\uE823", Hours(Get(more, L"collection_times").empty() ? Get(more, L"service_times") : Get(more, L"collection_times")));

	std::wstring who;
	for (auto const key : { L"brand", L"operator", L"network" }) // a filling station's operator is its tenant
		if (auto const v = Listed(Get(more, key)); !v.empty() && !(spot.Kind == L"fuel" && key == std::wstring_view(L"operator")) && v != Listed(std::wstring(spot.Name)) && who.find(v) == who.npos) Add(who, v);
	// At a charger or a cash machine, whose it is and how to pay decides whether one's card works.
	bool const cards = spot.Kind == L"charging_station" || spot.Kind == L"atm";
	(cards ? first : w).Line(L"\uE8C7", Payments(more));
	(cards ? first : w).Line(L"\uE716", who);

	// One that is closed is of no use at night, but another one nearby has to be open.
	bool open = true;
	std::wstring const postcode(details.Postcode);
	if (spot.Kind == L"pharmacy" && !details.Hours.empty() && !OpenText(details.Hours, open).empty() && !open && postcode.size() == 5 && spot.Longitude > 5.8 && spot.Latitude > 47.2)
		first.Link(L"KindHealth", L"Pharmacies on duty", L"https://www.aponet.de/apotheke/notdienstsuche/" + postcode); // of the German pharmacists' association
	if (auto const menu = Get(more, L"website:menu"); menu.starts_with(L"http")) w.Link(L"KindFood", L"Menu", menu);
	if (auto const kitchen = Get(more, L"opening_hours:kitchen"); !kitchen.empty()) w.Line(L"\uE823", L"Kitchen\n" + Hours(kitchen));

	std::wstring recycled;
	for (auto const& [key, value] : more) if (key.starts_with(L"recycling:") && value == L"yes") Add(recycled, Listed(key.substr(10)), L", ");
	auto about = Features(more);
	Add(about, Listed(Get(more, L"sport")));
	Add(about, Listed(Get(more, L"denomination").empty() ? Get(more, L"religion") : Get(more, L"denomination")));
	Add(about, recycled);
	w.Line(L"\uE946", about);

	std::wstring story = Get(more, L"description:en").empty() ? Get(more, L"description") : Get(more, L"description:en");
	std::wstring made = Get(more, L"artist_name").empty() ? Get(more, L"architect") : Get(more, L"artist_name");
	Add(made, Get(more, L"start_date"), L", ");
	if (!made.empty()) Add(story, made, L"\n");
	if (auto const words = Get(more, L"inscription"); !words.empty()) Add(story, L"\u201C" + words + L"\u201D", L"\n");
	w.Line(L"\uE8A5", story);

	auto mail = Get(more, L"email").empty() ? Get(more, L"contact:email") : Get(more, L"email");
	mail = mail.substr(0, mail.find(L';'));
	if (mail.find(L'@') != mail.npos && mail.find_first_of(L" ?&") == mail.npos) w.Link(L"\uE715", mail, L"mailto:" + mail);
	// "de:Frauenkirche (Dresden)"
	if (auto const page = Get(more, L"wikipedia"); page.find(L':') >= 2 && page.find(L':') <= 12 && page.find_first_not_of(L"abcdefghijklmnopqrstuvwxyz-") == page.find(L':'))
	{
		auto const colon = page.find(L':');
		auto title = page.substr(colon + 1);
		std::replace(title.begin(), title.end(), L' ', L'_');
		w.Link(L"\uE82D", L"Wikipedia", L"https://" + page.substr(0, colon) + L".wikipedia.org/wiki/" + std::wstring(Windows::Foundation::Uri::EscapeComponent(title)));
	}
}
