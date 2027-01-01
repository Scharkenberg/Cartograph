#include "Chrome.h"
#include "ChromeXaml.h"
#include "CrashLog.h"
#include <algorithm>
#include <cmath>
#include <cwchar>
#include <winrt/Windows.ApplicationModel.Core.h>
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
		if (!m_writing.IsEnabled()) m_writing.Start();
	});
	m_ticking.Interval(std::chrono::seconds(1));
	m_ticking.Tick([this](auto&&, auto&&) { Tick(); });

	Find<Button>(L"Save").Click([this](auto&&, auto&&) {
		auto name = m_map.Place();
		for (auto const& p : m_places) if (p.name == name) { name = L""; break; } // a second view of the same place goes by its position
		auto const v = Now();
		m_places.insert(m_places.begin(), { name.empty() ? Coordinates(v.latitude, v.longitude) : std::wstring(name), v });
		SavePlaces();
		ListPlaces();
		crashlog::Write(L"app: a place saved");
	});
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
	double const top = std::max<double>(std::max(0.f, visible.Y - all.Y), bar.Height()), bottom = std::max(0.f, all.Y + all.Height - visible.Y - visible.Height);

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
	std::wstring const place(m_map.Place()), region(m_map.Region()), at = Coordinates(v.latitude, v.longitude);
	SetText(Find<TextBlock>(L"Title"), place.empty() ? at : place);
	SetText(Find<TextBlock>(L"Subtitle"), place.empty() ? L"Middle of the map" : region.empty() ? at : region + L"  \u00B7  " + at);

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
	switch (e.VirtualKey())
	{
	case VirtualKey::Add: case static_cast<VirtualKey>(0xBB): ZoomBy(1); break;
	case VirtualKey::Subtract: case static_cast<VirtualKey>(0xBD): ZoomBy(-1); break;
	case VirtualKey::N: NorthUp(); break;
	case VirtualKey::Escape: Open(false); break;
	default: return;
	}
	e.Handled(true);
}

// ---- places ----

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
