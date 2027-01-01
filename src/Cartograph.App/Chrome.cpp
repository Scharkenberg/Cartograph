#include "Chrome.h"
#include "ChromeXaml.h"
#include "CrashLog.h"
#include <algorithm>
#include <cmath>
#include <cwchar>
#include <cwctype>
#include <winrt/Windows.ApplicationModel.Core.h>
#include <winrt/Windows.ApplicationModel.DataTransfer.h>
#include <winrt/Windows.Foundation.Metadata.h>
#include <winrt/Windows.Storage.h>
#include <winrt/Windows.System.h>
#include <winrt/Windows.UI.h>
#include <winrt/Windows.UI.Core.h>
#include <winrt/Windows.UI.Xaml.Controls.Primitives.h>
#include <winrt/Windows.UI.Xaml.Input.h>
#include <winrt/Windows.UI.Xaml.Markup.h>
#include <winrt/Windows.UI.Xaml.Media.Animation.h>

using namespace winrt;
using namespace Windows::UI::Xaml;
using namespace Windows::UI::Xaml::Controls;
using namespace Windows::UI::Xaml::Input;
using namespace Windows::UI::Xaml::Media;
using Windows::UI::Color;
using Cartograph::Maps::Spot;
using Windows::UI::ViewManagement::ApplicationView;

namespace
{
	// The phone's status bar. The SDK that we build with has no Mobile extension, so its interfaces are declared here.
	struct __declspec(uuid("0FFCC5BF-98D0-4864-B1E8-B3F4020BE8B4")) IStatusBar : ::IInspectable
	{
		virtual HRESULT __stdcall ShowAsync(void**) = 0;
		virtual HRESULT __stdcall HideAsync(void**) = 0;
		virtual HRESULT __stdcall get_BackgroundOpacity(double*) = 0;
		virtual HRESULT __stdcall put_BackgroundOpacity(double) = 0;
		virtual HRESULT __stdcall get_ForegroundColor(void**) = 0;
		virtual HRESULT __stdcall put_ForegroundColor(void*) = 0;
	};
	struct __declspec(uuid("8B463FDF-422F-4561-8806-FB1289CADFB7")) IStatusBarStatics : ::IInspectable
	{
		virtual HRESULT __stdcall GetForCurrentView(IStatusBar**) = 0;
	};

	void ColorStatusBar(Color color)
	{
		constexpr wchar_t name[] = L"Windows.UI.ViewManagement.StatusBar";
		if (!Windows::Foundation::Metadata::ApiInformation::IsTypePresent(name)) return;
		com_ptr<IStatusBarStatics> const statics = get_activation_factory<IStatusBarStatics>(name);
		com_ptr<IStatusBar> bar;
		if (FAILED(statics->GetForCurrentView(bar.put())) || !bar) return;
		bar->put_BackgroundOpacity(0);
		bar->put_ForegroundColor(get_abi(box_value(color).as<Windows::Foundation::IReference<Color>>()));
	}

	auto Settings() { return Windows::Storage::ApplicationData::Current().LocalSettings().Values(); }

	void SetText(TextBlock const& block, std::wstring const& text) { if (block.Text() != text) block.Text(text); }

	std::wstring Coordinates(double latitude, double longitude)
	{
		wchar_t text[80];
		swprintf_s(text, L"%.4f\u00B0 %lc, %.4f\u00B0 %lc", std::abs(latitude), latitude < 0 ? L'S' : L'N', std::abs(longitude), longitude < 0 ? L'W' : L'E');
		return text;
	}

	double Meters(double lat0, double lon0, double lat1, double lon1)
	{
		constexpr double k = 3.14159265358979 / 180;
		double const s = std::sin((lat1 - lat0) * k / 2), t = std::sin((lon1 - lon0) * k / 2);
		return 2 * 6371008.8 * std::asin(std::min(1.0, std::sqrt(s * s + std::cos(lat0 * k) * std::cos(lat1 * k) * t * t)));
	}

	std::wstring Length(double meters)
	{
		wchar_t text[40];
		if (meters < 1000) swprintf_s(text, L"%.0f m", meters);
		else swprintf_s(text, meters < 99950 ? L"%.1f km" : L"%.0f km", meters / 1000);
		return text;
	}

	// "bus_stop" is "Bus stop" to people.
	std::wstring Kind(std::wstring kind)
	{
		if (kind == L"station") return L"Railway station";
		std::replace(kind.begin(), kind.end(), L'_', L' ');
		if (!kind.empty()) kind[0] = static_cast<wchar_t>(std::towupper(kind[0]));
		return kind;
	}

	std::wstring NameOf(Spot const& s) { return !s.Name.empty() ? std::wstring(s.Name) : s.Kind.empty() ? Coordinates(s.Latitude, s.Longitude) : Kind(std::wstring(s.Kind)); }

	// How close a place wants to be seen.
	double ZoomFor(std::wstring_view kind)
	{
		for (auto const& [name, zoom] : { std::pair{ L"country", 5.0 }, { L"state", 7.0 }, { L"city", 12.0 }, { L"town", 13.0 }, { L"village", 14.0 }, { L"suburb", 14.0 }, { L"neighborhood", 15.0 }, { L"water", 14.0 }, { L"road", 16.0 } })
			if (kind == name) return zoom;
		return 17;
	}

