#include "Prices.h"
#include "CrashLog.h"
#include "Signs.h"
#include <algorithm>
#include <cmath>
#include <cwchar>
#include <winrt/Windows.Data.Json.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Storage.h>
#include <winrt/Windows.Storage.Streams.h>
#include <winrt/Windows.Web.Http.h>
#include <winrt/Windows.Web.Http.Filters.h>

using namespace winrt;
using namespace Windows::Data::Json;
using Cartograph::Maps::Energies;
using Cartograph::Maps::Spot;
using std::chrono::steady_clock;

namespace
{
	constexpr double Radius = 10000, Inner = 6000; // meters: what is loaded, and how far the middle may move in it
	constexpr std::chrono::seconds Fresh{ 300 }, Pause{ 61 }, LongPause{ 900 }; // Tankerkönig asks for one request a minute at most, and refuses more than it likes
	constexpr std::chrono::minutes Old{ 30 }; // from then on a price is not shown any more

	struct Source { PriceSource is; double south, west, north, east; };
	constexpr Source Sources[]{
		{ { L"Tankerk\u00F6nig, MTS-K", L"https://creativecommons.tankerkoenig.de" }, 47.2, 5.8, 55.1, 15.1 },
		{ { L"prix-carburants.gouv.fr", L"https://www.prix-carburants.gouv.fr" }, 41.3, -5.2, 51.1, 9.6 },
		{ { L"goriva.si", L"https://goriva.si" }, 45.4, 13.3, 46.9, 16.6 } };

	auto Settings() { return Windows::Storage::ApplicationData::Current().LocalSettings().Values(); }

	double Number(JsonObject const& o, wchar_t const* name)
	{
		if (!o.HasKey(name)) return 0;
		auto const v = o.GetNamedValue(name);
		if (v.ValueType() == JsonValueType::Number) return v.GetNumber();
		return v.ValueType() == JsonValueType::String ? std::wcstod(v.GetString().c_str(), nullptr) : 0;
	}

	struct Column { wchar_t const* name; uint32_t fuels; wchar_t const* word; };

	std::vector<Station> Read(size_t source, JsonObject const& all)
	{
		static constexpr Column german[]{ { L"e5", E5, L"Super E5" }, { L"e10", E10, L"Super E10" }, { L"diesel", Diesel, L"Diesel" } };
		static constexpr Column french[]{ { L"e10_prix", E10, L"SP95-E10" }, { L"sp95_prix", E5, L"SP95" }, { L"sp98_prix", E5, L"SP98" }, { L"gazole_prix", Diesel, L"Diesel" }, { L"e85_prix", 0, L"E85" }, { L"gplc_prix", Lpg, L"LPG" } };
		static constexpr Column slovene[]{ { L"95", E5 | E10, L"95" }, { L"98", E5, L"98" }, { L"100", E5, L"100" }, { L"dizel", Diesel, L"Diesel" }, { L"dizel-premium", Diesel, L"Premium diesel" }, { L"hvo", 0, L"HVO" },
			{ L"avtoplin-lpg", Lpg, L"LPG" }, { L"cng", Cng, L"CNG" } };
		std::vector<Station> found;
		for (auto const& item : all.GetNamedArray(source == 0 ? L"stations" : L"results"))
		{
			auto const o = item.GetObject();
			Station s{ Number(o, L"lat"), Number(o, L"lng"), {}, &Sources[source].is, std::chrono::system_clock::now(), {} };
			if (o.HasKey(L"isOpen") && o.GetNamedValue(L"isOpen").ValueType() == JsonValueType::Boolean) s.open = o.GetNamedBoolean(L"isOpen");
			auto prices = o;
			if (source == 1)
			{
				if (!o.HasKey(L"geom") || o.GetNamedValue(L"geom").ValueType() != JsonValueType::Object) continue;
				auto const at = o.GetNamedObject(L"geom");
				s.latitude = Number(at, L"lat");
				s.longitude = Number(at, L"lon");
			}
			if (source == 2)
			{
				if (!o.HasKey(L"prices") || o.GetNamedValue(L"prices").ValueType() != JsonValueType::Object) continue;
				prices = o.GetNamedObject(L"prices");
			}
			auto const take = [&](auto const& columns) {
				for (auto const& c : columns) if (double const euros = Number(prices, c.name); euros > 0.1 && euros < 10) s.prices.push_back({ c.fuels, c.word, euros });
			};
			if (source == 0) take(german);
			else if (source == 1) take(french);
			else take(slovene);
			if (!s.prices.empty()) found.push_back(std::move(s));
		}
		return found;
	}
}

