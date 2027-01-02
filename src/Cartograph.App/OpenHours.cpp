#include "OpenHours.h"
#include <algorithm>
#include <vector>

namespace
{
	constexpr int Day = 24 * 60, Week = 7 * Day;
	struct Span { int from, to; }; // minutes; past midnight they count on

	struct Reader
	{
		std::wstring_view text;
		size_t at{};

		void Skip() { while (at < text.size() && text[at] == L' ') ++at; }
		bool Take(wchar_t c) { Skip(); if (at >= text.size() || text[at] != c) return false; ++at; return true; }
		bool Take(std::wstring_view word) { Skip(); if (!text.substr(at).starts_with(word)) return false; at += word.size(); return true; }
		int Weekday()
		{
			static constexpr std::wstring_view names[]{ L"Mo", L"Tu", L"We", L"Th", L"Fr", L"Sa", L"Su" };
			for (int i = 0; i < 7; ++i) if (Take(names[i])) return i;
			return -1;
		}
		int Time()
		{
			Skip();
			int part[2]{};
			for (int i = 0; i < 2; ++i)
			{
				size_t const start = at;
				while (at < text.size() && at - start < 2 && text[at] >= L'0' && text[at] <= L'9') part[i] = part[i] * 10 + (text[at++] - L'0');
				if (at == start || (!i && !Take(L':'))) return -1;
			}
			return part[0] <= 48 && part[1] < 60 ? part[0] * 60 + part[1] : -1;
		}
	};
}

std::optional<OpenState> IsOpen(std::wstring_view hours, int day, int minute)
{
	std::vector<Span> week[7];
	Reader r{ hours };
	bool any = false;
	while (r.Skip(), r.at < hours.size())
	{
		bool days[7]{}, named = false, holidays = false;
		for (;;)
		{
			if (r.Take(L"PH") || r.Take(L"SH")) holidays = true;
			else if (int const first = r.Weekday(); first >= 0)
			{
				int const last = r.Take(L'-') ? r.Weekday() : first;
				if (last < 0) return {};
				for (int i = first; ; i = (i + 1) % 7) { days[i] = true; if (i == last) break; }
				named = true;
			}
			else break;
			if (!r.Take(L',')) break;
		}
		r.Take(L':'); // some write "Mo-Fr: 8:00"
		if (!named && !holidays) std::fill(std::begin(days), std::end(days), true);
		std::vector<Span> spans;
		if (r.Take(L"24/7")) spans.push_back({ 0, Day });
		else if (!r.Take(L"off") && !r.Take(L"closed"))
			for (;;)
			{
				int const from = r.Time();
				if (from < 0 || (!r.Take(L'-') && !r.Take(L'\u2013'))) return {};
				int to = r.Time();
				if (to < 0) return {};
				if (to <= from) to += Day;
				spans.push_back({ from, to });
				r.Take(L"open");
				size_t const before = r.at;
				if (!r.Take(L',')) break;
				r.Skip();
				if (r.at < hours.size() && (hours[r.at] < L'0' || hours[r.at] > L'9')) { r.at = before; break; } // the next days follow
			}
		for (int i = 0; i < 7; ++i) if (days[i]) { week[i] = spans; any = true; } // a later rule counts more
		r.Skip();
		if (r.at < hours.size() && !r.Take(L';') && !r.Take(L',')) return {};
	}
	if (!any) return {};
	// Whether each minute from now on is open, over a week: only the ends of the spans matter.
	auto const open = [&](int t) { // minutes from today's midnight
		for (int back = 0; back < 3; ++back) // what began the day before, or two
		{
			int const d = t / Day - back, in = t - d * Day;
			for (auto const& s : week[((day + d) % 7 + 7) % 7]) if (in >= s.from && in < s.to) return true;
		}
		return false;
	};
	bool const now = open(minute);
	int next = -1;
	for (int d = -2; d <= 8; ++d)
		for (auto const& s : week[((day + d) % 7 + 7) % 7])
			for (int const t : { d * Day + s.from, d * Day + s.to })
				if (t > minute && t <= minute + Week && open(t) != now && (next < 0 || t < next)) next = t;
	if (next < 0) return OpenState{ now, -1, 0 };
	return OpenState{ now, next % Day, next / Day };
}