	std::wstring ToText(View const& v)
	{
		wchar_t text[120];
		swprintf_s(text, L"%.6f,%.6f,%.2f,%.1f,%.1f", v.latitude, v.longitude, v.zoom, v.bearing, v.pitch);
		return text;
	}

	bool FromText(wchar_t const* text, View& v) { return swscanf_s(text, L"%lf,%lf,%lf,%lf,%lf", &v.latitude, &v.longitude, &v.zoom, &v.bearing, &v.pitch) == 5; }

	std::wstring SmallMap(wchar_t const* const (&colors)[6])
	{
		std::wstring text;
		for (auto const* c = SmallMapXaml; *c; ++c)
			if (*c == L'%') text += colors[*++c - L'0'];
			else text += *c;
		return text;
	}

	Grid Build()
	{
		std::wstring text(ChromeXaml);
		for (auto const& [mark, map] : { std::pair{ std::wstring(L"%LIGHT%"), SmallMap(LightMap) }, std::pair{ std::wstring(L"%DARK%"), SmallMap(DarkMap) } })
			for (size_t at; (at = text.find(mark)) != text.npos;) text.replace(at, mark.size(), map);
		return Markup::XamlReader::Load(text).as<Grid>();
	}
}

Chrome::Chrome(Cartograph::Maps::MapView map, bool logStats) : m_map(std::move(map)), m_root(Build()), m_logStats(logStats)
{
	m_sheet = Find(L"Sheet");
	m_content = Find(L"Content");
	m_slide = m_sheet.RenderTransform().as<TranslateTransform>();
	Find<Grid>(L"MapHost").Children().Append(m_map);

	m_root.SizeChanged([this](auto&&, auto&&) { Arrange(); });
	m_sheet.SizeChanged([this](auto&&, auto&&) { if (!m_open && !m_dragging && !m_sliding) Rest(); });

	// The sheet follows the finger and ends open or closed; a tap does the same as a drag.
	auto const header = Find(L"Header");
	header.Tapped([this](auto&&, auto&&) { Open(!m_open); });
	Find<Button>(L"Toggle").Click([this](auto&&, auto&&) { Open(!m_open); });
	header.ManipulationStarted([this](auto&&, auto&&) {
		if (m_wide) return;
		m_dragging = true;
		double const was = m_slide.Y();
		if (m_sliding) { m_sliding.Stop(); m_sliding = nullptr; m_slide.Y(was); }
		if (m_content.Visibility() == Visibility::Visible) { m_hidden = m_content.ActualHeight(); return; }
		double const closed = m_sheet.ActualHeight();
		m_content.Visibility(Visibility::Visible);
		m_sheet.UpdateLayout();
		m_hidden = m_sheet.ActualHeight() - closed;
		m_slide.Y(m_hidden);
	});
	header.ManipulationDelta([this](auto&&, ManipulationDeltaRoutedEventArgs const& e) {
		if (m_dragging) m_slide.Y(std::clamp(m_slide.Y() + e.Delta().Translation.Y, 0.0, std::max(0.0, m_hidden)));
	});
	header.ManipulationCompleted([this](auto&&, ManipulationCompletedRoutedEventArgs const& e) {
		if (!m_dragging)
		{
			if (m_wide && std::abs(e.Cumulative().Translation.Y) > 24) Open(e.Cumulative().Translation.Y > 0);
			return;
		}
		m_dragging = false;
		float const speed = e.Velocities().Linear.Y; // DIPs per ms
		Settle(std::abs(speed) > 0.3f ? speed < 0 : m_slide.Y() < m_hidden / 2, m_slide.Y());
	});

	// The compass is also a handle: a mouse has no other way to turn and tilt the map.
	auto const compass = Find(L"Compass");
	compass.Tapped([this](auto&&, auto&&) { NorthUp(); });
	compass.ManipulationDelta([this](auto&&, ManipulationDeltaRoutedEventArgs const& e) {
		auto const v = Now();
		m_map.SetView(v.latitude, v.longitude, v.zoom, v.bearing + e.Delta().Translation.X * 0.8, std::clamp(v.pitch - e.Delta().Translation.Y * 0.5, 0.0, 60.0));
	});
	Find<Button>(L"ZoomIn").Click([this](auto&&, auto&&) { ZoomBy(1); });
	Find<Button>(L"ZoomOut").Click([this](auto&&, auto&&) { ZoomBy(-1); });
	Window::Current().CoreWindow().KeyDown([this](auto&&, Windows::UI::Core::KeyEventArgs const& e) { Key(e); });

	// The compass turns with the map; text waits a moment, so that a moving map does not lay out text with every frame.
	m_writing.Interval(std::chrono::milliseconds(120));
	m_writing.Tick([this](auto&&, auto&&) { m_writing.Stop(); Write(); });
	m_map.ViewChanged([this](auto&&, auto&&) {
		TurnCompass();
		ShowLocating();
		if (!m_writing.IsEnabled()) m_writing.Start();
	});
	m_ticking.Interval(std::chrono::seconds(1));
	m_ticking.Tick([this](auto&&, auto&&) { Tick(); });

	Find<Button>(L"Save").Click([this](auto&&, auto&&) {
		auto name = m_map.Place();
		for (auto const& p : m_places) if (p.name == name) { name = L""; break; } // a second view of the same place goes by its position
		auto const v = Now();
		AddPlace(name.empty() ? Coordinates(v.latitude, v.longitude) : std::wstring(name), v);
	});

	using Cartograph::Maps::Highlight;
	for (auto const& [name, kind] : { std::pair{ L"ChipFood", Highlight::Food }, { L"ChipFuel", Highlight::Fuel }, { L"ChipStops", Highlight::Stops }, { L"ChipToilets", Highlight::Toilets } })
		Find<Primitives::ToggleButton>(name).Click([this, kind = kind](auto&&, auto&&) { this->Highlight(m_map.Highlighted() == kind ? Highlight::None : kind); });

	// The search runs a moment after the last letter.
	Find<Button>(L"SearchOpen").Click([this](auto&&, auto&&) { Search(L""); });
	Find<Button>(L"SearchClose").Click([this](auto&&, auto&&) { EndSearch(); Open(false); });
	m_typing.Interval(std::chrono::milliseconds(150));
	m_typing.Tick([this](auto&&, auto&&) { m_typing.Stop(); FindNames(std::wstring(Find<TextBox>(L"Query").Text())); });
	Find<TextBox>(L"Query").TextChanged([this](auto&&, auto&&) { m_typing.Stop(); if (m_bar == Bar::Search) m_typing.Start(); });
	Find<TextBox>(L"Query").KeyDown([this](auto&&, KeyRoutedEventArgs const& e) {
		if (e.Key() != Windows::System::VirtualKey::Enter || m_results.empty()) return;
		e.Handled(true);
		auto const first = m_results.front();
		Select(first, true);
	});
	auto const keyboard = Windows::UI::ViewManagement::InputPane::GetForCurrentView();
	keyboard.Showing([this](auto&&, Windows::UI::ViewManagement::InputPaneVisibilityEventArgs const& e) {
		e.EnsuredFocusedElementInView(true); // the sheet moves up by itself
		m_keyboard = e.OccludedRect().Height;
		Arrange();
	});
	keyboard.Hiding([this](auto&&, Windows::UI::ViewManagement::InputPaneVisibilityEventArgs const& e) {
		e.EnsuredFocusedElementInView(true);
		m_keyboard = 0;
		Arrange();
	});

	m_map.SpotTapped([this](auto&&, Spot const& s) {
		if (m_bar == Bar::Measure) Measure(s.Latitude, s.Longitude);
		else if (!s.Kind.empty()) { crashlog::Write(L"app: a place tapped"); Select(s, false); }
		else if (m_spot) Deselect();
		else if (!m_wide) Open(false);
	});
	m_map.SpotHeld([this](auto&&, Spot s) {
		if (m_bar == Bar::Measure) { Measure(s.Latitude, s.Longitude); return; }
		crashlog::Write(L"app: a pin dropped");
		Select(s, false);
	});
	Find<Button>(L"SpotSave").Click([this](auto&&, auto&&) {
		if (!m_spot) return;
		auto const v = Now();
		AddPlace(NameOf(*m_spot), { m_spot->Latitude, m_spot->Longitude, std::max(v.zoom, ZoomFor(m_spot->Kind)), v.bearing, v.pitch });
		Find<Button>(L"SpotSave").Content(box_value(L"Saved"));
	});
	Find<Button>(L"SpotShare").Click([this](auto&&, auto&&) { Share(); });
	Find<Button>(L"SpotMeasure").Click([this](auto&&, auto&&) {
		if (!m_spot) return;
		m_line.clear();
		ShowBar(Bar::Measure);
		Measure(m_spot->Latitude, m_spot->Longitude);
	});
	Find<Button>(L"SpotClose").Click([this](auto&&, auto&&) { Deselect(); });
	Find<Button>(L"MeasureUndo").Click([this](auto&&, auto&&) {
		if (m_line.size() > 2) m_line.resize(m_line.size() - 2);
		ShowMeasured();
	});
	Find<Button>(L"MeasureDone").Click([this](auto&&, auto&&) { Deselect(); });
	Windows::ApplicationModel::DataTransfer::DataTransferManager::GetForCurrentView().DataRequested([this](auto&&, Windows::ApplicationModel::DataTransfer::DataRequestedEventArgs const& e) {
		if (!m_spot) return;
		wchar_t links[200];
		swprintf_s(links, L"https://www.openstreetmap.org/?mlat=%.5f&mlon=%.5f#map=17/%.5f/%.5f\ngeo:%.5f,%.5f", m_spot->Latitude, m_spot->Longitude, m_spot->Latitude, m_spot->Longitude, m_spot->Latitude, m_spot->Longitude);
		auto const data = e.Request().Data();
		data.Properties().Title(NameOf(*m_spot));
		data.SetText(NameOf(*m_spot) + L"\n" + links);
	});

	Find<Button>(L"Locate").Click([this](auto&&, auto&&) { LocateClick(); });
	m_location.moved = [this](double latitude, double longitude, double accuracy) {
		m_here = { latitude, longitude };
		m_map.ShowLocation(latitude, longitude, accuracy);
		Write();
	};
	m_location.turned = [this](double degrees) { m_map.Heading(degrees); };
	m_location.refused = [this] { m_map.IsFollowing(false); ShowLocating(); TellRefused(); };
	// A dark screen needs no satellites.
	Window::Current().VisibilityChanged([this](auto&&, Windows::UI::Core::VisibilityChangedEventArgs const& e) { m_location.Pause(!e.Visible()); });
	for (auto const& [name, look] : { std::pair{ L"LookSystem", Look::System }, { L"LookLight", Look::Light }, { L"LookDark", Look::Dark } })
		Find<RadioButton>(name).Click([this, look = look](auto&&, auto&&) { SetLook(look, true); });
	m_system.ColorValuesChanged([this, dispatcher = m_root.Dispatcher()](auto&&, auto&&) {
		dispatcher.RunAsync(Windows::UI::Core::CoreDispatcherPriority::Normal, [this] { ApplyLook(); });
	});
	Find<Button>(L"SourceRow").Click([this](auto&&, auto&&) { askForKey(); });
	Find<Button>(L"StatsRow").Click([this](auto&&, auto&&) {
		ShowStats(!m_showStats);
		Settings().Insert(L"stats", box_value(m_showStats));
	});
	Find<Button>(L"LogRow").Click([this](auto&&, auto&&) { showLog(); });

	// The map reaches under the title bar of a PC and under the bars of a phone.
	auto const view = ApplicationView::GetForCurrentView();
	view.SetDesiredBoundsMode(Windows::UI::ViewManagement::ApplicationViewBoundsMode::UseCoreWindow);
	view.VisibleBoundsChanged([this](auto&&, auto&&) { Arrange(); });
	auto const bar = Windows::ApplicationModel::Core::CoreApplication::GetCurrentView().TitleBar();
	bar.ExtendViewIntoTitleBar(true);
	bar.LayoutMetricsChanged([this](auto&&, auto&&) { Arrange(); });

	auto const settings = Settings();
	SetLook(static_cast<Look>(std::clamp(unbox_value_or<int32_t>(settings.TryLookup(L"look"), 0), 0, 2)), false);
	ShowStats(unbox_value_or<bool>(settings.TryLookup(L"stats"), false));
	ShowSource();
	LoadPlaces();
	ListPlaces();
	TurnCompass();
	Write();
}

