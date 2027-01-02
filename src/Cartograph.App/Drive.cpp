#include "Drive.h"
#include "CrashLog.h"
#include "Signs.h"
#include <algorithm>
#include <cmath>
#include <winrt/Windows.Globalization.DateTimeFormatting.h>
#include <winrt/Windows.Storage.h>
#include <winrt/Windows.UI.h>

using namespace winrt;
using namespace Windows::UI::Xaml;
using namespace Windows::UI::Xaml::Controls;
using namespace Windows::UI::Xaml::Media;
using namespace Cartograph::Maps;
using namespace Windows::ApplicationModel::ExtendedExecution;
using Windows::UI::Color;

namespace
{
	auto Settings() { return Windows::Storage::ApplicationData::Current().LocalSettings().Values(); }
	void SetText(TextBlock const& block, std::wstring_view text) { if (std::wstring_view(block.Text()) != text) block.Text(hstring(text)); }
	void Show(FrameworkElement const& e, bool shown) { e.Visibility(shown ? Visibility::Visible : Visibility::Collapsed); }

	// As people round: 40, 250, 800 meters, then kilometers.
	double Rounded(double meters) { return meters < 1000 ? std::max(10.0, std::round(meters / (meters < 300 ? 10 : 50)) * (meters < 300 ? 10 : 50)) : meters; }

	// Whether the sun is up there, or about to be. Good to a minute or two.
	bool IsDay(double latitude, double longitude)
	{
		constexpr double k = 3.14159265358979 / 180;
		double const d = double(clock::to_time_t(clock::now())) / 86400 - 10957.5; // days since the noon that began 2000
		double const g = (357.529 + 0.98560028 * d) * k, l = (280.459 + 0.98564736 * d + 1.915 * std::sin(g) + 0.02 * std::sin(2 * g)) * k, e = 23.439 * k;
		double const ascension = std::atan2(std::cos(e) * std::sin(l), std::cos(l)), declination = std::asin(std::sin(e) * std::sin(l));
		double const hour = (280.46062 + 360.98564737 * d + longitude) * k - ascension;
		return std::sin(latitude * k) * std::sin(declination) + std::cos(latitude * k) * std::cos(declination) * std::cos(hour) > std::sin(-3 * k);
	}
}

Drive::Drive(MapView map, Grid root, Location& location) : m_map(std::move(map)), m_root(std::move(root)), m_location(location), m_voice(m_root)
{
	m_mute = unbox_value_or<bool>(Settings().TryLookup(L"mute"), false);
	m_ticking.Interval(std::chrono::seconds(1));
	m_ticking.Tick([this](auto&&, auto&&) { Tick(); });
	Find<Button>(L"DriveEnd").Click([this](auto&&, auto&&) { ended(); });
	Find<Button>(L"DriveOverview").Click([this](auto&&, auto&&) { overview(m_route); });
	Find<Button>(L"DriveRepeat").Click([this](auto&&, auto&&) { if (m_kind == Kind::Preview) StepBy(1); else Tell(GuidanceCall::Early); });
	Find<Button>(L"DriveSound").Click([this](auto&&, auto&&) {
		m_mute = !m_mute;
		Settings().Insert(L"mute", box_value(m_mute));
		if (m_mute) m_voice.Stop();
		Write();
	});
	Find<Button>(L"DrivePace").Click([this](auto&&, auto&&) {
		if (m_kind != Kind::Simulated) return;
		m_pace = m_pace == 1 ? 2 : m_pace == 2 ? 5 : m_pace == 5 ? 10 : 1;
		Write();
	});
	Find<Button>(L"DriveBack").Click([this](auto&&, auto&&) { StepBy(-1); });
	Find<Button>(L"DriveNext").Click([this](auto&&, auto&&) { StepBy(1); });
	Find<Button>(L"DriveLive").Click([this](auto&&, auto&&) { live(); });
	Find(L"DriveSign").SizeChanged([this](auto&&, auto&&) { if (m_on) resized(); });
}

