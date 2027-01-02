#include "Recent.h"
#include <algorithm>
#include <cmath>
#include <cwchar>
#include <sstream>
#include <string>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Storage.h>

using namespace winrt;
using Cartograph::Maps::Spot;

namespace
{
	constexpr size_t Most = 12;
	auto Settings() { return Windows::Storage::ApplicationData::Current().LocalSettings().Values(); }
}

// A line for each: the place, its name, kind and town, with tabs between them.
Recent::Recent()
{
	std::wistringstream lines(std::wstring(unbox_value_or<hstring>(Settings().TryLookup(L"recent"), L"")));
	for (std::wstring line; std::getline(lines, line);)
	{
		std::wistringstream parts(line);
		std::wstring at, name, kind, town;
		std::getline(parts, at, L'\t');
		std::getline(parts, name, L'\t');
		std::getline(parts, kind, L'\t');
		std::getline(parts, town, L'\t');
		Spot s{ hstring(name), hstring(kind), 0, 0, hstring(town) };
		if (swscanf_s(at.c_str(), L"%lf,%lf", &s.Latitude, &s.Longitude) == 2) m_places.push_back(s);
	}
}

void Recent::Add(Spot const& spot)
{
	if (spot.Name.empty()) return; // a bare point says nothing in a list
	std::erase_if(m_places, [&](Spot const& s) { return s.Name == spot.Name && std::abs(s.Latitude - spot.Latitude) < 3e-6 && std::abs(s.Longitude - spot.Longitude) < 3e-6; }); // the platforms of a stop are places of their own
	m_places.insert(m_places.begin(), spot);
	m_places.front().HasAddresses = false;
	if (m_places.size() > Most) m_places.resize(Most);
	Save();
}

void Recent::Park(double latitude, double longitude)
{
	std::erase_if(m_places, [](Spot const& s) { return s.Name == L"My car"; });
	Add({ L"My car", L"parking", latitude, longitude });
}

void Recent::Clear()
{
	m_places.clear();
	Save();
}

void Recent::Save() const
{
	std::wstring text;
	for (auto const& s : m_places)
	{
		wchar_t at[40];
		swprintf_s(at, L"%.6f,%.6f", s.Latitude, s.Longitude);
		text += at;
		for (auto const& part : { s.Name, s.Kind, s.Town })
		{
			std::wstring word = std::wstring(part).substr(0, 80);
			std::replace_if(word.begin(), word.end(), [](wchar_t c) { return c == L'\t' || c == L'\n'; }, L' ');
			text += L'\t' + word;
		}
		text += L'\n';
	}
	Settings().Insert(L"recent", box_value(text));
}
