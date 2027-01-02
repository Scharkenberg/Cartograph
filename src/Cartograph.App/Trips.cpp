// Public transport around the map: what leaves a stop, on its card, and connections in the place of the route's ways.
#include "Chrome.h"
#include "Kinds.h"
#include "Reminders.h"
#include "Signs.h"
#include <algorithm>
#include <array>
#include <cwctype>
#include <functional>
#include <limits>
#include <tuple>
#include <winrt/Windows.Globalization.DateTimeFormatting.h>
#include <winrt/Windows.Globalization.h>
#include <winrt/Windows.Storage.h>
#include <winrt/Windows.UI.h>
#include <winrt/Windows.UI.Text.h>
#include <winrt/Windows.UI.Xaml.Automation.h>

using namespace winrt;
using namespace Windows::UI::Xaml;
using namespace Windows::UI::Xaml::Controls;
using namespace Windows::UI::Xaml::Media;
using namespace Cartograph::Maps;
using Windows::Foundation::DateTime;
using Windows::UI::Color;

namespace
{
	// Small text, so they are darker on light and lighter on dark. All texts share them, so a new look needs no new list.
	SolidColorBrush const& TimeBrush(bool late)
	{
		static auto const& brushes = *new std::array<SolidColorBrush, 2>; // never freed, as XAML is gone before statics are
		return brushes[late];
	}

	// As on the map (Renderer.cpp).
	Color LineColor(Vehicle by)
	{
		static constexpr Color colors[]{ { 255, 120, 128, 136 }, { 255, 208, 52, 44 }, { 255, 46, 139, 61 }, { 255, 47, 111, 222 }, { 255, 224, 112, 26 }, { 255, 142, 79, 194 }, { 255, 21, 147, 181 }, { 255, 109, 117, 128 } };
		return colors[std::min(size_t(by), std::size(colors) - 1)];
	}

	wchar_t const* Word(Vehicle by)
	{
		static constexpr wchar_t const* words[]{ L"Walk", L"Train", L"S-Bahn", L"Subway", L"Tram", L"Bus", L"Ferry", L"Cable car" };
		return words[std::min(size_t(by), std::size(words) - 1)];
	}

	TextBlock Words(std::wstring const& text, double size, bool strong = false, double opacity = 1)
	{
		TextBlock block;
		block.Text(text);
		block.FontSize(size);
		if (strong) block.FontWeight(Windows::UI::Text::FontWeights::SemiBold());
		block.Opacity(opacity);
		block.VerticalAlignment(VerticalAlignment::Center);
		block.TextTrimming(TextTrimming::CharacterEllipsis);
		return block;
	}

	TextBlock Icon(wchar_t const* sign, double size)
	{
		auto const block = Words(sign, size);
		block.FontFamily(FontFamily(L"Segoe MDL2 Assets"));
		return block;
	}

	Border Badge(Vehicle by, hstring const& line)
	{
		auto const text = Words(line.empty() ? Word(by) : std::wstring(line), 13, true);
		text.Foreground(SolidColorBrush(Windows::UI::Colors::White()));
		text.HorizontalAlignment(HorizontalAlignment::Center);
		Border badge;
		badge.Background(SolidColorBrush(LineColor(by)));
		badge.Padding({ 6, 1, 6, 2 });
		badge.MinWidth(30);
		badge.HorizontalAlignment(HorizontalAlignment::Left);
		badge.VerticalAlignment(VerticalAlignment::Center);
		badge.Child(text);
		Automation::AutomationProperties::SetName(badge, std::wstring(Word(by)) + L" " + std::wstring(line));
		return badge;
	}

	TextBlock Notice(std::wstring const& text)
	{
		auto const block = Words(text, 14, false, 0.7);
		block.Margin({ 14, 8, 14, 8 });
		return block;
	}

	int MinutesBetween(DateTime from, DateTime to) { return static_cast<int>(std::chrono::floor<std::chrono::minutes>(to - from).count()); }

	bool IsSameDay(DateTime a, DateTime b)
	{
		Windows::Globalization::DateTimeFormatting::DateTimeFormatter const day(L"shortdate");
		return day.Format(a) == day.Format(b);
	}

	// "14:30", and the day when it is another one.
	std::wstring ClockAndDay(DateTime time, DateTime today)
	{
		return Clock(time) + (IsSameDay(time, today) ? L"" : L", " + std::wstring(Windows::Globalization::DateTimeFormatting::DateTimeFormatter(L"dayofweek.abbreviated day month.abbreviated").Format(time)));
	}

	DateTime Picked(CalendarDatePicker const& day, TimePicker const& clock)
	{
		auto const date = day.Date();
		auto const time = std::chrono::duration_cast<std::chrono::minutes>(clock.Time()).count();
		Windows::Globalization::Calendar calendar;
		calendar.ChangeClock(L"24HourClock");
		calendar.SetDateTime(date ? date.Value() : winrt::clock::now());
		calendar.Hour(static_cast<int32_t>(time / 60));
		calendar.Minute(static_cast<int32_t>(time % 60));
		calendar.Second(0);
		calendar.Nanosecond(0);
		return calendar.GetDateTime();
	}

	void SetPickers(CalendarDatePicker const& day, TimePicker const& clock, DateTime time)
	{
		Windows::Globalization::Calendar calendar;
		calendar.ChangeClock(L"24HourClock");
		calendar.SetDateTime(time);
		clock.Time(std::chrono::hours(calendar.Hour()) + std::chrono::minutes(calendar.Minute()));
		day.Date(time);
	}

	// The planned time, and how late it is when that is known; on time it is green.
	StackPanel Timed(DateTime planned, DateTime time, bool live, double size, bool strong = false)
	{
		StackPanel both;
		both.Orientation(Orientation::Horizontal);
		both.VerticalAlignment(VerticalAlignment::Center);
		auto const clock = Words(Clock(planned), size, strong);
		both.Children().Append(clock);
		if (!live) return both;
		int const late = MinutesBetween(planned, time);
		if (!late) { clock.Foreground(TimeBrush(false)); return both; }
		auto const more = Words((late < 0 ? L"\u2212" : L"+") + std::to_wstring(std::abs(late)), size);
		more.Foreground(TimeBrush(late > 0));
		more.Margin({ 4, 0, 0, 0 });
		both.Children().Append(more);
		return both;
	}

