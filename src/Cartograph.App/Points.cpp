#include "Points.h"
#include <cmath>
#include <cwchar>
#include <cwctype>
#include <vector>

namespace
{
	using Pair = std::optional<std::pair<double, double>>;

	Pair Checked(double latitude, double longitude)
	{
		if (!(std::abs(latitude) <= 85 && std::abs(longitude) <= 180)) return {};
		return std::pair{ latitude, longitude };
	}

	// The number there, and moves behind it; only digits, a sign and a point count.
	bool Number(wchar_t const*& at, double& value)
	{
		wchar_t const* p = at;
		if (*p == L'-' || *p == L'+') ++p;
		if (!std::iswdigit(*p)) return false;
		wchar_t* end;
		value = std::wcstod(at, &end);
		at = end;
		return true;
	}

	Pair FromLink(std::wstring const& link)
	{
		// What marks the place comes before what only says where the map was.
		static constexpr std::pair<std::wstring_view, std::wstring_view> marks[]{ { L"!3d", L"!4d" }, { L"mlat=", L"&mlon=" }, { L"q=", L"," }, { L"query=", L"," }, { L"destination=", L"," }, { L"daddr=", L"," },
			{ L"ll=", L"," }, { L"geo:", L"," }, { L"@", L"," }, { L"cp=", L"~" }, { L"lat=", L"&lon=" } };
		for (auto const& [first, second] : marks)
			for (size_t i = link.find(first); i != link.npos; i = link.find(first, i + 1))
			{
				wchar_t const* at = link.c_str() + i + first.size();
				double latitude, longitude;
				if (!Number(at, latitude) || std::wstring_view(at).substr(0, second.size()) != second) continue;
				at += second.size();
				if (Number(at, longitude)) return Checked(latitude, longitude);
			}
		if (size_t const i = link.find(L"#map="); i != link.npos) // openstreetmap.org/#map=17/51.05/13.74
		{
			wchar_t const* at = link.c_str() + i + 5;
			double zoom, latitude, longitude;
			if (Number(at, zoom) && *at++ == L'/' && Number(at, latitude) && *at++ == L'/' && Number(at, longitude)) return Checked(latitude, longitude);
		}
		return {};
	}
}

Pair ReadCoordinates(std::wstring text)
{
	if (text.find(L':') != text.npos)
	{
		for (auto const& [code, letter] : { std::pair{ L"%2C", L"," }, { L"%2c", L"," }, { L"%20", L"" } })
			for (size_t i; (i = text.find(code)) != text.npos;) text.replace(i, 3, letter);
		return FromLink(text);
	}
	// Two numbers, four with minutes or six with seconds; N, S, E, W and O (Ost) say which half they are for.
	std::vector<double> numbers;
	std::wstring halves;
	bool degrees = false;
	for (wchar_t const* at = text.c_str(); *at;)
	{
		double value;
		wchar_t const c = static_cast<wchar_t>(std::towupper(*at));
		if (Number(at, value)) { numbers.push_back(value); continue; }
		if (std::wcschr(L"NSEWO", c)) halves += c;
		else if (c == L'\u00B0') degrees = true;
		else if (!std::wcschr(L" ,;'\"\u2032\u2033\u2019\u201D", c)) return {};
		++at;
	}
	size_t const each = numbers.size() / 2;
	if (numbers.size() % 2 || each < 1 || each > 3 || (each > 1 && !degrees) || (!halves.empty() && halves.size() != 2)) return {};
	double ends[2];
	for (size_t i = 0; i < 2; ++i)
	{
		double const* const n = &numbers[i * each];
		ends[i] = std::abs(n[0]) + (each > 1 ? n[1] / 60 : 0) + (each > 2 ? n[2] / 3600 : 0);
		if (std::signbit(n[0]) || (!halves.empty() && std::wcschr(L"SW", halves[i]))) ends[i] = -ends[i];
	}
	if (!halves.empty() && std::wcschr(L"EWO", halves[0])) std::swap(ends[0], ends[1]);
	return Checked(ends[0], ends[1]);
}