// ---- the sheet ----

void Chrome::Arrange()
{
	double const width = m_root.ActualWidth(), height = m_root.ActualHeight();
	if (width <= 0 || height <= 0) return;
	// What the system's bars cover at each edge.
	auto const all = Window::Current().Bounds(), visible = ApplicationView::GetForCurrentView().VisibleBounds();
	auto const bar = Windows::ApplicationModel::Core::CoreApplication::GetCurrentView().TitleBar();
	double const left = std::max(0.f, visible.X - all.X), right = std::max(0.f, all.X + all.Width - visible.X - visible.Width);
	double const top = std::max<double>(std::max(0.f, visible.Y - all.Y), bar.Height()), bottom = std::max<double>(std::max(0.f, all.Y + all.Height - visible.Y - visible.Height), m_keyboard);

	m_wide = width >= 600 || width > height;
	auto const sheet = m_sheet.as<Border>();
	if (m_wide)
	{
		sheet.HorizontalAlignment(HorizontalAlignment::Left);
		sheet.VerticalAlignment(VerticalAlignment::Top);
		sheet.Width(std::min(340.0, width * 0.56));
		sheet.Margin({ left + 12, top + 8, 0, 0 });
		sheet.MaxHeight(std::max(100.0, height - top - bottom - 20));
		sheet.Padding({});
		sheet.CornerRadius({ 16, 16, 16, 16 });
		sheet.BorderThickness({ 1, 1, 1, 1 });
	}
	else
	{
		sheet.HorizontalAlignment(HorizontalAlignment::Stretch);
		sheet.VerticalAlignment(VerticalAlignment::Bottom);
		sheet.Width(std::nan(""));
		sheet.Margin({});
		sheet.MaxHeight(std::max(100.0, height - top - 72)); // the compass stays in sight
		sheet.Padding({ left, 0, right, bottom });
		sheet.CornerRadius({ 18, 18, 0, 0 });
		sheet.BorderThickness({ 0, 1, 0, 0 });
	}
	Find(L"Shade").Height(top > 0 ? top + 16 : 0); // keeps the clock and the window's buttons readable
	Find(L"Tools").Margin({ 0, top + 8, right + 12, 0 });
	Find(L"Zoom").Visibility(m_wide ? Visibility::Visible : Visibility::Collapsed);
	auto const stats = Find(L"Stats");
	stats.VerticalAlignment(m_wide ? VerticalAlignment::Bottom : VerticalAlignment::Top);
	stats.HorizontalAlignment(m_wide ? HorizontalAlignment::Right : HorizontalAlignment::Left);
	stats.Margin({ left + 12, top + 8, right + 12, bottom + 28 });
	if (m_sliding) m_sliding.Stop();
	m_sliding = nullptr;
	m_dragging = false;
	Rest();
}