	void AddColumns(Grid const& grid, std::initializer_list<double> widths) // 0: the rest; less: as wide as needed
	{
		for (double const w : widths)
		{
			ColumnDefinition column;
			column.Width(w > 0 ? GridLengthHelper::FromPixels(w) : w < 0 ? GridLengthHelper::Auto() : GridLengthHelper::FromValueAndType(1, GridUnitType::Star));
			grid.ColumnDefinitions().Append(column);
		}
	}

	void Put(Grid const& grid, FrameworkElement const& what, int column)
	{
		Grid::SetColumn(what, column);
		grid.Children().Append(what);
	}

	// A stop on the line of its ride, or a part of it between two. The line goes on above and below.
	Grid LinePart(Color color, bool above, bool below, bool dot, double least)
	{
		Grid cell;
		cell.MinHeight(least);
		for (int i = 0; i < 2; ++i) cell.RowDefinitions().Append(RowDefinition());
		auto const half = [&](int where) {
			Shapes::Rectangle line;
			line.Width(4);
			line.Fill(SolidColorBrush(color));
			line.HorizontalAlignment(HorizontalAlignment::Center);
			Grid::SetRow(line, where);
			cell.Children().Append(line);
		};
		if (above) half(0);
		if (below) half(1);
		if (dot)
		{
			Shapes::Ellipse circle;
			bool const end = above != below;
			circle.Width(end ? 14 : 8);
			circle.Height(end ? 14 : 8);
			circle.Fill(SolidColorBrush(Windows::UI::Colors::White()));
			circle.Stroke(SolidColorBrush(color));
			circle.StrokeThickness(end ? 3.5 : 2);
			circle.HorizontalAlignment(HorizontalAlignment::Center);
			circle.VerticalAlignment(VerticalAlignment::Center);
			Grid::SetRowSpan(circle, 2);
			cell.Children().Append(circle);
		}
		return cell;
	}

	// "Dresden " of "Dresden Altmarkt"; empty when the stop is in no city.
	std::wstring CityOf(ConnectionStop const& stop)
	{
		return stop.ShortName.size() < stop.Name.size() ? std::wstring(stop.Name.c_str(), stop.Name.size() - stop.ShortName.size()) : std::wstring();
	}

	// The city of all stops, or nothing where the connection leaves it: then every stop needs its city's name.
	std::wstring SharedCity(Connection const& trip)
	{
		std::wstring city;
		bool first = true;
		for (auto const& leg : trip.Legs()) if (leg.By != Vehicle::Walk) for (auto const& stop : { leg.From, leg.To })
		{
			if (first) city = CityOf(stop);
			else if (CityOf(stop) != city) city.clear();
			first = false;
		}
		return city;
	}

	// The same text without the city that it begins with.
	std::wstring Without(std::wstring const& city, hstring const& name)
	{
		std::wstring text(name);
		if (!city.empty() && text.size() > city.size() && text.starts_with(city)) text.erase(0, city.size());
		return text;
	}

	// A place from the map is rounded a little.
	bool IsSamePlace(Spot const& a, Spot const& b) { return a.Name == b.Name && std::abs(a.Latitude - b.Latitude) < 2e-5 && std::abs(a.Longitude - b.Longitude) < 3e-5; }

	// Every stop of a ride: time, line, name, platform. A tap leads the map to that platform. The city is the one that goes without saying.
	Button StopRow(Style const& style, std::function<void(ConnectionStop const&)> const& tapped, ConnectionStop const& stop, std::wstring const& city, bool leaves, bool live, Vehicle by, bool above, bool below)
	{
		auto const color = LineColor(by);
		bool const end = above != below;
		Grid row;
		AddColumns(row, { 84, 20, 0, -1 });
		Put(row, leaves ? Timed(stop.PlannedDeparture, stop.Leaves, live, 13, end) : Timed(stop.PlannedArrival, stop.Arrives, live, 13, end), 0);
		Put(row, LinePart(color, above, below, true, end ? 36 : 28), 1);
		auto const name = Words(CityOf(stop) == city ? std::wstring(city.empty() ? stop.Name : stop.ShortName) : std::wstring(stop.Name), end ? 14 : 13, end);
		name.Margin({ 12, 0, 8, 0 });
		name.TextWrapping(TextWrapping::Wrap);
		name.MaxLines(2);
		Put(row, name, 2);
		auto const platform = PlatformText(by, stop.Platform);
		if (!platform.empty() && end)
		{
			auto const text = Words(platform, 13);
			if (stop.IsMoved) text.Foreground(TimeBrush(true));
			Put(row, text, 3);
		}
		Button button;
		button.Style(style);
		button.Height(std::numeric_limits<double>::quiet_NaN()); // a long name takes two lines
		button.Content(row);
		Automation::AutomationProperties::SetName(button, Clock(leaves ? stop.Leaves : stop.Arrives) + L", " + std::wstring(stop.Name) + (platform.empty() ? L"" : L", " + platform));
		button.Click([tapped, stop](auto&&, auto&&) { tapped(stop); });
		return button;
	}

	bool IsSame(Connection const& a, Connection const& b)
	{
		auto const one = a.Legs(), other = b.Legs();
		if (one.Size() != other.Size()) return false;
		for (uint32_t i = 0; i < one.Size(); ++i)
		{
			auto const x = one.GetAt(i), y = other.GetAt(i);
			if (x.By != y.By || x.Line != y.Line || (x.By != Vehicle::Walk && x.From.PlannedDeparture != y.From.PlannedDeparture)) return false; // the delay changes
		}
		return true;
	}

	Visibility Shown(bool yes) { return yes ? Visibility::Visible : Visibility::Collapsed; }
}

void Chrome::ColorTimes(bool dark)
{
	TimeBrush(false).Color(dark ? Color{ 255, 79, 196, 130 } : Color{ 255, 20, 115, 62 });
	TimeBrush(true).Color(dark ? Color{ 255, 255, 122, 110 } : Color{ 255, 190, 44, 34 });
}

