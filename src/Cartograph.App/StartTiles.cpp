#include "StartTiles.h"
#include "CrashLog.h"
#include "Kinds.h"
#include <algorithm>
#include <winrt/Windows.Data.Xml.Dom.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Globalization.DateTimeFormatting.h>
#include <winrt/Windows.Storage.h>
#include <winrt/Windows.UI.Notifications.h>

using namespace winrt;
using namespace Windows::UI::Notifications;
using Cartograph::Maps::Departure;
using Windows::Foundation::DateTime;

namespace
{
	auto Settings() { return Windows::Storage::ApplicationData::Current().LocalSettings().Values(); }

	std::wstring Line(std::wstring_view text, wchar_t const* style)
	{
		std::wstring line = std::wstring(L"<text hint-style=\"") + style + L"\">";
		for (wchar_t const c : text)
			if (c == L'&') line += L"&amp;";
			else if (c == L'<') line += L"&lt;";
			else line += c;
		return line + L"</text>";
	}

	Windows::Data::Xml::Dom::XmlDocument Page(std::wstring const& lines)
	{
		Windows::Data::Xml::Dom::XmlDocument page;
		page.LoadXml(L"<tile><visual branding=\"name\"><binding template=\"TileMedium\">" + lines + L"</binding><binding template=\"TileWide\">" + lines + L"</binding></visual></tile>");
		return page;
	}

	void Refused(hresult_error const& e)
	{
		wchar_t line[40];
		swprintf_s(line, L"tile: refused, 0x%08X", static_cast<uint32_t>(e.code()));
		crashlog::Write(line);
	}

	void Empty(TileUpdater const& tile)
	{
		for (auto const& page : tile.GetScheduledTileNotifications()) tile.RemoveFromSchedule(page);
		tile.Clear();
	}

	// A page every five minutes, later where nothing has left, sooner where all it tells has. Gives their number.
	int Schedule(TileUpdater const& tile, std::wstring const& title, std::vector<Departure> const& all)
	{
		auto const clock = Windows::Globalization::DateTimeFormatting::DateTimeFormatter::ShortTime();
		DateTime const now = winrt::clock::now();
		int pages = 0;
		for (DateTime at = now; at < now + std::chrono::hours(24); ++pages)
		{
			auto const first = std::find_if(all.begin(), all.end(), [&](Departure const& d) { return d.Planned >= at; });
			if (first == all.end()) break;
			auto const last = first + std::min<std::ptrdiff_t>(4, all.end() - first);
			std::wstring lines = title.empty() ? L"" : Line(title, L"caption");
			for (auto d = first; d != last; ++d)
			{
				auto const platform = PlatformText(d->By, d->Platform);
				lines += Line(clock.Format(d->Planned) + L" " + d->Line + L" " + d->Toward + (platform.empty() ? L"" : L", ") + platform, title.empty() ? L"caption" : L"captionSubtle");
			}
			DateTime const ends = (last - 1)->Planned + std::chrono::minutes(1);
			if (at == now)
			{
				TileNotification const page(Page(lines));
				page.ExpirationTime(ends);
				tile.Update(page);
			}
			else
			{
				ScheduledTileNotification const page(Page(lines), at);
				page.ExpirationTime(ends);
				tile.AddToSchedule(page);
			}
			at = std::min<DateTime>(ends, std::max<DateTime>(at + std::chrono::minutes(5), first->Planned + std::chrono::minutes(1)));
		}
		return pages;
	}
}

bool TilesAreOld()
{
	return winrt::clock::now() - unbox_value_or<DateTime>(Settings().TryLookup(L"tiled"), DateTime{}) > std::chrono::hours(2);
}

fire_and_forget UpdateTiles(Cartograph::Maps::MapView map, std::vector<StopTile> stops, std::wstring car)
{
	static int runs;
	int const mine = ++runs;
	apartment_context const ui; // the map belongs there, also when it is let go
	co_await resume_after(std::chrono::seconds(4)); // the map comes first, and several changes are one
	co_await ui;
	bool told = false;
	for (auto const& [stop, id] : stops)
	{
		if (mine != runs) co_return;
		if (id.empty() && told) continue;
		auto const asked = map.GetTimetableAsync(stop, winrt::clock::now(), 2000);
		co_await resume_background();
		std::vector<Departure> all;
		try { for (auto const& d : co_await asked) all.push_back(d); }
		catch (hresult_error const&) {} // already in the log
		try
		{
			auto const tile = id.empty() ? TileUpdateManager::CreateTileUpdaterForApplication() : TileUpdateManager::CreateTileUpdaterForSecondaryTile(id);
			Empty(tile);
			int const pages = Schedule(tile, id.empty() ? std::wstring(stop.Name) : L"", all);
			told |= id.empty() && pages;
			crashlog::Write((id.empty() ? L"tile: the app's, pages " : L"tile: a stop's, pages ") + std::to_wstring(pages) + L", departures " + std::to_wstring(all.size()) + L", setting " + std::to_wstring(int(tile.Setting())));
		}
		catch (hresult_error const& e) { Refused(e); }
		co_await ui;
	}
	if (mine != runs) co_return;
	if (told) { Settings().Insert(L"tiled", box_value(winrt::clock::now())); co_return; }
	Settings().Remove(L"tiled");
	try
	{
		auto const tile = TileUpdateManager::CreateTileUpdaterForApplication();
		Empty(tile);
		if (!car.empty())
		{
			auto const line = car.find(L'\n'); // near what, and since when
			tile.Update(TileNotification(Page(Line(L"My car", L"caption") + Line(car.substr(0, line), L"captionSubtle") + Line(car.substr(line + 1), L"captionSubtle"))));
		}
		crashlog::Write((car.empty() ? L"tile: nothing to tell, setting " : L"tile: the car, setting ") + std::to_wstring(int(tile.Setting())));
	}
	catch (hresult_error const& e) { Refused(e); }
}