void Chrome::Open(bool open)
{
	if (open == m_open || m_dragging) return;
	double from = m_slide.Y();
	if (open && m_content.Visibility() == Visibility::Collapsed)
	{
		double const closed = m_sheet.ActualHeight();
		m_content.Visibility(Visibility::Visible);
		m_sheet.UpdateLayout();
		m_hidden = m_sheet.ActualHeight() - closed;
		from = m_hidden;
	}
	else if (!open && m_sheet.ActualHeight() > 0) m_hidden = m_content.ActualHeight();
	Settle(open, from);
}

void Chrome::Settle(bool open, double from)
{
	crashlog::Write(open ? L"app: the sheet opens" : L"app: the sheet closes");
	m_open = open;
	if (!open && m_bar == Bar::Search) EndSearch();
	if (m_sliding) { m_sliding.Stop(); m_sliding = nullptr; }
	if (m_wide || !m_system.AnimationsEnabled()) { Rest(); return; }

	m_slide.Y(from);
	Animation::DoubleAnimation move;
	move.From(from);
	move.To(open ? 0 : m_hidden);
	move.Duration(DurationHelper::FromTimeSpan(std::chrono::milliseconds(260)));
	Animation::CubicEase ease;
	ease.EasingMode(Animation::EasingMode::EaseOut);
	move.EasingFunction(ease);
	Animation::Storyboard::SetTarget(move, m_slide);
	Animation::Storyboard::SetTargetProperty(move, L"Y");
	m_sliding = Animation::Storyboard();
	m_sliding.Children().Append(move);
	m_sliding.Completed([this, mine = make_weak(m_sliding)](auto&&, auto&&) {
		if (mine.get() != m_sliding) return; // another movement took over
		m_sliding.Stop();
		m_sliding = nullptr;
		Rest();
	});
	m_sliding.Begin();
}