void Chrome::StartTrips()
{
	auto const settings = Windows::Storage::ApplicationData::Current().LocalSettings().Values();
	m_transit = unbox_value_or<int32_t>(settings.TryLookup(L"mode"), 0) == 3;
	auto const live = Find<ToggleSwitch>(L"LiveTransit");
	live.IsOn(unbox_value_or<bool>(settings.TryLookup(L"liveTransit"), true));
	m_map.UsesLiveTransport(live.IsOn());
	live.Toggled([this, live = make_weak(live)](auto&&, auto&&) {
		bool const on = live.get().IsOn();
		Windows::Storage::ApplicationData::Current().LocalSettings().Values().Insert(L"liveTransit", box_value(on));
		m_map.UsesLiveTransport(on);
		if (m_spot && m_bar == Bar::Spot) BeginDepartures();
	});
	Find<Primitives::ToggleButton>(L"ByTransit").Click([this](auto&&, auto&&) {
		SetTransit(true);
		Windows::Storage::ApplicationData::Current().LocalSettings().Values().Insert(L"mode", box_value(3));
		FindRoute();
	});

	m_departing.Interval(std::chrono::seconds(30));
	m_departing.Tick([this](auto&&, auto&&) {
		if (m_bar != Bar::Spot || !m_spot) { m_departing.Stop(); return; }
		if (!Window::Current().Visible()) return;
		if (++m_departTicks % 2) ListDepartures(); // the minutes go by
		else FindDepartures();
	});

	Find<Button>(L"TripWhen").Click([this](auto&&, auto&&) {
		auto const panel = Find(L"TripPanel");
		bool const open = panel.Visibility() == Visibility::Collapsed;
		panel.Visibility(Shown(open));
		if (open) WriteTripTime();
	});
	for (auto const& [name, arrive] : { std::pair{ L"TripLeave", false }, { L"TripArrive", true } })
		Find<Primitives::ToggleButton>(name).Click([this, arrive = arrive](auto&&, auto&&) { SetTripTime(m_tripTime.value_or(winrt::clock::now()), arrive); });
	Find<Button>(L"TripNow").Click([this](auto&&, auto&&) {
		Find(L"TripPanel").Visibility(Visibility::Collapsed);
		SetTripTime({}, false);
	});
	Find<Button>(L"DepartWhen").Click([this](auto&&, auto&&) {
		auto const panel = Find(L"DepartPanel");
		bool const open = panel.Visibility() == Visibility::Collapsed;
		panel.Visibility(Shown(open));
		if (open) WriteDepartTime();
	});
	Find<Button>(L"DepartNow").Click([this](auto&&, auto&&) {
		Find(L"DepartPanel").Visibility(Visibility::Collapsed);
		SetDepartTime({});
	});
	auto const taken = [this] {
		if (m_settingTrip) return;
		if (auto const time = Picked(Find<CalendarDatePicker>(L"TripDay"), Find<TimePicker>(L"TripClock")); m_tripTime != time) SetTripTime(time, m_tripArrive);
	};
	auto const chosen = [this] {
		if (m_settingTrip) return;
		if (auto const time = Picked(Find<CalendarDatePicker>(L"DepartDay"), Find<TimePicker>(L"DepartClock")); m_departTime != time) SetDepartTime(time);
	};
	Find<TimePicker>(L"TripClock").TimeChanged([taken](auto&&, auto&&) { taken(); });
	Find<CalendarDatePicker>(L"TripDay").DateChanged([taken](auto&&, auto&&) { taken(); });
	Find<TimePicker>(L"DepartClock").TimeChanged([chosen](auto&&, auto&&) { chosen(); });
	Find<CalendarDatePicker>(L"DepartDay").DateChanged([chosen](auto&&, auto&&) { chosen(); });
}

void Chrome::SetTransit(bool on)
{
	m_transit = on;
	m_map.CancelRoutes(); // those of the other kind
	if (on) return;
	m_trips.clear();
	DrawTrip();
}

// The ride of a departure, or the chosen connection; whichever belongs to what is open.
void Chrome::DrawTrip()
{
	if (m_ride && m_bar == Bar::Spot) m_map.ShowConnection(m_ride);
	else if (m_transit && m_trip < m_trips.size()) m_map.ShowConnection(m_trips[m_trip]);
	else m_map.ShowConnection(nullptr);
}

// ---- at a stop ----

void Chrome::BeginDepartures()
{
	++m_departs;
	m_departing.Stop();
	m_departures.clear();
	m_lines.clear();
	m_ride = nullptr;
	m_rideOf.clear();
	m_allDepartures = m_departuresKnown = false;
	// They stay when one goes from one to another.
	if (!m_spot || std::none_of(m_platforms.begin(), m_platforms.end(), [&](StopPlatform const& p) { return IsSamePlace(p.Place, *m_spot); })) { m_platforms.clear(); m_platformsOpen = false; m_departTime.reset(); Find(L"DepartPanel").Visibility(Visibility::Collapsed); }
	ListDepartures();
	DrawTrip();
	bool const isStop = m_spot && MapView::CategoryOf(m_spot->Kind) == Cartograph::Maps::Highlight::Stops;
	Find(L"DepartTime").Visibility(Shown(isStop));
	if (!isStop) return;
	WriteDepartTime();
	FindPlatforms();
	FindLines();
	FindDepartures();
	m_departTicks = 0;
	m_departing.Start();
}

fire_and_forget Chrome::FindDepartures()
{
	int const mine = ++m_departs;
	auto const spot = *m_spot;
	std::vector<Departure> found;
	try { for (auto const& d : co_await m_map.GetDeparturesAsync(spot, m_departTime.value_or(winrt::clock::now()), m_allDepartures ? 40 : 12)) found.push_back(d); }
	catch (hresult_error const&) {} // already in the log
	if (mine != m_departs || !m_spot || *m_spot != spot) co_return;
	m_departuresKnown = true;
	if (found.empty()) // what was there stays until it has left
	{
		ListDepartures();
		co_return;
	}
	bool const first = m_departures.empty();
	m_departures = std::move(found);
	ListDepartures();
	if (!first || m_bar != Bar::Spot) co_return; // the panel has grown over the map
	auto const v = Now();
	bool const moved = std::abs(v.zoom - m_goal.zoom) > 0.01 || std::abs(v.latitude - m_goal.latitude) > 1e-5 || std::abs(v.longitude - m_goal.longitude) > 1e-5; // by the user
	Uncover(spot);
	if (!moved) ShowPlatforms();
}

fire_and_forget Chrome::FindPlatforms()
{
	auto const spot = *m_spot;
	if (m_platforms.empty())
	{
		std::vector<StopPlatform> found;
		try { for (auto const& p : co_await m_map.GetPlatformsAsync(spot)) found.push_back(p); }
		catch (hresult_error const&) {} // already in the log
		if (found.empty() || !m_spot || *m_spot != spot) co_return;
		m_platforms = std::move(found);
		ListDepartures();
	}
	ShowPlatforms();
}