void Drive::Start(Route route, std::vector<Spot> stops, RouteMode mode, RouteOptions const& options, Kind kind)
{
	m_on = true;
	++m_drive;
	m_kind = kind;
	m_route = std::move(route);
	m_guidance = Guidance(m_route);
	m_steps.clear();
	for (auto const& s : m_route.Steps()) m_steps.push_back(s);
	m_stops = std::move(stops);
	m_mode = mode;
	m_options = options;
	m_state = {};
	m_north = m_searching = m_lit = false;
	m_along = m_speed = 0;
	m_zoom = 17;
	m_compass = m_heading = std::nan("");
	m_silent = m_apart = m_failed = 0;
	m_lastAt = m_nextSearch = 0;
	m_lastLatitude = m_lastLongitude = 0;
	m_turn = 0;
	m_pace = 1;
	m_shown = UINT32_MAX;
	m_german = m_voice.IsGerman();
	crashlog::Write(kind == Kind::Live ? L"drive: begins" : kind == Kind::Preview ? L"drive: preview" : L"drive: simulated");
	bool const preview = kind == Kind::Preview;
	for (auto const name : { L"DriveBack", L"DriveNext", L"DriveLive" }) Show(Find(name), preview);
	Show(Find(L"DriveSound"), !preview);

	m_map.ShowRoutes(single_threaded_vector<Route>({ m_route }).GetView(), 0);
	m_map.IsFollowing(true);
	if (preview) { StepBy(1); return; }
	m_map.AvoidsCarto(!unbox_value_or<bool>(Settings().TryLookup(L"keyGuides"), false));
	m_awake = Windows::System::Display::DisplayRequest();
	m_awake.RequestActive();
	if (kind == Kind::Live)
	{
		m_location.Precise(true);
		if (!m_location.IsOn()) m_location.Start();
		KeepRunning();
	}
	auto const at = m_guidance.At(0);
	Follow(at.Latitude, at.Longitude, 5, std::nan(""), 0);
	m_ticking.Start();
}

void Drive::Stop()
{
	if (!m_on) return;
	m_on = false;
	crashlog::Write(L"drive: ends");
	m_ticking.Stop();
	m_voice.Stop();
	m_location.Precise(false);
	if (m_awake) { m_awake.RequestRelease(); m_awake = nullptr; }
	Release();
	m_map.EndGuide();
	m_map.IsFollowing(false);
	m_map.AvoidsCarto(false);
}

// So that the voice goes on while the screen is off or another app is in front.
fire_and_forget Drive::KeepRunning()
{
	if (m_session || m_extending) co_return; // Windows allows one
	m_extending = true;
	uint32_t const mine = ++m_extension;
	try
	{
		ExtendedExecutionSession session;
		session.Reason(ExtendedExecutionReason::LocationTracking);
		session.Description(L"Navigation");
		session.Revoked([this, mine, dispatcher = m_root.Dispatcher()](auto&&, ExtendedExecutionRevokedEventArgs const& e) {
			crashlog::Write(L"drive: no longer in the background, reason " + std::to_wstring(static_cast<int>(e.Reason())));
			dispatcher.RunAsync(Windows::UI::Core::CoreDispatcherPriority::Normal, [this, mine, resumed = e.Reason() == ExtendedExecutionRevokedReason::Resumed] {
				if (mine != m_extension) return;
				Release();
				if (resumed && m_visible && m_on && m_kind == Kind::Live && !m_state.HasArrived) KeepRunning(); // for the next time
			});
		});
		bool const allowed = co_await session.RequestExtensionAsync() == ExtendedExecutionResult::Allowed;
		crashlog::Write(allowed ? L"drive: may go on in the background" : L"drive: only on the screen");
		if (!allowed || !m_on || m_kind != Kind::Live || m_session) session.Close();
		else m_session = session;
	}
	catch (hresult_error const&) {} // already in the log
	m_extending = false;
}

void Drive::Release()
{
	if (!m_session) return;
	m_session.Close();
	m_session = nullptr;
	if (!m_visible) m_location.Pause(true); // until the app is back
}

// The last words are still to be heard when the screen is off.
fire_and_forget Drive::Finish()
{
	auto const mine = m_drive;
	apartment_context const ui;
	co_await resume_after(std::chrono::seconds(15));
	co_await ui;
	if (mine == m_drive) Release();
}