// The sheet lies still: what is hidden is not laid out or drawn any more, and the map's credit stands clear of it.
void Chrome::Rest()
{
	m_slide.Y(0);
	m_content.Visibility(m_open ? Visibility::Visible : Visibility::Collapsed);
	Find<Shapes::Path>(L"Chevron").RenderTransformOrigin({ 0.5f, 0.5f });
	ScaleTransform flip;
	flip.ScaleY(m_open == m_wide ? 1 : -1);
	Find<Shapes::Path>(L"Chevron").RenderTransform(flip);
	if (!m_open) m_map.CreditMargin({ 0, 0, 0, m_wide ? 0 : m_sheet.ActualHeight() });
}

// ---- the map ----

void Chrome::TurnCompass()
{
	m_root.FindName(L"CompassTurn").as<RotateTransform>().Angle(-m_map.Bearing());
	m_root.FindName(L"CompassTilt").as<PlaneProjection>().RotationX(-m_map.Pitch());
}

void Chrome::Write()
{
	auto const v = Now();
	std::wstring title, subtitle;
	if (m_bar == Bar::Measure)
	{
		double meters = 0;
		for (size_t i = 2; i + 1 < m_line.size(); i += 2) meters += Meters(m_line[i - 2], m_line[i - 1], m_line[i], m_line[i + 1]);
		title = Length(meters);
		subtitle = L"Tap the map to add a point";
	}
	else if (m_spot)
	{
		title = NameOf(*m_spot);
		subtitle = m_spot->Kind.empty() ? L"Dropped pin" : m_spot->Name.empty() ? L"" : Kind(std::wstring(m_spot->Kind));
		auto const add = [&](std::wstring const& text) { subtitle += (subtitle.empty() ? L"" : L"  \u00B7  ") + text; };
		if (m_here) add(Length(Meters(m_here->first, m_here->second, m_spot->Latitude, m_spot->Longitude)) + L" away");
		if (!m_spot->Kind.empty()) add(Coordinates(m_spot->Latitude, m_spot->Longitude));
	}
	std::wstring const place(m_map.Place()), region(m_map.Region()), at = Coordinates(v.latitude, v.longitude);
	SetText(Find<TextBlock>(L"Title"), !title.empty() ? title : place.empty() ? at : place);
	SetText(Find<TextBlock>(L"Subtitle"), !title.empty() ? subtitle : place.empty() ? L"Middle of the map" : region.empty() ? at : region + L"  \u00B7  " + at);

	// The longest round distance that fits into 76 DIPs.
	double const meters = 40075016.686 * std::cos(v.latitude * 3.14159265358979 / 180) / (512 * std::exp2(v.zoom)), most = meters * 76;
	double const ten = std::pow(10, std::floor(std::log10(most)));
	double const length = ten * (most >= 5 * ten ? 5 : most >= 2 * ten ? 2 : 1);
	wchar_t text[40];
	if (length >= 1000) swprintf_s(text, L"%.0f km", length / 1000);
	else swprintf_s(text, L"%.0f m", length);
	SetText(Find<TextBlock>(L"ScaleText"), text);
	Find(L"ScaleBar").Width(std::round(length / meters));
}

void Chrome::ZoomBy(double step)
{
	auto v = Now();
	uint64_t const now = GetTickCount64();
	m_zoomGoal = std::clamp((now - m_zoomedAt < 400 ? m_zoomGoal : v.zoom) + step, 1.0, 20.0);
	m_zoomedAt = now;
	v.zoom = m_zoomGoal;
	Go(v);
}

// Back to north and flat; from there, into the tilted view.
void Chrome::NorthUp()
{
	auto v = Now();
	bool const plain = std::abs(v.bearing) < 0.5 && v.pitch < 0.5;
	v.bearing = 0;
	v.pitch = plain ? 50 : 0;
	Go(v);
}