fire_and_forget Chrome::FindLines()
{
	auto const spot = *m_spot;
	std::vector<StopLine> found;
	try { for (auto const& l : co_await m_map.GetLinesAsync(spot)) found.push_back(l); }
	catch (hresult_error const&) {} // already in the log
	if (found.empty() || !m_spot || *m_spot != spot) co_return;
	m_lines = std::move(found);
	ListDepartures();
}

// All that leaves there and everywhere it goes, below what leaves next.
void Chrome::ListLines(StackPanel const& list)
{
	if (m_lines.empty()) return;
	auto const caption = Words(L"Lines", 13, false, 0.7);
	caption.Margin({ 14, 10, 14, 4 });
	list.Children().Append(caption);
	for (auto const& l : m_lines)
	{
		Grid row;
		AddColumns(row, { 58, 0 });
		row.Padding({ 0, 4, 14, 4 });
		auto const badge = Badge(l.By, l.Name);
		badge.Margin({ 14, 0, 0, 0 });
		badge.VerticalAlignment(VerticalAlignment::Top);
		auto const goals = Words(std::wstring(l.Goals), 13);
		goals.TextWrapping(TextWrapping::WrapWholeWords);
		goals.TextTrimming(TextTrimming::None);
		Put(row, badge, 0);
		Put(row, goals, 1);
		list.Children().Append(row);
	}
	list.Children().Append(Words(L"", 6));
}

void Chrome::ShowPlatforms()
{
	if (m_platforms.size() < 2 || !m_spot || m_spot->Name != m_platforms[0].Place.Name || m_bar != Bar::Spot) return;
	m_map.ShowPlatforms(m_spot->Latitude, m_spot->Longitude);
	// Where each of them is matters more than where the map was.
	m_sheet.UpdateLayout();
	if (Soon().zoom >= 16 && std::all_of(m_platforms.begin(), m_platforms.end(), [this](StopPlatform const& p) { return InSight(p.Place, true); })) return;
	double south = 90, west = 180, north = -90, east = -180;
	for (auto const& p : m_platforms)
	{
		south = std::min(south, p.Place.Latitude);
		north = std::max(north, p.Place.Latitude);
		west = std::min(west, p.Place.Longitude);
		east = std::max(east, p.Place.Longitude);
	}
	Show(south, west, north, east, 18);
}

// The whole stop, and each platform by its number, or by where it goes when it has none.
void Chrome::ListPlatforms(StackPanel const& list)
{
	if (m_platforms.size() < 2) return;
	auto const& whole = m_platforms[0].Place;
	auto const detail = [&](StopPlatform const& p) { return std::wstring(p.Place.Name).substr(std::min<size_t>(p.Place.Name.size(), whole.Name.size() + 2)); }; // behind the name of the stop
	auto const own = std::find_if(m_platforms.begin() + 1, m_platforms.end(), [this](StopPlatform const& p) { return IsSamePlace(p.Place, *m_spot); });
	if (m_platforms.size() > 10 && !m_platformsOpen) // a large station
	{
		Grid line;
		AddColumns(line, { 0, -1 });
		Put(line, Words(own == m_platforms.end() ? L"All platforms" : detail(*own), 14), 0);
		Put(line, Icon(L"\uE70D", 12), 1);
		Button open;
		open.Style(StyleOf(m_root, L"Row"));
		open.Height(40);
		open.Content(line);
		open.Click([this](auto&&, auto&&) { m_platformsOpen = true; ListDepartures(); });
		list.Children().Append(open);
		return;
	}
	auto const chip = [&](std::wstring const& text, size_t index, double margin) {
		auto const words = Words(text, 14, true);
		words.Margin({ margin, 0, margin, 0 });
		Primitives::ToggleButton one;
		one.Style(StyleOf(m_root, L"Filter"));
		one.Height(40);
		one.Content(words);
		one.IsChecked(index ? own != m_platforms.end() && own - m_platforms.begin() == ptrdiff_t(index) : own == m_platforms.end());
		Automation::AutomationProperties::SetName(one, index ? std::wstring(m_platforms[index].Place.Name) : L"All platforms");
		one.Click([this, index, place = m_platforms[index].Place](auto&&, auto&&) {
			Select(place, false); // the whole stop shows all of its platforms by itself
			m_sheet.UpdateLayout();
			if (index && (!InSight(place, true) || Soon().zoom < 16)) Show(place.Latitude, place.Longitude, place.Latitude, place.Longitude, 17.5);
		});
		return one;
	};
	VariableSizedWrapGrid numbers{ nullptr };
	std::wstring word;
	for (size_t i = 1; i < m_platforms.size(); ++i)
	{
		auto const& p = m_platforms[i];
		if (p.Code.empty()) continue;
		auto const text = PlatformText(p.By, p.Code);
		if (auto const kind = text.substr(0, text.find(L' ')); kind != word)
		{
			bool const first = word.empty();
			word = kind;
			auto const caption = Words(word, 13, false, 0.7);
			caption.VerticalAlignment(VerticalAlignment::Top);
			caption.Margin({ 14, 11, 0, 0 });
			numbers = VariableSizedWrapGrid();
			numbers.Orientation(Orientation::Horizontal);
			numbers.ItemWidth(42);
			numbers.ItemHeight(40);
			numbers.Margin({ 0, 0, 14, 0 });
			Grid line;
			AddColumns(line, { 78, 0 });
			Put(line, caption, 0);
			Put(line, numbers, 1);
			list.Children().Append(line);
			if (first) numbers.Children().Append(chip(L"All", 0, 0));
		}
		numbers.Children().Append(chip(std::wstring(p.Code), i, 0));
	}
	for (size_t i = word.empty() ? 0 : 1; i < m_platforms.size(); ++i)
	{
		auto const& p = m_platforms[i];
		if (!p.Code.empty()) continue;
		auto text = i ? detail(p) : L"All";
		if (text.empty()) text = L"Arrivals"; // nothing leaves there
		text[0] = static_cast<wchar_t>(std::towupper(text[0]));
		// Without a number it is told by its place on the map and its direction.
		auto const sign = Icon(L"\uE707", 16);
		sign.Opacity(0.7);
		auto const words = Words(text, 14);
		words.Margin({ 14, 0, 0, 0 });
		StackPanel both;
		both.Orientation(Orientation::Horizontal);
		both.Margin({ 14, 0, 14, 0 });
		both.Children().Append(sign);
		both.Children().Append(words);
		auto const one = chip(text, i, 0);
		one.Content(both);
		one.HorizontalAlignment(HorizontalAlignment::Left);
		list.Children().Append(one);
	}
}