void Drive::Tick()
{
	if (!m_on) return;
	if (m_state.HasArrived) { m_ticking.Stop(); return; }
	// Who drives or rides has no hand free to bring the map back.
	m_apart = m_map.IsFollowing() ? 0 : m_apart + 1;
	if (m_apart > 10 && m_mode != RouteMode::Foot && m_speed > 2) Recenter();

	if (m_kind == Kind::Live)
	{
		// In a tunnel a car goes on as before, but not for long, and never as far as the end. All others stand still.
		++m_silent;
		bool const tunnel = m_silent > 2 && m_silent < 45 && m_mode == RouteMode::Car && m_speed > 5 && !m_state.IsOff && m_state.MetersLeft > 100;
		if (!tunnel)
		{
			if (IsLost()) m_speed = 0;
			if (m_silent == 7 || m_silent == 45) Write();
			return;
		}
		m_along = m_state.Along + m_speed;
	}
	else
	{
		if (!m_visible) return;
		auto const& s = m_steps[m_state.Step];
		m_speed = s.Seconds > 0 ? std::clamp(s.Meters / s.Seconds, 1.0, 45.0) : 1.4;
		m_along = std::max(m_along, m_state.Along) + m_speed * m_pace;
	}
	auto const at = m_guidance.At(m_along);
	Follow(at.Latitude, at.Longitude, 5, at.Bearing, m_speed);
}

void Drive::Moved(double latitude, double longitude, double accuracy)
{
	if (m_kind != Kind::Live || m_state.HasArrived) return;
	if (accuracy > 150) return; // from a radio mast
	bool const lost = IsLost();
	m_silent = 0;
	double speed = m_location.Speed(), course = m_location.Course();
	// Positions tremble, most of all indoors. Who stands still stays where they are.
	constexpr double degree = 111320;
	double const north = (latitude - m_lastLatitude) * degree, east = (longitude - m_lastLongitude) * degree * std::cos(latitude * 0.0174533), moved = std::hypot(north, east);
	uint64_t const now = GetTickCount64();
	double const seconds = double(uint32_t(now - m_lastAt)) / 1000;
	if (!(speed >= 0.5) && !m_state.IsOff && moved < std::clamp(accuracy, 5.0, 100.0))
	{
		if (!std::isnan(speed) || seconds > 8) m_speed = 0; // without one it is known only after some way
		if (lost || m_visible) Write();
		return;
	}
	if (std::isnan(speed) && m_lastAt && seconds > 0.2) // not every device tells
	{
		speed = std::min(moved / seconds, 60.0);
		if (std::isnan(course)) course = std::atan2(east, north) * 57.29578;
	}
	m_lastAt = now;
	m_lastLatitude = latitude;
	m_lastLongitude = longitude;
	m_speed = std::isnan(speed) ? 0 : speed;
	Follow(latitude, longitude, accuracy, course, m_speed);
}

void Drive::Turned(double heading)
{
	m_compass = heading;
	if (m_mode == RouteMode::Foot && m_kind == Kind::Live) Move(0.2);
}

void Drive::Follow(double latitude, double longitude, double accuracy, double heading, double speed)
{
	auto const before = m_state;
	m_state = m_guidance.Update(latitude, longitude, accuracy, heading, speed);
	if (m_state.IsOff) FindAgain();
	else
	{
		m_failed = 0;
		m_nextSearch = std::min(m_nextSearch, GetTickCount64() + 5000);
		if (m_state.Call != GuidanceCall::None) Tell(m_state.Call);
	}
	if (m_state.HasArrived)
	{
		crashlog::Write(L"drive: arrived");
		if (m_awake) { m_awake.RequestRelease(); m_awake = nullptr; }
		m_location.Precise(false);
		Finish();
	}
	if (!m_visible) return;
	bool const day = IsDay(latitude, longitude);
	if (!m_lit || day != m_day)
	{
		m_lit = true;
		m_day = day;
		night(!day);
	}
	// Nothing is drawn while nobody moves.
	bool const same = m_shown == m_state.Step && std::abs(before.Latitude - m_state.Latitude) + std::abs(before.Longitude - m_state.Longitude) < 5e-6 && std::abs(before.Bearing - m_state.Bearing) < 2 && before.IsOff == m_state.IsOff;
	if (!same) Move(m_speed > 0 ? 1.1 : 0.4); // a little longer than until the next position, so that the map does not stop in between
	Write();
}