void Chrome::Key(Windows::UI::Core::KeyEventArgs const& e)
{
	using Windows::System::VirtualKey;
	// Not while a dialog or the log is in front.
	if (Window::Current().Content() != m_root || VisualTreeHelper::GetOpenPopups(Window::Current()).Size()) return;
	bool const typing = Find<TextBox>(L"Query").FocusState() != FocusState::Unfocused;
	if (typing && e.VirtualKey() != VirtualKey::Escape) return;
	switch (e.VirtualKey())
	{
	case VirtualKey::Add: case static_cast<VirtualKey>(0xBB): ZoomBy(1); break;
	case VirtualKey::Subtract: case static_cast<VirtualKey>(0xBD): ZoomBy(-1); break;
	case VirtualKey::N: NorthUp(); break;
	case VirtualKey::Escape: Back(); break;
	default: return;
	}
	e.Handled(true);
}

bool Chrome::Back()
{
	if (m_open) Open(false); // ends a search as well
	else if (m_bar == Bar::Search) EndSearch();
	else if (m_bar == Bar::Measure || m_spot) Deselect();
	else if (m_map.Highlighted() != Cartograph::Maps::Highlight::None) Highlight(Cartograph::Maps::Highlight::None);
	else return false;
	return true;
}

// ---- finding places ----

void Chrome::ShowBar(Bar bar)
{
	m_bar = bar;
	auto const show = [this](wchar_t const* name, bool shown) { Find(name).Visibility(shown ? Visibility::Visible : Visibility::Collapsed); };
	show(L"ChipsBar", bar == Bar::Chips);
	show(L"SearchBar", bar == Bar::Search);
	show(L"SpotBar", bar == Bar::Spot);
	show(L"MeasureBar", bar == Bar::Measure);
	show(L"Results", bar == Bar::Search);
	show(L"Home", bar != Bar::Search);
}

void Chrome::Highlight(Cartograph::Maps::Highlight kind)
{
	using Cartograph::Maps::Highlight;
	m_map.Highlighted(kind);
	for (auto const& [name, own] : { std::pair{ L"ChipFood", Highlight::Food }, { L"ChipFuel", Highlight::Fuel }, { L"ChipStops", Highlight::Stops }, { L"ChipToilets", Highlight::Toilets } })
		Find<Primitives::ToggleButton>(name).IsChecked(own == kind);
	// Places are only in the tiles from zoom 14 on.
	// From here on the tiles hold all places: CARTO's a zoom later than OpenFreeMap's.
	double const nearby = m_map.CartoKey().empty() ? 14.1 : 15.1;
	if (auto v = Now(); kind != Highlight::None && v.zoom < nearby) { v.zoom = nearby; Go(v); }
}

void Chrome::Search(std::wstring const& text)
{
	m_results.clear();
	ShowBar(Bar::Search);
	auto const box = Find<TextBox>(L"Query");
	box.Text(text);
	box.SelectionStart(static_cast<int32_t>(text.size()));
	FindNames(text);
	Open(true);
	box.Focus(FocusState::Programmatic);
}

void Chrome::EndSearch()
{
	if (m_bar != Bar::Search) return;
	m_typing.Stop();
	ShowBar(m_spot ? Bar::Spot : Bar::Chips);
	Find<StackPanel>(L"Results").Children().Clear();
	Find<Button>(L"Toggle").Focus(FocusState::Programmatic); // sends the keyboard away
}

fire_and_forget Chrome::FindNames(std::wstring text)
{
	std::vector<Spot> found;
	// Coordinates are a place too.
	if (double latitude, longitude; swscanf_s(text.c_str(), L"%lf%*[, ]%lf", &latitude, &longitude) == 2 && std::abs(latitude) <= 85 && std::abs(longitude) <= 180)
		found.push_back({ L"", L"", latitude, longitude });
	else if (text.find_first_not_of(L' ') != text.npos)
	{
		try { for (auto const& s : co_await m_map.SearchAsync(text)) found.push_back(s); }
		catch (hresult_error const&) {} // already in the log
	}
	if (m_bar != Bar::Search || Find<TextBox>(L"Query").Text() != text) co_return; // there is a newer one
	m_results = std::move(found);

	auto const list = Find<StackPanel>(L"Results");
	list.Children().Clear();
	if (m_results.empty())
	{
		TextBlock none;
		none.Text(text.empty() ? L"Finds places on every map you have opened in the last 30 days, also offline." : L"Not on the maps you have opened so far. Move the map there once, then it can be found.");
		none.TextWrapping(TextWrapping::Wrap);
		none.FontSize(14);
		none.Opacity(0.7);
		none.Margin({ 0, 0, 0, 10 });
		list.Children().Append(none);
	}
	auto const v = Now();
	for (auto const& s : m_results)
	{
		TextBlock name, about;
		name.Text(NameOf(s));
		name.FontSize(15);
		name.TextTrimming(TextTrimming::CharacterEllipsis);
		double const away = m_here ? Meters(m_here->first, m_here->second, s.Latitude, s.Longitude) : Meters(v.latitude, v.longitude, s.Latitude, s.Longitude);
		about.Text((s.Kind.empty() ? L"Coordinates" : Kind(std::wstring(s.Kind))) + L"  \u00B7  " + Length(away) + (m_here ? L" away" : L" from here on the map"));
		about.FontSize(12.5);
		about.Opacity(0.7);
		about.TextTrimming(TextTrimming::CharacterEllipsis);
		StackPanel both;
		both.Children().Append(name);
		both.Children().Append(about);
		Button row;
		row.Style(m_root.Resources().Lookup(box_value(L"Flat")).as<Windows::UI::Xaml::Style>());
		row.Height(52);
		row.Margin({ -10, 0, -10, 0 });
		row.Padding({ 10, 0, 10, 0 });
		row.Content(both);
		row.Click([this, s](auto&&, auto&&) { Select(s, true); });
		list.Children().Append(row);
	}
}