// A stop of a ride, up close: on which side of the road it is, and where to change.
void Chrome::ShowHalt(ConnectionStop const& stop)
{
	m_sheet.UpdateLayout();
	Show(stop.Latitude, stop.Longitude, stop.Latitude, stop.Longitude, 17.5);
}

void Chrome::ListDepartures()
{
	auto const list = Find<StackPanel>(L"SpotDepartures");
	list.Children().Clear();
	auto const now = winrt::clock::now(), from = m_departTime.value_or(now);
	if (!m_departTime) std::erase_if(m_departures, [&](Departure const& d) { return d.Time < now - std::chrono::minutes(1); });
	if (!m_spot) return;
	ListPlatforms(list);
	if (m_departures.empty())
	{
		if (!m_departuresKnown) return;
		list.Children().Append(Notice(L"No departures"));
		ListLines(list);
		return;
	}
	// "Dresden Prohlis" is just "Prohlis" in Dresden.
	std::wstring const town(!m_details.Town.empty() ? m_details.Town : !m_spot->Town.empty() ? m_spot->Town : m_map.PinAddress().Town);
	auto const local = [&](hstring const& name) {
		std::wstring text(name);
		if (town.empty() || text.size() < town.size() + 2 || !text.starts_with(town) || (text[town.size()] != L' ' && text[town.size()] != L',')) return text;
		text.erase(0, text.find_first_not_of(L" ,", town.size()));
		return text.empty() || text.front() == L'(' ? std::wstring(name) : text;
	};
	auto day = from; // of what is listed
	size_t const most = m_allDepartures ? m_departures.size() : 5;
	for (size_t i = 0; i < m_departures.size() && i < most; ++i)
	{
		auto const d = m_departures[i];
		bool const open = m_rideOf == d.Id;
		StackPanel where, when;
		where.VerticalAlignment(VerticalAlignment::Center);
		where.Margin({ 0, 0, 8, 0 });
		auto const goal = Words(local(d.Toward), 14, open);
		goal.TextWrapping(TextWrapping::Wrap);
		goal.MaxLines(2);
		where.Children().Append(goal);
		if (!d.Platform.empty())
		{
			auto const text = Words(PlatformText(d.By, d.Platform), 13);
			if (d.IsMoved) text.Foreground(TimeBrush(true));
			where.Children().Append(text);
		}
		when.VerticalAlignment(VerticalAlignment::Center);
		int const minutes = std::max(0, MinutesBetween(now, d.Time));
		bool const soon = !m_departTime && minutes < 60; // tells how long it takes
		if (!soon && !IsSameDay(d.Planned, day))
		{
			// What goes on another day must not look like the next ride.
			if (!i) list.Children().Append(Notice(IsSameDay(from, now) ? L"No more departures today" : L"No more departures that day"));
			auto const caption = Words(IsSameDay(d.Planned, now + std::chrono::hours(24)) ? L"Tomorrow" : std::wstring(Windows::Globalization::DateTimeFormatting::DateTimeFormatter(L"dayofweek.full day month.full").Format(d.Planned)), 14, true);
			caption.Margin({ 14, i ? 10.0 : 0.0, 14, 4 });
			list.Children().Append(caption);
			day = d.Planned;
		}
		if (d.IsCancelled)
		{
			auto const text = Words(L"Cancelled", 13);
			text.Foreground(TimeBrush(true));
			text.HorizontalAlignment(HorizontalAlignment::Right);
			when.Children().Append(text);
			where.Opacity(0.5);
		}
		else if (soon)
		{
			auto const text = Words(minutes ? std::to_wstring(minutes) + L" min" : L"Now", 14, true);
			text.HorizontalAlignment(HorizontalAlignment::Right);
			when.Children().Append(text);
		}
		auto const clock = Timed(d.Planned, d.Time, d.IsLive && !d.IsCancelled, soon || d.IsCancelled ? 12 : 14);
		clock.HorizontalAlignment(HorizontalAlignment::Right);
		if (d.IsLive && !d.IsCancelled) // colors are hard to tell in the sun
		{
			auto const live = Icon(L"\uE701", 10);
			live.Margin({ 0, 0, 4, 0 });
			ToolTipService::SetToolTip(live, box_value(L"Live"));
			clock.Children().InsertAt(0, live);
		}
		when.Children().Append(clock);
		Grid line;
		AddColumns(line, { -1, 0, -1 });
		line.ColumnDefinitions().GetAt(0).MinWidth(44);
		auto const badge = Badge(d.By, d.Line);
		badge.MaxWidth(88); // "FlixBus 1254"
		badge.Margin({ 0, 0, 5, 0 });
		Put(line, badge, 0);
		Put(line, where, 1);
		Put(line, when, 2);
		Button row;
		row.Style(StyleOf(m_root, L"Row"));
		row.Height(std::numeric_limits<double>::quiet_NaN());
		row.MinHeight(42);
		row.Content(line);
		Automation::AutomationProperties::SetName(row, std::wstring(Word(d.By)) + L" " + std::wstring(d.Line) + L", " + std::wstring(d.Toward) + L", " + Clock(d.Time) + (d.Platform.empty() ? L"" : L", " + PlatformText(d.By, d.Platform)) + (d.IsCancelled ? L", cancelled" : d.IsLive ? L", live" : L""));
		row.Click([this, d](auto&&, auto&&) { ShowRide(d); });
		list.Children().Append(row);
		if (!open || !m_ride) continue;
		auto const leg = m_ride.Legs().GetAt(0);
		auto const style = StyleOf(m_root, L"Row");
		auto const show = [this](ConnectionStop const& stop) { ShowHalt(stop); };
		auto const city = CityOf(leg.From);
		list.Children().Append(StopRow(style, show, leg.From, city, true, leg.IsLive, leg.By, false, true));
		for (auto const& stop : m_ride.StopsOf(0)) list.Children().Append(StopRow(style, show, stop, city, true, leg.IsLive, leg.By, true, true));
		list.Children().Append(StopRow(style, show, leg.To, city, false, leg.IsLive, leg.By, true, false));
	}
	if (m_allDepartures || m_departures.size() <= most)
	{
		ListLines(list);
		return;
	}
	Button more;
	more.Style(StyleOf(m_root, L"Row"));
	more.Height(36);
	auto const sign = Icon(L"\uE70D", 14);
	sign.HorizontalAlignment(HorizontalAlignment::Center);
	more.Content(sign);
	Automation::AutomationProperties::SetName(more, L"More departures");
	more.Click([this](auto&&, auto&&) { m_allDepartures = true; ListDepartures(); FindDepartures(); });
	list.Children().Append(more);
	ListLines(list);
}