fire_and_forget Drive::FindAgain()
{
	if (m_searching || GetTickCount64() < m_nextSearch || m_kind != Kind::Live || m_stops.empty()) co_return;
	m_searching = true;
	auto const mine = m_drive;
	crashlog::Write(L"drive: left the route");
	std::vector<double> places{ m_state.Latitude, m_state.Longitude };
	size_t const done = std::min<size_t>(m_state.Stops, m_stops.size() - 1);
	for (size_t i = done; i < m_stops.size(); ++i) places.insert(places.end(), { m_stops[i].Latitude, m_stops[i].Longitude });
	Route route{ nullptr };
	try { route = co_await m_map.FindRouteAsync(places, m_mode, m_speed > 2 ? m_state.Bearing : std::nan(""), m_options); }
	catch (hresult_error const&) {} // already in the log
	if (mine != m_drive || !m_on) co_return; // another one by now
	m_searching = false;
	m_failed = route ? 0 : std::min(m_failed + 1, 4);
	m_nextSearch = GetTickCount64() + (route ? 5000 : 7500u << m_failed); // rarer where there is no way, up to two minutes
	if (!route || !m_state.IsOff) co_return; // or back on the route
	m_stops.erase(m_stops.begin(), m_stops.begin() + done);
	m_route = route;
	m_guidance = Guidance(route);
	m_steps.clear();
	for (auto const& s : route.Steps()) m_steps.push_back(s);
	m_shown = UINT32_MAX;
	m_map.ShowRoutes(single_threaded_vector<Route>({ route }).GetView(), 0);
	auto const at = m_state;
	Follow(at.Latitude, at.Longitude, 20, m_speed > 2 ? at.Bearing : std::nan(""), m_speed);
}

// The turn with this number, seen from a little before it. Nothing moves until the next press.
void Drive::StepBy(int by)
{
	size_t const turn = size_t(std::clamp<int>(int(m_turn) + by, 1, std::max(1, int(m_steps.size()) - 1)));
	if (turn == m_turn || turn >= m_steps.size()) return;
	m_turn = turn;
	double before = 0, meters = 0, seconds = 0;
	m_state = {};
	for (size_t i = 0; i < m_steps.size(); ++i)
	{
		if (i < turn) { before += m_steps[i].Meters; if (i && m_steps[i].Turn == RouteTurn::Stop) ++m_state.Stops; }
		else { meters += m_steps[i].Meters; seconds += m_steps[i].Seconds; }
	}
	double const leg = m_steps[turn - 1].Meters;
	auto const at = m_guidance.At(std::max(0.0, before - std::min(40.0, leg / 2)));
	m_state.Step = uint32_t(turn - 1);
	m_state.Meters = leg;
	m_state.MetersLeft = meters;
	m_state.SecondsLeft = seconds;
	double const apart = std::abs(before - m_along);
	m_along = before;
	m_state.Latitude = at.Latitude;
	m_state.Longitude = at.Longitude;
	m_state.Bearing = at.Bearing;
	m_zoom = m_mode == RouteMode::Car ? 17 : 17.8;
	m_apart = 0;
	m_map.IsFollowing(true);
	Move(apart < 1500 ? 0.5 : 0);
	Write();
}

void Drive::Move(double seconds)
{
	if (!m_visible || (m_state.Latitude == 0 && m_state.Longitude == 0)) return;
	double const width = m_root.ActualWidth(), height = m_root.ActualHeight();
	if (width <= 0 || height <= 0) return;
	bool const car = m_mode == RouteMode::Car, foot = m_mode == RouteMode::Foot;
	// Farther out when fast, closer at each turn; never in one jump.
	double const fast = std::clamp((m_speed * 3.6 - 30) / 100, 0.0, 1.0);
	double goal = m_kind == Kind::Preview ? m_zoom : car ? 17.2 - 2.2 * fast : foot ? 17.8 : 17.4;
	if (m_kind != Kind::Preview && m_state.Meters < std::max(120.0, m_speed * 8)) goal = std::max(goal, car ? 17.0 : 17.8);
	if (m_state.HasArrived) goal = 18;
	m_zoom += std::clamp(goal - m_zoom, -0.35, 0.35);

	auto const sign = Find(L"DriveSign");
	double const sheet = Find(L"Sheet").ActualHeight();
	double const top = m_wide ? 0 : sign.ActualHeight(), bottom = m_wide ? 0 : sheet, left = m_wide ? sign.Margin().Left + sign.ActualWidth() : 0;
	GuideView view{};
	view.Latitude = m_state.Latitude;
	view.Longitude = m_state.Longitude;
	view.Heading = foot && m_kind == Kind::Live && !std::isnan(m_compass) ? m_compass : m_state.Bearing;
	view.Passed = m_state.Passed;
	view.IsOnRoute = !m_state.IsOff && m_kind != Kind::Preview; // which shows all of the route
	view.Zoom = m_zoom;
	view.Bearing = m_north ? 0 : m_state.Bearing;
	view.Pitch = m_north ? 0 : car ? 50 : foot ? 30 : 42;
	view.X = (left + width) / 2 / width;
	view.Y = (top + (height - top - bottom) * (m_north ? 0.5 : 0.74)) / height;
	view.Seconds = seconds;
	m_map.Guide(view);
}