void Chrome::Select(Spot const& spot, bool go)
{
	m_spot = spot;
	EndSearch();
	ShowBar(Bar::Spot);
	Find<Button>(L"SpotSave").Content(box_value(L"Save"));
	m_map.ShowPin(spot.Latitude, spot.Longitude);
	if (go)
	{
		m_map.IsFollowing(false);
		auto const v = Now();
		Go({ spot.Latitude, spot.Longitude, ZoomFor(spot.Kind), v.bearing, v.pitch });
	}
	Write();
	if (!m_wide) Open(false);
}

void Chrome::Deselect()
{
	m_spot.reset();
	m_line.clear();
	m_map.HidePin();
	m_map.ShowLine({});
	ShowBar(Bar::Chips);
	Write();
}

void Chrome::Measure(double latitude, double longitude)
{
	if (m_line.size() >= 200) return;
	m_line.push_back(latitude);
	m_line.push_back(longitude);
	crashlog::Write(L"app: measuring, points: " + std::to_wstring(m_line.size() / 2));
	ShowMeasured();
}

void Chrome::ShowMeasured()
{
	m_map.HidePin(); // it would cover the first point
	m_map.ShowLine(m_line);
	Write();
}

void Chrome::Share() { Windows::ApplicationModel::DataTransfer::DataTransferManager::ShowShareUI(); }

void Chrome::OpenGeo(std::wstring const& link)
{
	double latitude = 0, longitude = 0, zoom = 0;
	if (swscanf_s(link.c_str(), L"geo:%lf,%lf", &latitude, &longitude) != 2 || !(std::abs(latitude) <= 90 && std::abs(longitude) <= 180)) return;
	if (auto const z = link.find(L"z="); z != link.npos) swscanf_s(link.c_str() + z, L"z=%lf", &zoom);
	std::wstring label;
	if (auto const q = link.find(L"q="); q != link.npos)
	{
		std::wstring query = link.substr(q + 2, link.find(L'&', q) - q - 2);
		std::replace(query.begin(), query.end(), L'+', L' ');
		try { query = Windows::Foundation::Uri::UnescapeComponent(query); }
		catch (hresult_error const&) {}
		// Either "51.05,13.74(Name)" or something to search for.
		double a, b;
		if (swscanf_s(query.c_str(), L"%lf,%lf", &a, &b) == 2 && std::abs(a) <= 90 && std::abs(b) <= 180)
		{
			latitude = a;
			longitude = b;
			if (auto const open = query.find(L'('); open != query.npos) label = query.substr(open + 1, query.rfind(L')') - open - 1);
		}
		else if (latitude == 0 && longitude == 0) { Search(query); return; }
		else label = query;
	}
	Select({ hstring(label), L"", latitude, longitude }, true);
	if (zoom >= 1) Go({ latitude, longitude, std::min(zoom, 20.0), 0, 0 });
}

// ---- my location ----

// Off, following, off again; a map that was dragged away first comes back.
void Chrome::LocateClick()
{
	if (m_location.IsOn() && m_map.IsFollowing())
	{
		m_location.Stop();
		m_here.reset();
		m_map.IsFollowing(false);
		m_map.HideLocation();
		m_map.Heading(std::nan(""));
		Write();
	}
	else
	{
		m_map.IsFollowing(true);
		if (!m_location.IsOn()) m_location.Start();
	}
	ShowLocating();
}

void Chrome::ShowLocating() { Find(L"LocateFill").Opacity(!m_location.IsOn() ? 0 : m_map.IsFollowing() ? 1 : 0.35); }

fire_and_forget Chrome::TellRefused()
{
	TextBlock about;
	about.Text(L"Windows does not let Cartograph see where you are. Allow it in the settings, under Privacy and Location.");
	about.TextWrapping(TextWrapping::Wrap);
	ContentDialog dialog;
	dialog.RequestedTheme(m_root.RequestedTheme());
	dialog.Title(box_value(L"No location"));
	dialog.Content(about);
	dialog.PrimaryButtonText(L"Settings");
	dialog.SecondaryButtonText(L"Not now");
	try
	{
		if (co_await dialog.ShowAsync() == ContentDialogResult::Primary) co_await Windows::System::Launcher::LaunchUriAsync(Windows::Foundation::Uri(L"ms-settings:privacy-location"));
	}
	catch (hresult_error const&) {} // another dialog is open
}

// ---- places ----

void Chrome::AddPlace(std::wstring name, View const& view)
{
	std::replace(name.begin(), name.end(), L'\n', L' ');
	m_places.insert(m_places.begin(), { std::move(name), view });
	SavePlaces();
	ListPlaces();
	crashlog::Write(L"app: a place saved");
}