fire_and_forget Chrome::ShowRide(Departure departure)
{
	m_ride = nullptr;
	if (m_rideOf == departure.Id) // it was open
	{
		m_rideOf.clear();
		ListDepartures();
		DrawTrip();
		co_return;
	}
	m_rideOf = departure.Id;
	ListDepartures();
	Connection ride{ nullptr };
	try { ride = co_await m_map.GetRideAsync(departure); }
	catch (hresult_error const&) {} // already in the log
	if (m_rideOf != departure.Id || !m_spot || m_bar != Bar::Spot) co_return;
	m_ride = ride;
	ListDepartures();
	DrawTrip();
	if (ride) Show(ride.South(), ride.West(), ride.North(), ride.East());
}

// For tests: the legs of the chosen connection, or the first ride from the stop that is open.
void Chrome::OpenTrip()
{
	if (m_bar == Bar::Spot) { if (!m_departures.empty()) ShowRide(m_departures.front()); return; }
	m_legsOpen = true;
	ListTrips();
}

// ---- connections ----

void Chrome::WriteTripTime()
{
	auto const time = m_tripTime.value_or(winrt::clock::now());
	Find<TextBlock>(L"TripWhenText").Text(m_tripTime ? (m_tripArrive ? L"Arrive by " : L"Leave at ") + ClockAndDay(time, winrt::clock::now()) : L"Leave now");
	Find<Primitives::ToggleButton>(L"TripLeave").IsChecked(!m_tripArrive);
	Find<Primitives::ToggleButton>(L"TripArrive").IsChecked(m_tripArrive);
	m_settingTrip = true;
	SetPickers(Find<CalendarDatePicker>(L"TripDay"), Find<TimePicker>(L"TripClock"), time);
	m_settingTrip = false;
}

void Chrome::SetTripTime(std::optional<DateTime> time, bool arrive)
{
	m_tripTime = time;
	m_tripArrive = arrive;
	if (m_transit) { FindRoute(); return; }
	WriteTripTime(); // the way stays the same, only its times change
	ListRoutes();
}

void Chrome::WriteDepartTime()
{
	auto const time = m_departTime.value_or(winrt::clock::now());
	Find<TextBlock>(L"DepartWhenText").Text(m_departTime ? L"From " + ClockAndDay(time, winrt::clock::now()) : L"Now");
	m_settingTrip = true;
	SetPickers(Find<CalendarDatePicker>(L"DepartDay"), Find<TimePicker>(L"DepartClock"), time);
	m_settingTrip = false;
}

void Chrome::SetDepartTime(std::optional<DateTime> time)
{
	m_departTime = time;
	WriteDepartTime();
	m_departures.clear();
	m_ride = nullptr;
	m_rideOf.clear();
	m_allDepartures = m_departuresKnown = false;
	ListDepartures();
	DrawTrip();
	if (m_spot) FindDepartures();
}

void Chrome::SetTime(DateTime time, bool arrive)
{
	if (m_bar == Bar::Spot) SetDepartTime(time);
	else SetTripTime(time, arrive);
}

// more: 1 for later ones, -1 for earlier ones, 0 for a new search.
fire_and_forget Chrome::FindTrips(int more)
{
	int const mine = m_routes;
	auto const from = Placed(*m_from), to = Placed(*m_to);
	auto time = m_tripTime.value_or(winrt::clock::now());
	bool arrive = m_tripArrive;
	if (more && !m_trips.empty())
	{
		arrive = more < 0;
		time = arrive ? m_trips.front().Arrives() - std::chrono::minutes(1) : m_trips.back().Leaves() + std::chrono::minutes(1);
	}
	std::vector<Connection> found;
	try { for (auto const& c : co_await m_map.FindConnectionsAsync(from.Latitude, from.Longitude, to.Latitude, to.Longitude, time, arrive)) found.push_back(c); }
	catch (hresult_error const&) {} // already in the log
	if (mine != m_routes || !m_transit) co_return;
	if (!more) m_tripsAt = GetTickCount64();
	Connection const chosen = more && m_trip < m_trips.size() ? m_trips[m_trip] : nullptr;
	if (!more) m_trips.clear();
	for (auto const& c : found) if (std::none_of(m_trips.begin(), m_trips.end(), [&](auto const& t) { return IsSame(t, c); })) m_trips.push_back(c);
	std::stable_sort(m_trips.begin(), m_trips.end(), [](auto const& a, auto const& b) { return a.Leaves() < b.Leaves(); });
	if (m_trips.empty())
	{
		Find<TextBlock>(L"RouteTime").Text(L"No connections found");
		co_return;
	}
	if (chosen) m_trip = size_t(std::find(m_trips.begin(), m_trips.end(), chosen) - m_trips.begin());
	// The one that is there first, or that leaves last.
	else m_trip = arrive ? m_trips.size() - 1 : size_t(std::min_element(m_trips.begin(), m_trips.end(), [](auto const& a, auto const& b) { return a.Arrives() < b.Arrives(); }) - m_trips.begin());
	ListTrips();
	DrawTrip();
	if (!more && m_bar == Bar::Route) ShowTrip();
}