// ---- the sign ----

Color Drive::Ink() const { return m_darkInk ? Color{ 255, 35, 39, 44 } : Color{ 255, 232, 234, 237 }; }

// The color of the road that it leads to; bikes have green ones.
void Drive::Paint(RouteStep const& step)
{
	auto const numbers = Numbers(step.Ref);
	auto const road = m_mode != RouteMode::Car || numbers.empty() ? Road::Other : ClassOf(numbers.front());
	Color ground = m_dark ? m_black ? Color{ 255, 0, 0, 0 } : Color{ 255, 32, 38, 45 } : Windows::UI::Colors::White();
	m_darkInk = !m_dark;
	if (road == Road::Motorway) { ground = { 255, 0, 76, 153 }; m_darkInk = false; }
	else if (road == Road::Federal) { ground = m_dark ? Color{ 255, 224, 176, 0 } : Color{ 255, 255, 204, 0 }; m_darkInk = true; }
	else if (m_mode == RouteMode::Bike) { ground = { 255, 0, 98, 56 }; m_darkInk = false; }
	SolidColorBrush const brush(ground);
	Find(L"DriveSign").RequestedTheme(m_darkInk ? ElementTheme::Light : ElementTheme::Dark);
	Find<Border>(L"DriveGround").Background(brush);
	Find<Border>(L"DriveThen").Background(brush);
}

void Drive::WriteSign()
{
	bool const off = m_state.IsOff;
	auto const busy = Find<ProgressRing>(L"DriveBusy");
	if (busy.IsActive() != off) { busy.IsActive(off); Find(L"DriveIconBox").Opacity(off ? 0 : 1); }
	auto const next = std::min<size_t>(m_state.Step + 1, m_steps.size() - 1);
	auto const& step = m_steps[next];
	double const meters = Rounded(m_state.Meters);
	std::wstring const distance = Length(meters);
	auto const space = distance.find(L' ');
	SetText(Find<TextBlock>(L"DriveMeters"), off ? L"" : distance.substr(0, space));
	SetText(Find<TextBlock>(L"DriveUnit"), off ? L"" : distance.substr(space + 1));
	Show(Find(L"DriveFar"), !m_state.HasArrived);
	for (auto const& [name, post] : { std::pair{ L"Beacon3", 3u }, { L"Beacon2", 2u }, { L"Beacon1", 1u } }) Find(name).Opacity(!off && !m_state.HasArrived && m_state.Beacons >= post ? 1 : 0);
	bool const then = m_state.ThenAtOnce && m_state.Beacons && !off && next + 1 < m_steps.size();
	if (then) ShowTurn(Find<ContentControl>(L"DriveThenIcon"), m_root.Resources(), m_steps[next + 1]);
	Show(Find(L"DriveThen"), then);
	bool const lost = IsLost();
	Show(Find(L"DriveNote"), lost || m_kind == Kind::Simulated);
	SetText(Find<TextBlock>(L"DriveNoteSign"), lost ? L"\uE81D" : L"\uE768");
	SetText(Find<TextBlock>(L"DriveNoteText"), lost ? L"No GPS" : L"Simulation");
	if (m_shown == m_state.Step) return;

	// What changes only from turn to turn.
	m_shown = m_state.Step;
	Paint(step);
	ShowTurn(Find<ContentControl>(L"DriveIcon"), m_root.Resources(), step);
	auto const shields = Find<StackPanel>(L"DriveShields");
	shields.Children().Clear();
	auto const numbers = Numbers(step.Ref);
	for (size_t i = 0; i < numbers.size() && i < 2; ++i) shields.Children().Append(Shield(numbers[i], 18));
	bool const end = step.Turn == RouteTurn::Arrive || step.Turn == RouteTurn::Stop;
	std::wstring road(step.Road);
	if (end && !m_stops.empty()) road = m_stops[step.Turn == RouteTurn::Arrive ? m_stops.size() - 1 : std::min<size_t>(m_state.Stops, m_stops.size() - 1)].Name;
	SetText(Find<TextBlock>(L"DriveRoad"), road);
	auto const toward = Find<TextBlock>(L"DriveToward");
	SetText(toward, step.Toward);
	Show(toward, !step.Toward.empty() && !end);
	resized(); // the colors of the clock
}