void Chrome::LoadPlaces()
{
	std::wstring const text(unbox_value_or<hstring>(Settings().TryLookup(L"places"), L""));
	for (size_t at = 0; at < text.size();)
	{
		size_t const end = std::min(text.find(L'\n', at), text.size()), tab = text.find(L'\t', at);
		Place p;
		if (tab < end && FromText(text.c_str() + at, p.view))
		{
			p.name = text.substr(tab + 1, end - tab - 1);
			m_places.push_back(std::move(p));
		}
		at = end + 1;
	}
}

void Chrome::SavePlaces()
{
	// One setting holds 8 KB, which is 4,000 letters.
	std::wstring text;
	size_t kept = 0;
	for (auto const& p : m_places)
	{
		auto const line = ToText(p.view) + L'\t' + p.name.substr(0, 80) + L'\n';
		if (text.size() + line.size() > 3900) break;
		text += line;
		++kept;
	}
	m_places.resize(kept);
	Settings().Insert(L"places", box_value(text));
}

void Chrome::ListPlaces()
{
	auto const row = Find<StackPanel>(L"Places");
	row.Children().Clear();
	for (size_t i = 0; i < m_places.size(); ++i)
	{
		Button b;
		b.Style(m_root.Resources().Lookup(box_value(L"PlaceButton")).as<Windows::UI::Xaml::Style>());
		b.Content(box_value(m_places[i].name));
		b.Click([this, view = m_places[i].view](auto&&, auto&&) {
			m_map.IsFollowing(false);
			Go(view);
			if (!m_wide) Open(false);
		});
		auto const menu = [this, i, b = make_weak(b)] {
			MenuFlyoutItem remove;
			remove.Text(L"Remove");
			remove.Click([this, i](auto&&, auto&&) {
				if (i < m_places.size()) m_places.erase(m_places.begin() + i);
				SavePlaces();
				ListPlaces();
			});
			MenuFlyout flyout;
			flyout.Items().Append(remove);
			if (auto const button = b.get()) flyout.ShowAt(button);
		};
		b.RightTapped([menu](auto&&, auto&&) { menu(); }); // also when a finger is held
		row.Children().Append(b);
	}
	Find(L"NoPlaces").Visibility(m_places.empty() ? Visibility::Visible : Visibility::Collapsed);
	Find(L"PlacesRow").Visibility(m_places.empty() ? Visibility::Collapsed : Visibility::Visible);
}

// ---- settings ----

void Chrome::SetLook(Look look, bool remember)
{
	m_look = look;
	if (remember) Settings().Insert(L"look", box_value(static_cast<int32_t>(look)));
	Find<RadioButton>(look == Look::System ? L"LookSystem" : look == Look::Light ? L"LookLight" : L"LookDark").IsChecked(true);
	ApplyLook();
}

void Chrome::ApplyLook()
{
	bool const dark = m_look == Look::System ? m_system.GetColorValue(Windows::UI::ViewManagement::UIColorType::Background).R < 128 : m_look == Look::Dark;
	m_map.IsDark(dark);
	m_root.RequestedTheme(dark ? ElementTheme::Dark : ElementTheme::Light);
	Color const ink = dark ? Color{ 255, 232, 234, 237 } : Color{ 255, 35, 39, 44 }, clear{ 0, 0, 0, 0 };
	auto const bar = ApplicationView::GetForCurrentView().TitleBar();
	bar.ButtonBackgroundColor(clear);
	bar.ButtonInactiveBackgroundColor(clear);
	bar.ButtonForegroundColor(ink);
	bar.ButtonInactiveForegroundColor(ink);
	bar.ButtonHoverForegroundColor(ink);
	bar.ButtonHoverBackgroundColor(Color{ 40, ink.R, ink.G, ink.B });
	bar.ButtonPressedForegroundColor(ink);
	bar.ButtonPressedBackgroundColor(Color{ 80, ink.R, ink.G, ink.B });
	ColorStatusBar(ink);
}

void Chrome::ShowSource() { Find<TextBlock>(L"Source").Text(m_map.CartoKey().empty() ? L"OpenFreeMap, add a CARTO key" : L"CARTO, with your key"); }

void Chrome::ShowStats(bool show)
{
	m_showStats = show;
	Find(L"Stats").Visibility(show ? Visibility::Visible : Visibility::Collapsed);
	Find<TextBlock>(L"StatsState").Text(show ? L"Shown" : L"Hidden");
	if (show || m_logStats) { Tick(); m_ticking.Start(); }
	else m_ticking.Stop();
}

void Chrome::Tick()
{
	auto const text = m_map.Diagnostics();
	auto const block = Find<TextBlock>(L"StatsText");
	if (text == block.Text()) return;
	block.Text(text);
	if (!m_logStats) return;
	std::wstring line(L"stats: " + text);
	std::replace(line.begin(), line.end(), L'\n', L';');
	crashlog::Write(line);
}

bool Chrome::LastView(View& view)
{
	auto const text = unbox_value_or<hstring>(Settings().TryLookup(L"view"), L"");
	View v{};
	if (!FromText(text.c_str(), v)) return false;
	view = v;
	return true;
}

void Chrome::SaveView() const { Settings().Insert(L"view", box_value(ToText(Now()))); }
