#include "Online.h"
#include "CrashLog.h"
#include <algorithm>
#include <cwchar>
#include <vector>
#include <winrt/Windows.ApplicationModel.h>
#include <winrt/Windows.Data.Json.h>
#include <winrt/Windows.Storage.Streams.h>
#include <winrt/Windows.System.UserProfile.h>
#include <winrt/Windows.Web.Http.h>
#include <winrt/Windows.Web.Http.Headers.h>

using namespace winrt;
using namespace Windows::Data::Json;
using Cartograph::Maps::Spot;

namespace
{
	Spot Read(JsonObject const& feature)
	{
		auto const at = feature.GetNamedObject(L"geometry").GetNamedArray(L"coordinates");
		auto const about = feature.GetNamedObject(L"properties");
		auto const word = [&](wchar_t const* name) { return std::wstring(about.GetNamedString(name, L"")); };
		auto const key = word(L"osm_key"), value = word(L"osm_value"), type = word(L"type");

		std::wstring name = word(L"name"), kind = value == L"yes" ? key : value;
		if (type == L"street") kind = L"road";
		else if (name.empty() || type == L"house" && key == L"place") kind = L"road"; // an address
		else if (key == L"boundary") kind = type == L"district" ? L"suburb" : type; // city, county, state or country
		else if (key == L"building") kind.clear();
		if (name.empty()) name = (word(L"street").empty() ? word(L"locality") : word(L"street")) + L" " + word(L"housenumber");

		auto town = word(L"city");
		if (auto const country = word(L"country"); country != name) town += (town.empty() ? L"" : L", ") + country;
		return { hstring(name), hstring(kind), at.GetNumberAt(1), at.GetNumberAt(0), hstring(town) };
	}
}

Windows::Foundation::IAsyncOperation<Windows::Foundation::Collections::IVectorView<Spot>> FindOnlineAsync(std::wstring text, double latitude, double longitude, double zoom)
{
	static Windows::Web::Http::HttpClient client{ nullptr };
	if (!client)
	{
		client = Windows::Web::Http::HttpClient();
		auto const v = Windows::ApplicationModel::Package::Current().Id().Version();
		wchar_t name[120];
		swprintf_s(name, L"Cartograph/%u.%u.%u (+https://github.com/Scharkenberg/Cartograph)", v.Major, v.Minor, v.Build);
		client.DefaultRequestHeaders().UserAgent().TryParseAdd(name);
	}
	// Photon knows these languages, and else gives names as they are in the country.
	auto language = std::wstring(Windows::System::UserProfile::GlobalizationPreferences::Languages().GetAt(0)).substr(0, 2);
	if (language != L"en" && language != L"de" && language != L"fr") language = L"default";
	// The middle of the map only to some ten kilometers: enough to prefer what is near, though not to something famous.
	wchar_t where[100];
	swprintf_s(where, L"&limit=20&lat=%.1f&lon=%.1f&zoom=%d&location_bias_scale=0.6&lang=", latitude, longitude, std::clamp(int(zoom), 1, 10));
	auto const link = L"https://photon.komoot.io/api/?q=" + std::wstring(Windows::Foundation::Uri::EscapeComponent(text)) + where + language;
	auto const answer = co_await client.GetBufferAsync(Windows::Foundation::Uri(link));
	auto const all = JsonObject::Parse(to_hstring(std::string_view(reinterpret_cast<char const*>(answer.data()), answer.Length())));

	std::vector<Spot> found;
	for (auto const& feature : all.GetNamedArray(L"features"))
	{
		auto const s = Read(feature.GetObject());
		// A long street comes once for each of its parts.
		if (std::none_of(found.begin(), found.end(), [&](Spot const& f) { return f.Name == s.Name && f.Kind == s.Kind && f.Town == s.Town; })) found.push_back(s);
	}
	crashlog::Write(L"app: found online: " + std::to_wstring(found.size()));
	co_return single_threaded_vector(std::move(found)).GetView();
}