void Drive::Write()
{
	if (!m_visible || !m_on) return;
	WriteSign();
	if (m_kind == Kind::Preview)
	{
		SetText(Find<TextBlock>(L"DriveArrival"), std::to_wstring(m_turn) + L"/" + std::to_wstring(m_steps.size() - 1));
		SetText(Find<TextBlock>(L"DriveLeft"), Length(Rounded(m_state.MetersLeft)));
		Show(Find(L"DrivePace"), false);
		Find<Button>(L"DriveBack").IsEnabled(m_turn > 1);
		Find<Button>(L"DriveNext").IsEnabled(m_turn + 1 < m_steps.size());
		return;
	}
	auto const arrival = clock::now() + std::chrono::minutes(Minutes(m_state.SecondsLeft));
	SetText(Find<TextBlock>(L"DriveArrival"), Windows::Globalization::DateTimeFormatting::DateTimeFormatter::ShortTime().Format(arrival));
	SetText(Find<TextBlock>(L"DriveLeft"), m_state.HasArrived ? L"" : TimeText(m_state.SecondsLeft) + L"  \u00B7  " + Length(Rounded(m_state.MetersLeft)));
	// On foot the speed says nothing.
	Show(Find(L"DrivePace"), m_kind == Kind::Simulated || m_mode != RouteMode::Foot);
	SetText(Find<TextBlock>(L"DriveSpeed"), m_kind == Kind::Simulated ? std::to_wstring(m_pace) + L"\u00D7" : IsLost() ? std::wstring(L"\u2013") : std::to_wstring(int(m_speed * 3.6 + 0.5)));
	Show(Find(L"DriveSpeedUnit"), m_kind == Kind::Live);
	SetText(Find<TextBlock>(L"DriveSoundSign"), m_mute ? L"\uE74F" : L"\uE767");
}

void Drive::Look(bool dark)
{
	m_dark = dark;
	m_shown = UINT32_MAX;
	if (m_on && !m_steps.empty()) Write();
}

void Drive::Black(bool black)
{
	m_black = black;
	Look(m_dark);
}

void Drive::SetVisible(bool visible)
{
	m_visible = visible;
	m_voice.InBackground(!visible && m_on);
	m_location.UseCompass(visible);
	if (!visible || !m_on) return;
	if (m_kind == Kind::Live && !m_state.HasArrived) KeepRunning();
	m_shown = UINT32_MAX;
	Move(0.1);
	Write();
}

void Drive::SwitchNorth()
{
	m_north = !m_north;
	Recenter();
}

void Drive::Recenter()
{
	m_apart = 0;
	m_map.IsFollowing(true);
	Move(0.5);
}

void Drive::Arrange(double top, bool wide)
{
	m_wide = wide;
	Find<Border>(L"DriveGround").Padding({ 0, wide ? 0 : top, 0, 0 });
}

// ---- the voice ----