std::vector<FuelName> const& Fuels()
{
	static std::vector<FuelName> const all{ { E5, L"E5", L"KindFuel" }, { E10, L"E10", L"KindFuel" }, { Diesel, L"Diesel", L"KindFuel" }, { Lpg, L"LPG", L"KindFuel" }, { Cng, L"CNG", L"KindFuel" },
		{ Electric, L"Electric", L"KindCharging" }, { Hydrogen, L"Hydrogen", L"KindHydrogen" }, { Type2, L"Type 2", L"KindPlug" }, { Ccs, L"CCS", L"KindPlug" }, { Chademo, L"CHAdeMO", L"KindPlug" } };
	return all;
}

uint32_t ChosenFuels() { return static_cast<uint32_t>(unbox_value_or<int32_t>(Settings().TryLookup(L"fuels"), 0)) & 1023; }
void KeepFuels(uint32_t fuels) { Settings().Insert(L"fuels", box_value(static_cast<int32_t>(fuels))); }

Energies EnergiesOf(uint32_t fuels)
{
	auto all = Energies::None;
	for (auto const& [fuel, energy] : { std::pair{ uint32_t(E5 | E10), Energies::Petrol }, { uint32_t(Diesel), Energies::Diesel }, { uint32_t(Lpg), Energies::Lpg }, { uint32_t(Cng), Energies::Cng }, { uint32_t(Electric), Energies::Electric }, { uint32_t(Hydrogen), Energies::Hydrogen } })
		if (fuels & fuel) all = all | energy;
	if (fuels & Electric) for (auto const& [plug, energy] : { std::pair{ uint32_t(Type2), Energies::Type2 }, { uint32_t(Ccs), Energies::Ccs }, { uint32_t(Chademo), Energies::Chademo } }) if (fuels & plug) all = all | energy;
	return all;
}

Prices::Prices()
{
	m_again.Interval(std::chrono::seconds(5));
	m_again.Tick([this](auto&&, auto&&) { m_again.Stop(); if (auto const w = std::exchange(m_wanted, {})) Want(w->first, w->second); });
	m_aging.Tick([this](auto&&, auto&&) { Age(); });
}

void Prices::SetKey(std::wstring key, std::optional<std::pair<double, double>> at)
{
	m_key = std::move(key);
	std::erase_if(m_loads, [](Load const& l) { return l.source == &Sources[0].is; });
	m_state[0] = PriceState::Unknown;
	m_asked[0] = {}; // the limit is that of the other key
	if (at && !m_key.empty())
	{
		// Where there is nothing to know, the middle of Berlin does.
		auto const& s = Sources[0];
		if (at->first < s.south || at->first > s.north || at->second < s.west || at->second > s.east) at = { 52.52, 13.405 };
		m_asked[0] = steady_clock::now();
		m_state[0] = PriceState::Asking;
		Get(0, at->first, at->second);
	}
	if (changed) changed();
}

void Prices::Age()
{
	m_aging.Stop();
	auto const now = steady_clock::now();
	bool const gone = std::erase_if(m_loads, [&](Load const& l) { return now - l.at >= Old; }) > 0;
	if (!m_loads.empty())
	{
		auto const first = std::min_element(m_loads.begin(), m_loads.end(), [](Load const& a, Load const& b) { return a.at < b.at; })->at;
		m_aging.Interval(std::chrono::duration_cast<Windows::Foundation::TimeSpan>(first + Old - now) + std::chrono::seconds(1));
		m_aging.Start();
	}
	if (gone && changed) changed();
}