// The chosen one stays, also when it has left: the user may sit in it.
fire_and_forget Chrome::RenewTrips()
{
	if (!m_transit || m_bar != Bar::Route || m_trip >= m_trips.size() || GetTickCount64() - m_tripsAt < 60'000) co_return;
	m_tripsAt = GetTickCount64();
	int const mine = m_routes;
	auto const legs = m_trips[m_trip].Legs();
	auto const from = legs.GetAt(0).From, to = legs.GetAt(legs.Size() - 1).To; // the user may be on the way by now
	std::vector<Connection> found;
	try { for (auto const& c : co_await m_map.FindConnectionsAsync(from.Latitude, from.Longitude, to.Latitude, to.Longitude, m_trips[m_trip].Leaves() - std::chrono::minutes(5), false)) found.push_back(c); }
	catch (hresult_error const&) {} // already in the log
	if (mine != m_routes || !m_transit || m_bar != Bar::Route || m_trip >= m_trips.size()) co_return;
	auto chosen = m_trips[m_trip];
	for (auto const& c : found)
	{
		auto const old = std::find_if(m_trips.begin(), m_trips.end(), [&](auto const& t) { return IsSame(t, c); });
		if (IsSame(c, chosen)) chosen = c;
		if (m_reminded && IsSame(c, m_reminded) && Remind(c)) m_reminded = c; // by the live times
		if (old == m_trips.end()) m_trips.push_back(c);
		else *old = c;
	}
	auto const now = winrt::clock::now();
	std::erase_if(m_trips, [&](auto const& t) { return t != chosen && t.Leaves() < now; });
	std::stable_sort(m_trips.begin(), m_trips.end(), [](auto const& a, auto const& b) { return a.Leaves() < b.Leaves(); });
	m_trip = size_t(std::find(m_trips.begin(), m_trips.end(), chosen) - m_trips.begin());
	ListTrips();
	DrawTrip();
}

void Chrome::ShowTrip()
{
	m_sheet.UpdateLayout();
	auto const& t = m_trips[m_trip];
	Show(t.South(), t.West(), t.North(), t.East());
}

void Chrome::ListTrips()
{
	auto const list = Find<StackPanel>(L"RouteOptions");
	list.Children().Clear();
	Find<StackPanel>(L"RouteSteps").Children().Clear();
	Find(L"RouteTools").Visibility(Visibility::Collapsed);
	Find(L"RouteState").Visibility(Shown(m_trips.empty()));
	if (m_trips.empty()) return;
	for (size_t place = 0; place < m_trips.size(); ++place)
	{
		size_t const i = m_tripArrive ? m_trips.size() - 1 - place : place; // the one that is there just in time comes first
		auto const trip = m_trips[i];
		bool const chosen = i == m_trip;
		if (!chosen && m_legsOpen) continue; // its legs take their place
		auto const legs = trip.Legs();
		StackPanel top, parts, both;
		top.Orientation(Orientation::Horizontal);
		parts.Orientation(Orientation::Horizontal);
		parts.Margin({ 0, 4, 0, 0 });
		both.VerticalAlignment(VerticalAlignment::Center);
		auto const times = Words(Clock(trip.Leaves()) + L" \u2013 " + Clock(trip.Arrives()), chosen ? 16 : 15, chosen);
		top.Children().Append(times);
		bool cancelled = false, first = true;
		for (uint32_t n = 0; n < legs.Size(); ++n)
		{
			auto const leg = legs.GetAt(n);
			// A short way to the next platform says little here.
			if (leg.By == Vehicle::Walk && n && n + 1 < legs.Size() && MinutesBetween(leg.From.Leaves, leg.To.Arrives) < 6) continue;
			if (!first)
			{
				auto const next = Icon(L"\uE76C", 9);
				next.Margin({ 5, 0, 5, 0 });
				next.Opacity(0.6);
				parts.Children().Append(next);
			}
			if (leg.By == Vehicle::Walk)
			{
				StackPanel walk;
				walk.Orientation(Orientation::Horizontal);
				walk.Children().Append(Icon(L"\uE805", 14));
				auto const minutes = Words(std::to_wstring(MinutesBetween(leg.From.Leaves, leg.To.Arrives)), 12);
				minutes.Margin({ 2, 0, 0, 0 });
				walk.Children().Append(minutes);
				parts.Children().Append(walk);
			}
			else
			{
				auto const badge = Badge(leg.By, leg.Line);
				badge.MaxWidth(76);
				parts.Children().Append(badge);
				cancelled = cancelled || leg.IsCancelled;
			}
			first = false;
		}
		// How late the first ride is matters most.
		for (auto const& leg : legs)
		{
			if (leg.By == Vehicle::Walk) continue;
			if (!leg.IsLive && !cancelled) break;
			int const late = MinutesBetween(leg.From.PlannedDeparture, leg.From.Leaves);
			auto const state = Words(cancelled ? L"Cancelled" : late > 0 ? L"+" + std::to_wstring(late) : L"On time", 12);
			state.Foreground(TimeBrush(cancelled || late > 0));
			state.Margin({ 8, 0, 0, 0 });
			top.Children().Append(state);
			break;
		}
		Grid line;
		AddColumns(line, { 0, -1, -1 });
		Put(line, top, 0);
		Put(line, Words(TimeText(std::chrono::duration<double>(trip.Arrives() - trip.Leaves()).count()), 14, chosen), 1);
		if (chosen)
		{
			auto const sign = Icon(m_legsOpen ? L"\uE70E" : L"\uE70D", 12);
			sign.Margin({ 12, 0, 0, 0 });
			Put(line, sign, 2);
		}
		both.Children().Append(line);
		both.Children().Append(parts); // over the whole width
		// Where to go first. Open, the stops below tell it.
		auto const city = SharedCity(trip);
		for (auto const& leg : legs)
		{
			if (leg.By == Vehicle::Walk || (chosen && m_legsOpen)) continue;
			Grid from;
			from.Margin({ 0, 4, 0, 0 });
			AddColumns(from, { -1, 0, -1 });
			Put(from, Words(Clock(leg.From.Leaves), 13), 0);
			auto const name = Words(CityOf(leg.From) == city ? std::wstring(city.empty() ? leg.From.Name : leg.From.ShortName) : std::wstring(leg.From.Name), 13);
			name.Margin({ 12, 0, 8, 0 });
			Put(from, name, 1);
			if (!leg.From.Platform.empty()) Put(from, Words(PlatformText(leg.By, leg.From.Platform), 13), 2);
			both.Children().Append(from);
			break;
		}
		Button row;
		row.Style(StyleOf(m_root, L"Row"));
		row.Height(chosen && m_legsOpen ? 58 : 80);
		row.Opacity(chosen ? 1 : 0.85);
		row.Content(both);
		Automation::AutomationProperties::SetName(row, Clock(trip.Leaves()) + L" to " + Clock(trip.Arrives()));
		row.Click([this, i](auto&&, auto&&) {
			if (i == m_trip) m_legsOpen = !m_legsOpen;
			m_trip = i;
			ListTrips();
			DrawTrip();
			ShowTrip();
		});
		list.Children().Append(row);
		if (chosen && m_legsOpen) ListLegs(list, trip);
	}
	if (m_legsOpen) return;
	Grid pages;
	AddColumns(pages, { 0, 0 });
	for (auto const& [name, sign, more] : { std::tuple{ L"Earlier", L"\uE70E", -1 }, { L"Later", L"\uE70D", 1 } })
	{
		StackPanel line;
		line.Orientation(Orientation::Horizontal);
		line.Children().Append(Icon(sign, 12));
		auto const word = Words(name, 13);
		word.Margin({ 8, 0, 0, 0 });
		line.Children().Append(word);
		Button page;
		page.Style(StyleOf(m_root, L"Action"));
		page.Height(40);
		page.Content(line);
		page.Click([this, more = more](Windows::Foundation::IInspectable const& sender, auto&&) { sender.as<Button>().IsEnabled(false); sender.as<Button>().Opacity(0.4); FindTrips(more); });
		Put(pages, page, more < 0 ? 0 : 1);
	}
	list.Children().Append(pages);
}

void Chrome::ListLegs(StackPanel const& list, Connection const& trip)
{
	auto const style = StyleOf(m_root, L"Row");
	auto const show = [this](ConnectionStop const& stop) { ShowHalt(stop); };
	auto const city = SharedCity(trip);
	bool const reminded = m_reminded && IsSame(trip, m_reminded);
	if (trip.Arrives() > winrt::clock::now() && (trip.Legs().Size() > 1 || trip.Legs().GetAt(0).By != Vehicle::Walk))
	{
		Grid line;
		AddColumns(line, { 84, 20, 0 });
		ContentControl sign;
		sign.Template(m_root.Resources().Lookup(box_value(L"Bell")).as<ControlTemplate>());
		sign.Foreground(reminded ? Find<Button>(L"RouteGo").Background() : Find<Button>(L"RouteGo").Foreground());
		sign.IsTabStop(false);
		sign.Margin({ -2, 0, -2, 0 });
		sign.VerticalAlignment(VerticalAlignment::Center);
		Put(line, sign, 1);
		auto const text = Words(reminded ? L"Reminders on" : L"Remind me", 13, reminded);
		text.Margin({ 12, 0, 0, 0 });
		Put(line, text, 2);
		Button remind;
		remind.Name(L"Remind");
		remind.Style(style);
		remind.Height(40);
		remind.Content(line);
		remind.Click([this, trip, reminded, text](auto&&, auto&&) {
			if (reminded) ForgetReminders();
			else if (!Remind(trip)) { text.Text(L"Notifications are off in Windows"); return; }
			m_reminded = reminded ? nullptr : trip;
			ListTrips();
		});
		list.Children().Append(remind);
	}
	uint32_t index = 0;
	for (auto const& leg : trip.Legs())
	{
		auto const color = LineColor(leg.By);
		if (leg.By == Vehicle::Walk)
		{
			Grid row;
			AddColumns(row, { 84, 20, 0 });
			Put(row, Words(Clock(leg.From.Leaves), 13, false, 0.7), 0);
			auto const sign = Icon(L"\uE805", 16);
			sign.HorizontalAlignment(HorizontalAlignment::Center);
			Put(row, sign, 1);
			auto const text = Words(TimeText(std::chrono::duration<double>(leg.To.Arrives - leg.From.Leaves).count()) + (leg.Meters > 0 ? L", " + Length(leg.Meters) : L""), 13, false, 0.8);
			text.Margin({ 12, 0, 0, 0 });
			Put(row, text, 2);
			Button way; // to the walk on the map
			way.Style(style);
			way.Height(40);
			way.Content(row);
			Automation::AutomationProperties::SetName(way, L"Walk, " + std::wstring(text.Text()));
			way.Click([this, a = leg.From, b = leg.To](auto&&, auto&&) {
				m_sheet.UpdateLayout();
				Show(std::min(a.Latitude, b.Latitude), std::min(a.Longitude, b.Longitude), std::max(a.Latitude, b.Latitude), std::max(a.Longitude, b.Longitude), 18);
			});
			list.Children().Append(way);
			++index;
			continue;
		}
		list.Children().Append(StopRow(style, show, leg.From, city, true, leg.IsLive, leg.By, false, true));
		StackPanel between; // its stops, once they are asked for
		between.Visibility(Visibility::Collapsed);
		for (auto const& stop : trip.StopsOf(index)) between.Children().Append(StopRow(style, show, stop, city, true, leg.IsLive, leg.By, true, true));
		Grid line;
		AddColumns(line, { 84, 20, -1, 0, -1 });
		Put(line, LinePart(color, true, true, false, 40), 1);
		auto const badge = Badge(leg.By, leg.Line);
		badge.Margin({ 12, 0, 8, 0 });
		Put(line, badge, 2);
		Put(line, Words(Without(city, leg.Toward), 13), 3);
		if (leg.IsCancelled)
		{
			auto const text = Words(L"Cancelled", 13);
			text.Foreground(TimeBrush(true));
			Put(line, text, 4);
		}
		else if (leg.Stops > 1)
		{
			StackPanel count;
			count.Orientation(Orientation::Horizontal);
			count.Opacity(0.7);
			count.Children().Append(Words(std::to_wstring(leg.Stops) + L" stops", 13));
			auto const sign = Icon(L"\uE70D", 10);
			sign.Margin({ 6, 0, 0, 0 });
			count.Children().Append(sign);
			Put(line, count, 4);
		}
		Button row;
		row.Style(StyleOf(m_root, L"Row"));
		row.Height(40);
		row.Content(line);
		Automation::AutomationProperties::SetName(row, std::wstring(Word(leg.By)) + L" " + std::wstring(leg.Line) + L", " + std::wstring(leg.Toward));
		ToolTipService::SetToolTip(row, leg.Agency.empty() ? nullptr : box_value(leg.Agency));
		row.Click([between](auto&&, auto&&) { between.Visibility(Shown(between.Visibility() == Visibility::Collapsed)); });
		list.Children().Append(row);
		list.Children().Append(between);
		list.Children().Append(StopRow(style, show, leg.To, city, false, leg.IsLive, leg.By, true, false));
		++index;
	}
}