// What is said for a turn, as the well-known navigation apps do. On the spot it is the bare turn, before it also the road.
std::wstring Drive::Words(RouteStep const& s, bool whole) const
{
	static constexpr struct { RouteTurn turn; wchar_t const* english; wchar_t const* german; } words[]{
		{ RouteTurn::Straight, L"continue straight", L"weiter geradeaus" }, { RouteTurn::SlightLeft, L"bear left", L"halb links abbiegen" }, { RouteTurn::Left, L"turn left", L"links abbiegen" },
		{ RouteTurn::SharpLeft, L"turn sharp left", L"scharf links abbiegen" }, { RouteTurn::SlightRight, L"bear right", L"halb rechts abbiegen" }, { RouteTurn::Right, L"turn right", L"rechts abbiegen" },
		{ RouteTurn::SharpRight, L"turn sharp right", L"scharf rechts abbiegen" }, { RouteTurn::Back, L"make a U-turn", L"bitte wenden" }, { RouteTurn::Ferry, L"take the ferry", L"die F\u00E4hre nehmen" },
		{ RouteTurn::Arrive, L"you have arrived at your destination", L"Sie haben Ihr Ziel erreicht" }, { RouteTurn::Stop, L"you have arrived at your stop", L"Sie haben Ihr Zwischenziel erreicht" },
		{ RouteTurn::RampLeft, L"take the exit on the left", L"links abfahren" }, { RouteTurn::RampRight, L"take the exit on the right", L"rechts abfahren" }, { RouteTurn::Merge, L"merge", L"einf\u00E4deln" } };
	static constexpr wchar_t const* english[]{ L"first", L"second", L"third", L"fourth", L"fifth", L"sixth" };
	static constexpr wchar_t const* german[]{ L"erste", L"zweite", L"dritte", L"vierte", L"f\u00FCnfte", L"sechste" };
	bool const arrive = s.Turn == RouteTurn::Arrive, end = arrive || s.Turn == RouteTurn::Stop;
	if (whole && end) return m_german ? (arrive ? L"haben Sie Ihr Ziel erreicht" : L"haben Sie Ihr Zwischenziel erreicht") : arrive ? L"you will arrive at your destination" : L"you will arrive at your stop";
	std::wstring text;
	for (auto const& w : words) if (w.turn == s.Turn) text = m_german ? w.german : w.english;
	if (s.Turn == RouteTurn::Roundabout)
	{
		if (s.Exit < 1 || s.Exit > 6) text = m_german ? L"in den Kreisverkehr fahren" : L"enter the roundabout";
		else text = m_german ? L"im Kreisverkehr die " + std::wstring(german[s.Exit - 1]) + L" Ausfahrt nehmen" : L"at the roundabout, take the " + std::wstring(english[s.Exit - 1]) + L" exit";
	}
	if (!whole || end) return text;
	auto const numbers = Numbers(s.Ref);
	std::wstring const road = !s.Road.empty() ? std::wstring(s.Road) : numbers.empty() ? L"" : numbers.front();
	if (!road.empty()) text += (m_german ? L" auf " : L" onto ") + road;
	if (std::wstring const toward(s.Toward); !toward.empty()) text += (m_german ? L" Richtung " : L" towards ") + toward.substr(0, toward.find(L','));
	return text;
}

void Drive::Tell(GuidanceCall call)
{
	if (m_mute || m_steps.size() < 2 || (m_state.HasArrived && call != GuidanceCall::Now)) return;
	auto const next = std::min<size_t>(m_state.Step + 1, m_steps.size() - 1);
	bool const early = call == GuidanceCall::Early;
	std::wstring text = Words(m_steps[next], early);
	if (early)
	{
		double const meters = Rounded(m_state.Meters);
		std::wstring distance;
		if (meters < 1000) distance = std::to_wstring(int(meters)) + (m_german ? L" Metern " : L" meters, ");
		else
		{
			int const tenths = meters < 10000 ? int(meters / 100 + 0.5) : int(meters / 1000 + 0.5) * 10;
			distance = std::to_wstring(tenths / 10) + (tenths % 10 ? (m_german ? L"," : L".") + std::to_wstring(tenths % 10) : L"") + (m_german ? (tenths == 10 ? L" Kilometer " : L" Kilometern ") : tenths == 10 ? L" kilometer, " : L" kilometers, ");
		}
		text = L"In " + distance + text;
	}
	if (m_state.ThenAtOnce && next + 1 < m_steps.size()) text += (m_german ? L", dann " : L", then ") + Words(m_steps[next + 1], false);
	m_voice.Say(text);
}