void Prices::Want(double latitude, double longitude)
{
	auto const now = steady_clock::now();
	for (size_t i = 0; i < std::size(Sources); ++i)
	{
		auto const& s = Sources[i];
		if (latitude < s.south || latitude > s.north || longitude < s.west || longitude > s.east || (i == 0 && (m_key.empty() || m_state[0] == PriceState::Refused))) continue;
		if (std::any_of(m_loads.begin(), m_loads.end(), [&](Load const& l) { return l.source == &s.is && now - l.at < Fresh && Meters(l.latitude, l.longitude, latitude, longitude) < Inner; })) continue;
		if (m_asked[i] != steady_clock::time_point{} && now - m_asked[i] < (m_state[i] == PriceState::Limited ? LongPause : Pause))
		{
			if (m_state[i] != PriceState::Fine && m_state[i] != PriceState::Asking) continue; // after a failure it waits for the user
			m_wanted = { latitude, longitude }; // only the last one that the user went to
			if (!m_again.IsEnabled()) m_again.Start();
			continue;
		}
		m_asked[i] = now;
		m_state[i] = PriceState::Asking;
		Get(i, latitude, longitude);
	}
}

Windows::Foundation::IAsyncOperation<hstring> Prices::Ask(size_t source, std::wstring link)
{
	if (source == 0 && !pretend.empty())
	{
		if (pretend != L"fine" && pretend != L"closed") co_return hstring(pretend);
		// One that is open, and has no E5, where it was asked for, and one that is closed.
		double latitude = 0, longitude = 0;
		swscanf_s(link.c_str() + link.find(L'?'), L"?lat=%lf&lng=%lf", &latitude, &longitude);
		wchar_t text[500];
		swprintf_s(text, LR"({"ok":true,"stations":[{"lat":%f,"lng":%f,"diesel":1.659,"e5":false,"e10":1.719,"isOpen":%ls},{"lat":%f,"lng":%f,"diesel":1.599,"e5":1.749,"e10":1.689,"isOpen":false}]})", latitude, longitude, pretend == L"fine" ? L"true" : L"false", latitude + 0.004, longitude);
		co_return hstring(text);
	}
	using namespace Windows::Web::Http;
	// Prices of the day before are no use, and a link with a key doesn't belong into a cache.
	Filters::HttpBaseProtocolFilter filter;
	filter.CacheControl().ReadBehavior(Filters::HttpCacheReadBehavior::MostRecent);
	filter.CacheControl().WriteBehavior(Filters::HttpCacheWriteBehavior::NoCache);
	HttpResponseMessage answer{ nullptr };
	try { answer = co_await HttpClient(filter).GetAsync(Windows::Foundation::Uri(link)); }
	catch (hresult_error const&) { co_return L"offline"; } // not its words: they can hold the link
	auto const status = static_cast<int>(answer.StatusCode());
	if (status == 429 || status == 503) co_return L"limit";
	if (source == 0 && (status == 401 || status == 403)) co_return L"refused";
	answer.EnsureSuccessStatusCode();
	// By hand, because without a charset the letters would be read as Latin-1.
	auto const bytes = co_await answer.Content().ReadAsBufferAsync();
	co_return to_hstring(std::string_view(reinterpret_cast<char const*>(bytes.data()), bytes.Length()));
}

