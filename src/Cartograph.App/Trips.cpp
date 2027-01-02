// Public transport around the map: what leaves a stop, on its card, and connections in the place of the route's ways.
#include "Chrome.h"
#include "Signs.h"
#include <algorithm>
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
	constexpr Color Late{ 255, 214, 69, 58 }, OnTime{ 255, 46, 158, 91 };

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

	// As the signs at the stop call it.
	std::wstring PlatformText(Vehicle by, hstring const& platform)
	{
		if (platform.empty()) return {};
		return (by == Vehicle::Train || by == Vehicle::Suburban || by == Vehicle::Subway ? L"Track " : by == Vehicle::Ferry ? L"Pier " : L"Platform ") + std::wstring(platform);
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

	std::wstring Clock(DateTime time) { return std::wstring(Windows::Globalization::DateTimeFormatting::DateTimeFormatter::ShortTime().Format(time)); }
	int MinutesBetween(DateTime from, DateTime to) { return static_cast<int>(std::chrono::floor<std::chrono::minutes>(to - from).count()); }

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
		if (!late) { clock.Foreground(SolidColorBrush(OnTime)); return both; }
		auto const more = Words((late < 0 ? L"\u2212" : L"+") + std::to_wstring(std::abs(late)), size);
		more.Foreground(SolidColorBrush(late > 0 ? Late : OnTime));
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
	Grid LinePart(Color color, bool above, bool below, bool dot, double height)
	{
		Grid cell;
		cell.Height(height);
		auto const half = [&](VerticalAlignment where) {
			Shapes::Rectangle line;
			line.Width(4);
			line.Height(height / 2);
			line.Fill(SolidColorBrush(color));
			line.HorizontalAlignment(HorizontalAlignment::Center);
			line.VerticalAlignment(where);
			cell.Children().Append(line);
		};
		if (above) half(VerticalAlignment::Top);
		if (below) half(VerticalAlignment::Bottom);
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

	// Every stop of a ride: time, line, name, platform. The city is the one that goes without saying.
	Grid StopRow(ConnectionStop const& stop, std::wstring const& city, bool leaves, bool live, Vehicle by, bool above, bool below)
	{
		auto const color = LineColor(by);
		bool const end = above != below;
		Grid row;
		row.Padding({ 16, 0, 16, 0 });
		AddColumns(row, { 84, 20, 0, -1 });
		Put(row, leaves ? Timed(stop.PlannedDeparture, stop.Leaves, live, 13, end) : Timed(stop.PlannedArrival, stop.Arrives, live, 13, end), 0);
		Put(row, LinePart(color, above, below, true, end ? 36 : 28), 1);
		auto const name = Words(CityOf(stop) == city ? std::wstring(city.empty() ? stop.Name : stop.ShortName) : std::wstring(stop.Name), end ? 14 : 13, end);
		name.Margin({ 12, 0, 8, 0 });
		Put(row, name, 2);
		if (!stop.Platform.empty() && end) Put(row, Words(PlatformText(by, stop.Platform), 13), 3);
		return row;
	}

	bool IsSame(Connection const& a, Connection const& b)
	{
		if (a.Leaves() != b.Leaves() || a.Arrives() != b.Arrives() || a.Legs().Size() != b.Legs().Size()) return false;
		for (uint32_t i = 0; i < a.Legs().Size(); ++i) if (a.Legs().GetAt(i).Line != b.Legs().GetAt(i).Line) return false;
		return true;
	}

	Visibility Shown(bool yes) { return yes ? Visibility::Visible : Visibility::Collapsed; }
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
		Find<Primitives::ToggleButton>(name).Click([this, arrive = arrive](auto&&, auto&&) {
			m_tripArrive = arrive;
			if (!m_tripTime) m_tripTime = winrt::clock::now();
			FindRoute();
		});
	Find<Button>(L"TripNow").Click([this](auto&&, auto&&) {
		m_tripTime.reset();
		m_tripArrive = false;
		Find(L"TripPanel").Visibility(Visibility::Collapsed);
		FindRoute();
	});
	auto const clock = Find<TimePicker>(L"TripClock");
	auto const day = Find<CalendarDatePicker>(L"TripDay");
	auto const taken = [this] {
		if (m_settingTrip) return;
		auto const date = Find<CalendarDatePicker>(L"TripDay").Date();
		auto const time = std::chrono::duration_cast<std::chrono::minutes>(Find<TimePicker>(L"TripClock").Time()).count();
		Windows::Globalization::Calendar calendar;
		calendar.ChangeClock(L"24HourClock");
		calendar.SetDateTime(date ? date.Value() : winrt::clock::now());
		calendar.Hour(static_cast<int32_t>(time / 60));
		calendar.Minute(static_cast<int32_t>(time % 60));
		calendar.Second(0);
		if (m_tripTime == calendar.GetDateTime()) return;
		m_tripTime = calendar.GetDateTime();
		FindRoute();
	};
	clock.TimeChanged([taken](auto&&, auto&&) { taken(); });
	day.DateChanged([taken](auto&&, auto&&) { taken(); });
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
	m_ride = nullptr;
	m_rideOf.clear();
	m_allDepartures = m_departuresKnown = false;
	ListDepartures();
	DrawTrip();
	if (!m_spot || MapView::CategoryOf(m_spot->Kind) != Cartograph::Maps::Highlight::Stops) return;
	FindDepartures();
	m_departTicks = 0;
	m_departing.Start();
}

fire_and_forget Chrome::FindDepartures()
{
	int const mine = ++m_departs;
	auto const spot = *m_spot;
	std::vector<Departure> found;
	try { for (auto const& d : co_await m_map.GetDeparturesAsync(spot, winrt::clock::now(), m_allDepartures ? 40 : 12)) found.push_back(d); }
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
	if (first && m_bar == Bar::Spot) Uncover(spot);
}

void Chrome::ListDepartures()
{
	auto const list = Find<StackPanel>(L"SpotDepartures");
	list.Children().Clear();
	auto const now = winrt::clock::now();
	m_departures.erase(std::remove_if(m_departures.begin(), m_departures.end(), [&](Departure const& d) { return d.Time < now - std::chrono::minutes(1); }), m_departures.end());
	if (!m_spot) return;
	if (m_departures.empty())
	{
		if (!m_departuresKnown) return;
		auto const none = Words(L"No departures", 14, false, 0.7);
		none.Margin({ 16, 8, 16, 12 });
		list.Children().Append(none);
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
	Windows::Globalization::DateTimeFormatting::DateTimeFormatter const day(L"shortdate"), weekday(L"dayofweek.abbreviated");
	size_t const most = m_allDepartures ? m_departures.size() : 5;
	for (size_t i = 0; i < m_departures.size() && i < most; ++i)
	{
		auto const d = m_departures[i];
		bool const open = m_rideOf == d.Id;
		StackPanel where, when;
		where.VerticalAlignment(VerticalAlignment::Center);
		where.Margin({ 0, 0, 8, 0 });
		where.Children().Append(Words(local(d.Toward), 14, open));
		if (!d.Platform.empty()) where.Children().Append(Words(PlatformText(d.By, d.Platform), 13));
		when.VerticalAlignment(VerticalAlignment::Center);
		int const minutes = std::max(0, MinutesBetween(now, d.Time));
		if (d.IsCancelled)
		{
			auto const text = Words(L"Cancelled", 13);
			text.Foreground(SolidColorBrush(Late));
			text.HorizontalAlignment(HorizontalAlignment::Right);
			when.Children().Append(text);
			where.Opacity(0.5);
		}
		else if (minutes < 60)
		{
			auto const text = Words(minutes ? std::to_wstring(minutes) + L" min" : L"Now", 14, true);
			text.HorizontalAlignment(HorizontalAlignment::Right);
			when.Children().Append(text);
		}
		else if (day.Format(d.Planned) != day.Format(now))
		{
			auto const text = Words(std::wstring(weekday.Format(d.Planned)), 12, false, 0.7);
			text.HorizontalAlignment(HorizontalAlignment::Right);
			when.Children().Append(text);
		}
		auto const clock = Timed(d.Planned, d.Time, d.IsLive && !d.IsCancelled, minutes < 60 || d.IsCancelled ? 12 : 14);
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
		line.ColumnDefinitions().GetAt(0).MinWidth(48);
		auto const badge = Badge(d.By, d.Line);
		badge.MaxWidth(88); // "FlixBus 1254"
		badge.Margin({ 0, 0, 5, 0 });
		Put(line, badge, 0);
		Put(line, where, 1);
		Put(line, when, 2);
		Button row;
		row.Style(StyleOf(m_root, L"Row"));
		row.Height(46);
		row.Content(line);
		Automation::AutomationProperties::SetName(row, std::wstring(Word(d.By)) + L" " + std::wstring(d.Line) + L", " + std::wstring(d.Toward) + L", " + Clock(d.Time) + (d.Platform.empty() ? L"" : L", " + PlatformText(d.By, d.Platform)) + (d.IsCancelled ? L", cancelled" : d.IsLive ? L", live" : L""));
		row.Click([this, d](auto&&, auto&&) { ShowRide(d); });
		list.Children().Append(row);
		if (!open || !m_ride) continue;
		auto const leg = m_ride.Legs().GetAt(0);
		auto const city = CityOf(leg.From);
		list.Children().Append(StopRow(leg.From, city, true, leg.IsLive, leg.By, false, true));
		for (auto const& stop : m_ride.StopsOf(0)) list.Children().Append(StopRow(stop, city, true, leg.IsLive, leg.By, true, true));
		list.Children().Append(StopRow(leg.To, city, false, leg.IsLive, leg.By, true, false));
	}
	if (m_allDepartures || m_departures.size() <= most) return;
	Button more;
	more.Style(StyleOf(m_root, L"Row"));
	more.Height(36);
	auto const sign = Icon(L"\uE70D", 14);
	sign.HorizontalAlignment(HorizontalAlignment::Center);
	more.Content(sign);
	Automation::AutomationProperties::SetName(more, L"More departures");
	more.Click([this](auto&&, auto&&) { m_allDepartures = true; ListDepartures(); FindDepartures(); });
	list.Children().Append(more);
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
	Find(L"TripTime").Visibility(Shown(m_transit));
	if (!m_transit) return;
	auto const time = m_tripTime.value_or(winrt::clock::now());
	std::wstring text = L"Leave now";
	if (m_tripTime)
	{
		using Windows::Globalization::DateTimeFormatting::DateTimeFormatter;
		DateTimeFormatter const day(L"shortdate");
		text = (m_tripArrive ? L"Arrive by " : L"Leave at ") + Clock(time);
		if (day.Format(time) != day.Format(winrt::clock::now())) text += L", " + std::wstring(DateTimeFormatter(L"dayofweek.abbreviated day month.abbreviated").Format(time));
	}
	Find<TextBlock>(L"TripWhenText").Text(text);
	Find<Primitives::ToggleButton>(L"TripLeave").IsChecked(!m_tripArrive);
	Find<Primitives::ToggleButton>(L"TripArrive").IsChecked(m_tripArrive);
	m_settingTrip = true;
	Windows::Globalization::Calendar calendar;
	calendar.ChangeClock(L"24HourClock");
	calendar.SetDateTime(time);
	Find<TimePicker>(L"TripClock").Time(std::chrono::hours(calendar.Hour()) + std::chrono::minutes(calendar.Minute()));
	Find<CalendarDatePicker>(L"TripDay").Date(time);
	m_settingTrip = false;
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
	for (size_t i = 0; i < m_trips.size(); ++i)
	{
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
			state.Foreground(SolidColorBrush(cancelled || late > 0 ? Late : OnTime));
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
		row.Height(chosen && m_legsOpen ? 64 : 86);
		row.Opacity(chosen ? 1 : 0.7);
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
		page.Height(44);
		page.Content(line);
		page.Click([this, more = more](Windows::Foundation::IInspectable const& sender, auto&&) { sender.as<Button>().IsEnabled(false); sender.as<Button>().Opacity(0.4); FindTrips(more); });
		Put(pages, page, more < 0 ? 0 : 1);
	}
	list.Children().Append(pages);
}

void Chrome::ListLegs(StackPanel const& list, Connection const& trip)
{
	auto const city = SharedCity(trip);
	uint32_t index = 0;
	for (auto const& leg : trip.Legs())
	{
		auto const color = LineColor(leg.By);
		if (leg.By == Vehicle::Walk)
		{
			Grid row;
			row.Padding({ 16, 0, 16, 0 });
			row.Height(40);
			AddColumns(row, { 84, 20, 0 });
			Put(row, Words(Clock(leg.From.Leaves), 13, false, 0.7), 0);
			auto const sign = Icon(L"\uE805", 16);
			sign.HorizontalAlignment(HorizontalAlignment::Center);
			Put(row, sign, 1);
			auto const text = Words(TimeText(std::chrono::duration<double>(leg.To.Arrives - leg.From.Leaves).count()) + (leg.Meters > 0 ? L", " + Length(leg.Meters) : L""), 13, false, 0.8);
			text.Margin({ 12, 0, 0, 0 });
			Put(row, text, 2);
			list.Children().Append(row);
			++index;
			continue;
		}
		list.Children().Append(StopRow(leg.From, city, true, leg.IsLive, leg.By, false, true));
		StackPanel between; // its stops, once they are asked for
		between.Visibility(Visibility::Collapsed);
		for (auto const& stop : trip.StopsOf(index)) between.Children().Append(StopRow(stop, city, true, leg.IsLive, leg.By, true, true));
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
			text.Foreground(SolidColorBrush(Late));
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
		list.Children().Append(StopRow(leg.To, city, false, leg.IsLive, leg.By, true, false));
		++index;
	}
}