fire_and_forget Prices::Get(size_t source, double latitude, double longitude)
{
	Load load{ latitude, longitude, steady_clock::now(), {}, &Sources[source].is };
	std::wstring const key = m_key;
	auto state = PriceState::Failed;
	try
	{
		wchar_t link[700];
		if (source == 0) swprintf_s(link, L"https://creativecommons.tankerkoenig.de/json/list.php?lat=%.4f&lng=%.4f&rad=%.0f&sort=dist&type=all&apikey=%ls", latitude, longitude, Radius / 1000, hstring(Windows::Foundation::Uri::EscapeComponent(key)).c_str());
		else if (source == 1) swprintf_s(link, L"https://data.economie.gouv.fr/api/explore/v2.1/catalog/datasets/prix-des-carburants-en-france-flux-instantane-v2/records?limit=100"
			L"&select=geom,e10_prix,sp95_prix,sp98_prix,gazole_prix,e85_prix,gplc_prix&where=within_distance(geom%%2Cgeom'POINT(%.4f%%20%.4f)'%%2C%.0fkm)", longitude, latitude, Radius / 1000);
		else swprintf_s(link, L"https://goriva.si/api/v1/search/?position=%.4f%%2C%.4f&radius=%.0f", latitude, longitude, Radius);
		// France gives a hundred at a time, and a large city has more.
		for (int page = 0; page < 4; ++page)
		{
			auto const text = co_await Ask(source, link + (page ? L"&offset=" + std::to_wstring(page * 100) : std::wstring()));
			if (text == L"limit") { state = PriceState::Limited; break; }
			if (text == L"refused" || text == L"offline") { state = text == L"refused" ? PriceState::Refused : PriceState::Offline; break; }
			auto const all = JsonObject::Parse(text);
			if (source == 0 && !all.GetNamedBoolean(L"ok", false))
			{
				// The message names what is wrong, and can hold the key: it is not written down.
				std::wstring const why(all.GetNamedString(L"message", L""));
				if (why.find(L"key") != why.npos || why.find(L"Key") != why.npos) state = PriceState::Refused;
				break;
			}
			state = PriceState::Fine;
			for (auto& s : Read(source, all)) load.stations.push_back(std::move(s));
			if (source != 1 || all.GetNamedArray(L"results").Size() < 100) break;
		}
	}
	catch (hresult_error const& e)
	{
		if (state == PriceState::Fine) state = PriceState::Failed;
		wchar_t line[80];
		swprintf_s(line, L"app: no prices from source %d, 0x%08X", int(source), static_cast<uint32_t>(e.code())); // not the link: it has the key and the place
		crashlog::Write(line);
	}
	if (source == 0 && key != m_key) co_return;
	m_state[source] = state;
	if (state != PriceState::Fine)
	{
		crashlog::Write(state == PriceState::Limited ? L"app: no prices, too many requests" : state == PriceState::Refused ? L"app: no prices, the key was refused" : state == PriceState::Offline ? L"app: no prices, no connection" : L"app: no prices, the answer was no use");
		if (changed) changed();
		co_return;
	}
	wchar_t line[80];
	swprintf_s(line, L"app: prices of %d stations", int(load.stations.size()));
	crashlog::Write(line);
	if (m_loads.size() >= 12) m_loads.erase(m_loads.begin());
	m_loads.push_back(std::move(load));
	Age();
	if (changed) changed();
}

Station const* Prices::At(Spot const& spot) const
{
	// The register's place of a station can be that of its sign or its shop.
	for (auto l = m_loads.rbegin(); l != m_loads.rend(); ++l)
	{
		if (steady_clock::now() - l->at >= Old) continue;
		Station const* best = nullptr;
		double nearest = 120;
		for (auto const& s : l->stations) if (double const away = Meters(spot.Latitude, spot.Longitude, s.latitude, s.longitude); away < nearest) { nearest = away; best = &s; }
		if (best) return best;
	}
	return nullptr;
}

namespace
{
	// The price of the first chosen fuel that it has, or else of the first one.
	std::wstring Short(Station const& s, uint32_t all)
	{
		uint32_t const chosen = all & Priced;
		if (all && !chosen) return {}; // nothing of this
		for (auto const& p : s.prices)
		{
			if (chosen && !(p.fuels & chosen)) continue;
			if (s.open && !*s.open) return L"Closed"; // its prices are on its card
			bool const one = chosen && !(chosen & (chosen - 1)); // which then needs no word
			return (one ? std::wstring() : p.word + L" ") + Euros(p.euros);
		}
		return {};
	}
}

std::wstring Prices::Text(Spot const& spot) const
{
	auto const s = At(spot);
	return s ? Short(*s, ChosenFuels()) : std::wstring();
}

std::vector<Spot> Prices::Notes() const
{
	uint32_t const chosen = ChosenFuels();
	std::vector<Spot> notes;
	for (auto l = m_loads.rbegin(); l != m_loads.rend(); ++l)
		for (auto const& s : l->stations)
		{
			if (steady_clock::now() - l->at >= Old) break;
			if (std::any_of(notes.begin(), notes.end(), [&](Spot const& n) { return std::abs(n.Latitude - s.latitude) < 1e-5 && std::abs(n.Longitude - s.longitude) < 1e-5; })) continue; // a newer one is there
			if (auto const text = Short(s, chosen); !text.empty()) notes.push_back({ hstring(text), L"", s.latitude, s.longitude });
		}
	return notes;
}

// With the tenth of a cent, as on the signs.
std::wstring Euros(double price)
{
	wchar_t text[24];
	swprintf_s(text, L"\u20AC%.3f", price);
	return text;
}
