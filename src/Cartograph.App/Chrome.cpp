#include "Chrome.h"
#include "ChromeXaml.h"
#include "CrashLog.h"
#include "Kinds.h"
#include "Online.h"
#include "Points.h"
#include "Signs.h"
#include "StartTiles.h"
#include <algorithm>
#include <cmath>
#include <cwchar>
#include <cwctype>
#include <dwrite.h>
#include <map>
#include <winrt/Windows.ApplicationModel.h>
#include <winrt/Windows.ApplicationModel.Core.h>
#include <winrt/Windows.ApplicationModel.DataTransfer.h>
#include <winrt/Windows.Foundation.Metadata.h>
#include <winrt/Windows.Globalization.DateTimeFormatting.h>
#include <winrt/Windows.Storage.h>
#include <winrt/Windows.Storage.Streams.h>
#include <winrt/Windows.Storage.Pickers.h>
#include <winrt/Windows.System.h>
#include <winrt/Windows.UI.h>
#include <winrt/Windows.UI.Core.h>
#include <winrt/Windows.UI.Composition.h>
#include <winrt/Windows.UI.StartScreen.h>
#include <winrt/Windows.UI.Text.h>
#include <winrt/Windows.UI.Xaml.Hosting.h>
#include <winrt/Windows.UI.Xaml.Automation.h>
#include <winrt/Windows.UI.Xaml.Controls.Primitives.h>
#include <winrt/Windows.UI.Xaml.Input.h>
#include <winrt/Windows.UI.Xaml.Markup.h>
#include <winrt/Windows.UI.Xaml.Media.Animation.h>
#include <winrt/Windows.UI.Xaml.Shapes.h>
#include <winrt/Windows.UI.Xaml.Media.Imaging.h>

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
	constexpr wchar_t const* clears[]{ L"ClearNone", L"ClearSome", L"ClearMost" };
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

	std::wstring Coordinates(double latitude, double longitude)
	{
		wchar_t text[80];
		swprintf_s(text, L"%.5f\u00B0 %lc, %.5f\u00B0 %lc", std::abs(latitude), latitude < 0 ? L'S' : L'N', std::abs(longitude), longitude < 0 ? L'W' : L'E');
		return text;
	}

	// Of its tile on Start; a dot and digits are all that is allowed in it.
	std::wstring TileId(Spot const& spot)
	{
		wchar_t text[40];
		swprintf_s(text, L"%.4f.%.4f", spot.Latitude + 90, spot.Longitude + 180);
		return text;
	}

	constexpr double Detours[]{ 200, 500, 1000, 2000, 5000, 10000, 20000, 50000 }; // meters, for the steps of the slider
	std::wstring Megabytes(uint64_t bytes)
	{
		wchar_t text[24];
		double const size = static_cast<double>(static_cast<int64_t>(bytes)) / 1e6;
		swprintf_s(text, size < 9.95 ? L"%.1f MB" : L"%.0f MB", size);
		return text;
	}

	std::wstring DetourText(double step)
	{
		int const meters = int(Detours[size_t(step)]);
		return L"Detour \u2264 " + (meters < 1000 ? std::to_wstring(meters) + L" m" : std::to_wstring(meters / 1000) + L" km");
	}

	// The first of several, which are kept apart by semicolons.
	std::wstring First(hstring const& text)
	{
		std::wstring const all(text);
		return all.substr(0, all.find(L';'));
	}

	void Launch(std::wstring const& link)
	{
		try { Windows::System::Launcher::LaunchUriAsync(Windows::Foundation::Uri(link)); }
		catch (hresult_error const&) {} // not a link; already in the log
	}

	// An icon that Windows' font lacks shows as a box, so the log says which.
	void CheckIcons(std::wstring_view xaml)
	{
		std::wstring icons = L"\uE81C\uE774\uE8C7\uE946\uE716\uE715\uE82D\uE73E\uE734\uE735\uE738\uE769\uE768\uE895\uE74D\uE896\uE81D\uE74F\uE767\uE70D\uE70E\uE76C";
		for (size_t i = 0; (i = xaml.find(L"&#x", i)) != std::wstring_view::npos; i += 3)
			if (auto const c = static_cast<wchar_t>(std::wcstoul(std::wstring(xaml.substr(i + 3, 4)).c_str(), nullptr, 16)); c >= 0xE700 && c < 0xF000) icons += c;
		com_ptr<IDWriteFactory> factory;
		com_ptr<IDWriteFontCollection> fonts;
		com_ptr<IDWriteFontFamily> family;
		com_ptr<IDWriteFont> font;
		UINT32 index = 0;
		BOOL found = FALSE;
		if (FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory), reinterpret_cast<IUnknown**>(factory.put()))) || FAILED(factory->GetSystemFontCollection(fonts.put()))
			|| FAILED(fonts->FindFamilyName(L"Segoe MDL2 Assets", &index, &found)) || !found || FAILED(fonts->GetFontFamily(index, family.put())) || FAILED(family->GetFont(0, font.put())))
		{
			crashlog::Write(L"app: no icon font");
			return;
		}
		std::wstring missing;
		for (wchar_t const c : icons)
			if (BOOL has = FALSE; SUCCEEDED(font->HasCharacter(c, &has)) && !has) { wchar_t code[8]; swprintf_s(code, L" %04X", c); if (missing.find(code) == std::wstring::npos) missing += code; }
		crashlog::Write(missing.empty() ? L"app: the font has all icons" : (L"app: icons missing in the font:" + missing).c_str());
	}

	std::wstring NameOf(Spot const& s) { return !s.Name.empty() ? std::wstring(s.Name) : s.Kind.empty() ? Coordinates(s.Latitude, s.Longitude) : Kind(std::wstring(s.Kind)); }

	// Which keyboard a phone shows.
	InputScope ScopeOf(InputScopeNameValue value)
	{
		InputScope scope;
		scope.Names().Append(InputScopeName(value));
		return scope;
	}

	bool IsHere(std::optional<Spot> const& s) { return s && s->Kind == L"here"; }

	// How close a place wants to be seen.
	double ZoomFor(std::wstring_view kind)
	{
		for (auto const& [name, zoom] : { std::pair{ L"country", 5.0 }, { L"state", 7.0 }, { L"province", 9.0 }, { L"region", 8.0 }, { L"county", 9.0 }, { L"municipality", 12.0 }, { L"island", 11.0 }, { L"hamlet", 15.0 }, { L"city", 12.0 }, { L"town", 13.0 }, { L"village", 14.0 }, { L"suburb", 14.0 }, { L"neighborhood", 15.0 }, { L"water", 14.0 }, { L"road", 16.0 } })
			if (kind == name) return zoom;
		return 17;
	}

	std::wstring ToText(View const& v)
	{
		wchar_t text[120];
		swprintf_s(text, L"%.6f,%.6f,%.2f,%.1f,%.1f", v.latitude, v.longitude, v.zoom, v.bearing, v.pitch);
		return text;
	}

	bool Same(double a, double b) { return std::abs(a - b) < 3e-6; } // places are kept with six digits

	bool FromText(wchar_t const* text, View& v) { return swscanf_s(text, L"%lf,%lf,%lf,%lf,%lf", &v.latitude, &v.longitude, &v.zoom, &v.bearing, &v.pitch) == 5; }

	// A panel comes in softly, unless Windows is told not to animate.
	void Appear(UIElement const& panel)
	{
		if (!Windows::UI::ViewManagement::UISettings().AnimationsEnabled()) return;
		Animation::DoubleAnimation fade;
		fade.From(0.0);
		fade.To(1.0);
		fade.Duration(DurationHelper::FromTimeSpan(std::chrono::milliseconds(120)));
		Animation::Storyboard::SetTarget(fade, panel);
		Animation::Storyboard::SetTargetProperty(fade, L"Opacity");
		Animation::Storyboard story;
		story.Children().Append(fade);
		story.Begin();
	}

	// A line in place of a list.
	TextBlock Said(wchar_t const* words)
	{
		TextBlock block;
		block.Text(words);
		block.TextWrapping(TextWrapping::Wrap);
		block.FontSize(13);
		block.Opacity(0.7);
		block.Margin({ 14, 8, 14, 8 });
		return block;
	}
}

Chrome::Chrome(Cartograph::Maps::MapView map, bool logStats) : m_map(std::move(map)), m_root(Markup::XamlReader::Load(ChromeXaml).as<Grid>()), m_drive(m_map, m_root, m_location), m_tracks(m_map, m_root, m_location), m_logStats(logStats)
{
	m_sheet = Find(L"Sheet");
	Find<Grid>(L"MapHost").Children().Append(m_map);

	m_root.SizeChanged([this](auto&&, auto&&) {
		Arrange();
		if (m_bar == Bar::Home && m_map.Highlighted() != Cartograph::Maps::Highlight::None) { m_nearing.Stop(); m_nearing.Start(); } // other places are in view
	});
	// The names of the map's makers and the scale stand clear of the sheet.
	m_sheet.SizeChanged([this](auto&&, auto&&) { Clear(); });
	CheckIcons(ChromeXaml);
	m_root.LayoutUpdated([this](auto&&, auto&&) { CastShadows(); });

	// The compass is also a handle: a mouse has no other way to turn and tilt the map.
	auto const compass = Find(L"Compass");
	compass.Tapped([this](auto&&, auto&&) { if (m_bar == Bar::Drive) m_drive.SwitchNorth(); else NorthUp(); });
	compass.ManipulationDelta([this](auto&&, ManipulationDeltaRoutedEventArgs const& e) {
		if (m_bar == Bar::Drive) return;
		auto const v = Now();
		m_map.SetView(v.latitude, v.longitude, v.zoom, v.bearing + e.Delta().Translation.X * 0.8, std::clamp(v.pitch - e.Delta().Translation.Y * 0.5, 0.0, 60.0));
	});
	Find<Button>(L"ZoomIn").Click([this](auto&&, auto&&) { ZoomBy(1); });
	Find<Button>(L"ZoomOut").Click([this](auto&&, auto&&) { ZoomBy(-1); });
	Window::Current().CoreWindow().KeyDown([this](auto&&, Windows::UI::Core::KeyEventArgs const& e) { Key(e); });

	// The compass turns with the map; text waits a moment, so that a moving map does not lay out text with every frame.
	m_writing.Interval(std::chrono::milliseconds(120));
	m_writing.Tick([this](auto&&, auto&&) { m_writing.Stop(); Write(true); });
	m_map.ViewChanged([this](auto&&, auto&&) {
		TurnCompass();
		ShowLocating();
		if (!m_writing.IsEnabled()) m_writing.Start();
	});
	m_pricing.Interval(std::chrono::milliseconds(1200));
	m_pricing.Tick([this](auto&&, auto&&) { m_pricing.Stop(); WantPrices(); });
	m_nearing.Interval(std::chrono::milliseconds(300));
	m_nearing.Tick([this](auto&&, auto&&) { m_nearing.Stop(); FindNear(); });
	m_prices.changed = [this] { WritePrices(); };
	Find<ScrollViewer>(L"NearScroll").ViewChanged([this](auto&&, auto&&) {
		auto const scroll = Find<ScrollViewer>(L"NearScroll");
		if (m_nearRowsMost >= m_near.size() || Find<StackPanel>(L"NearList").Children().Size() < m_nearRowsMost || scroll.VerticalOffset() < scroll.ScrollableHeight() - 120) return;
		m_nearRowsMost += 50;
		ListNear(false);
	});
	m_ticking.Interval(std::chrono::seconds(1));
	m_ticking.Tick([this](auto&&, auto&&) { Tick(); });

	using Cartograph::Maps::Highlight;
	MakeFilters();

	// The search runs a moment after the last letter.
	Find<Button>(L"SearchOpen").Click([this](auto&&, auto&&) { Search(L""); });
	Find<Button>(L"SearchClose").Click([this](auto&&, auto&&) { EndSearch(); });
	m_typing.Interval(std::chrono::milliseconds(150));
	m_typing.Tick([this](auto&&, auto&&) { m_typing.Stop(); m_typing.Interval(std::chrono::milliseconds(150)); if (m_bar == Bar::Along) { FindAlong(); return; } if (m_bar == Bar::Aim) { NameAim(); return; } FindNames(std::wstring(Find<TextBox>(L"Query").Text())); });
	Find<TextBox>(L"Query").TextChanged([this](auto&&, auto&&) {
		Find(L"QueryClear").Visibility(Find<TextBox>(L"Query").Text().empty() ? Visibility::Collapsed : Visibility::Visible);
		m_picksFirst = false;
		m_typing.Stop();
		if (m_bar == Bar::Search) m_typing.Start();
	});
	Find<Button>(L"QueryClear").Click([this](auto&&, auto&&) {
		auto const box = Find<TextBox>(L"Query");
		box.Text(L"");
		box.Focus(FocusState::Programmatic);
	});
	Find<TextBox>(L"Query").KeyDown([this](auto&&, KeyRoutedEventArgs const& e) {
		if (e.Key() == Windows::System::VirtualKey::Enter && PickFirst()) e.Handled(true);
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
		else if (m_bar == Bar::Area || m_bar == Bar::Drive) return;
		else if (m_bar == Bar::Layers) Back();
		else if (m_bar == Bar::Aim) { m_aimed = s.Kind.empty() ? std::optional<Spot>() : s; auto const v = Now(); Go({ s.Latitude, s.Longitude, v.zoom, v.bearing, v.pitch }); }
		else if (m_bar == Bar::Search && m_pick != Pick::Nothing && s.Kind.empty()) Aim(s);
		else if (m_bar == Bar::Route || m_bar == Bar::Along) { if (!s.Kind.empty() || (m_bar == Bar::Route && !(m_from && m_to))) ShowSpot(s); }
		else if (!s.Kind.empty()) { crashlog::Write(L"app: a place tapped"); Select(s, false); }
		// The user's own dot: to tell others where that is, or to remember it.
		else if (m_here && m_location.IsOn() && Meters(s.Latitude, s.Longitude, m_here->first, m_here->second) < 24 * Across() / std::hypot(m_root.ActualWidth(), m_root.ActualHeight())) Select({ L"", L"", m_here->first, m_here->second }, false);
		else if (m_spot) Deselect();
	});
	m_map.SpotHeld([this](auto&&, Spot s) {
		if (m_bar == Bar::Measure) { Measure(s.Latitude, s.Longitude); return; }
		if (m_bar == Bar::Area || m_bar == Bar::Layers || m_bar == Bar::Drive || m_bar == Bar::Aim) return;
		if (m_bar == Bar::Search && m_pick != Pick::Nothing) { Aim(s); return; }
		crashlog::Write(L"app: a pin dropped");
		if (m_bar == Bar::Route || m_bar == Bar::Along) { ShowSpot(s); return; }
		Select(s, false);
	});
	Find<Button>(L"SpotSave").Click([this](auto&&, auto&&) {
		if (!m_spot) return;
		if (auto const at = Saved(*m_spot); at != m_places.end()) m_places.erase(at);
		else
		{
			auto const v = Now();
			m_places.insert(m_places.begin(), { *m_spot, { m_spot->Latitude, m_spot->Longitude, std::max(v.zoom, ZoomFor(m_spot->Kind)), v.bearing, v.pitch } });
			crashlog::Write(L"app: a place saved");
		}
		SavePlaces();
		OrderActions();
	});
	Find<Button>(L"SpotRename").Click([this](auto&&, auto&&) {
		auto const box = Find<TextBox>(L"SpotNameBox");
		box.Text(Find<TextBlock>(L"SpotName").Text());
		Find(L"SpotName").Visibility(Visibility::Collapsed);
		box.Visibility(Visibility::Visible);
		Find(L"SpotDaily").Visibility(Visibility::Visible);
		box.Focus(FocusState::Programmatic);
		box.SelectAll();
	});
	Find<TextBox>(L"SpotNameBox").KeyDown([this](auto&&, KeyRoutedEventArgs const& e) {
		if (e.Key() != Windows::System::VirtualKey::Enter) return;
		e.Handled(true);
		Find<Button>(L"SpotRename").Focus(FocusState::Programmatic);
	});
	for (auto const& [button, name] : { std::pair{ L"SpotHome", L"Home" }, { L"SpotWork", L"Work" }, { L"SpotCar", L"My car" } })
		Find<Button>(button).Click([this, name](auto&&, auto&&) { Find<TextBox>(L"SpotNameBox").Text(name); Rename(); });
	Find<TextBox>(L"SpotNameBox").LostFocus([this](auto&&, auto&&) { Rename(); });
	Find<Button>(L"SpotPhone").Click([this](auto&&, auto&&) {
		std::wstring number = L"tel:";
		for (wchar_t const c : First(m_details.Phone)) if ((c >= L'0' && c <= L'9') || c == L'+') number += c;
		Launch(number);
	});
	Find<Button>(L"SpotWeb").Click([this](auto&&, auto&&) {
		// Anyone can write into OpenStreetMap, so nothing but a web page is opened.
		auto const link = First(m_details.Website);
		Launch(link.starts_with(L"http://") || link.starts_with(L"https://") ? link : L"https://" + link);
	});
	Find<Button>(L"SpotCopy").Click([this](auto&&, auto&&) {
		if (!m_spot) return;
		try
		{
			Windows::ApplicationModel::DataTransfer::DataPackage package;
			wchar_t text[60];
			swprintf_s(text, L"%.5f, %.5f", m_spot->Latitude, m_spot->Longitude); // as other maps read it
			package.SetText(text);
			Windows::ApplicationModel::DataTransfer::Clipboard::SetContent(package);
			Find<TextBlock>(L"SpotCopied").Text(L"\uE73E"); // a check mark
		}
		catch (hresult_error const&) {} // already in the log
	});
	Find<Button>(L"SpotShare").Click([this](auto&&, auto&&) { Share(); });
	Find<Button>(L"SpotPin").Click([this](auto&&, auto&&) { PinToStart(); });
	Find<Button>(L"SpotMeasure").Click([this](auto&&, auto&&) { StartMeasure(); });
	Find<Button>(L"SpotWhere").Click([this](auto&&, auto&&) {
		auto const at = Find(L"SpotCopy");
		at.Visibility(at.Visibility() == Visibility::Visible ? Visibility::Collapsed : Visibility::Visible);
	});
	Find<Button>(L"SpotRoute").Click([this](auto&&, auto&&) { if (m_below) Take(Pick::To); else StartRoute({}, m_spot); });
	Find<Button>(L"SpotFrom").Click([this](auto&&, auto&&) { if (m_below) Take(Pick::From); else StartRoute(m_spot, {}); });
	Find<Button>(L"SpotStop").Click([this](auto&&, auto&&) { Take(Pick::Via); });
	Find<Button>(L"AimCancel").Click([this](auto&&, auto&&) { Back(); });
	Find<Button>(L"AimDone").Click([this](auto&&, auto&&) {
		auto const v = Now();
		// A place keeps its name; any other point stays exactly where it is.
		bool const same = m_aimed && Meters(m_aimed->Latitude, m_aimed->Longitude, v.latitude, v.longitude) < 2;
		Select(same ? Spot(*m_aimed) : Spot{ L"", L"", v.latitude, v.longitude }, false);
	});
	Find<Button>(L"RouteOpen").Click([this](auto&&, auto&&) { StartRoute({}, {}); });
	Find<Button>(L"RouteFromHere").Click([this](auto&&, auto&&) { UseHere(Pick::From); });
	Find<Button>(L"RouteToHere").Click([this](auto&&, auto&&) { UseHere(Pick::To); });
	Find<Button>(L"QueryHere").Click([this](auto&&, auto&&) { UseHere(m_pick); });
	Find<Button>(L"RouteClose").Click([this](auto&&, auto&&) { EndRoute(); });
	Find<Button>(L"RouteFrom").Click([this](auto&&, auto&&) { FindWhere(Pick::From); });
	Find<Button>(L"RouteTo").Click([this](auto&&, auto&&) { FindWhere(Pick::To); });
	Find<Button>(L"RouteAdd").Click([this](auto&&, auto&&) { FindWhere(Pick::Via); });
	Find<Button>(L"RouteAlong").Click([this](auto&&, auto&&) { SearchAlong(m_along); });
	Find<Primitives::ToggleButton>(L"RouteTurns").Click([this](auto&&, auto&&) {
		ListRoutes();
		ListSteps();
		Find<ScrollViewer>(L"RouteScroll").ChangeView(nullptr, 0.0, nullptr, true);
	});
	Find<Button>(L"RouteGo").Click([this](auto&&, auto&&) { StartDrive(); });
	m_drive.ended = [this] { EndDrive(); };
	m_drive.search = [this] {
		EndDrive();
		m_pausing = true;
		Find<TextBox>(L"AlongQuery").Text(L"");
		if (m_route) SearchAlong(Cartograph::Maps::Highlight::None); // else once the way from here is found
	};
	m_drive.live = [this] {
		if (IsHere(m_to)) return;
		EndDrive();
		m_from = Spot{ L"My location", L"here", 0, 0 };
		FindRoute(true);
	};
	Find<Button>(L"SimulateRow").Click([this](auto&&, auto&&) { ShowSettings(false); Simulate(); });
	m_drive.overview = [this](Cartograph::Maps::Route const& r) { m_map.IsFollowing(false); Show(r.South(), r.West(), r.North(), r.East()); };
	m_drive.resized = [this] { Arrange(); ColorBars(); };
	m_drive.night = [this](bool dark) { m_night = dark; ApplyLook(); };
	m_map.RouteTapped([this](auto&&, uint32_t index) { if (m_bar == Bar::Spot && m_below == Bar::Route) LeaveSpot(); if (m_bar == Bar::Route) Choose(index); });
	Find<ScrollViewer>(L"AlongScroll").ViewChanged([this](Windows::Foundation::IInspectable const& sender, auto&&) {
		auto const scroll = sender.as<ScrollViewer>();
		if (m_bar == Bar::Along && scroll.VerticalOffset() > scroll.ScrollableHeight() - 400) ListFound();
	});
	Find<Button>(L"AlongClose").Click([this](auto&&, auto&&) { Back(); });
	Find<TextBox>(L"AlongQuery").TextChanged([this](auto&&, auto&&) { m_typing.Stop(); if (m_bar == Bar::Along) m_typing.Start(); });
	auto const detour = Find<Slider>(L"Detour");
	detour.ValueChanged([this](auto&&, Primitives::RangeBaseValueChangedEventArgs const& e) {
		SetText(Find<TextBlock>(L"DetourText"), DetourText(e.NewValue()));
		if (m_settingDetour) return;
		Settings().Insert(L"detour" + to_hstring(static_cast<int32_t>(m_mode)), box_value(static_cast<int32_t>(e.NewValue())));
		m_typing.Stop();
		m_typing.Interval(std::chrono::milliseconds(400));
		if (m_bar == Bar::Along) m_typing.Start(); // once the finger rests
	});
	SetText(Find<TextBlock>(L"DetourText"), DetourText(detour.Value()));
	Find<Button>(L"RouteSwap").Click([this](auto&&, auto&&) {
		std::swap(m_from, m_to);
		std::reverse(m_vias.begin(), m_vias.end());
		FindRoute();
	});
	using Cartograph::Maps::RouteMode;
	for (auto const& [name, mode] : { std::pair{ L"ByCar", RouteMode::Car }, { L"ByBike", RouteMode::Bike }, { L"OnFoot", RouteMode::Foot } })
		Find<Primitives::ToggleButton>(name).Click([this, mode = mode](auto&&, auto&&) {
			SetMode(mode);
			Settings().Insert(L"mode", box_value(static_cast<int32_t>(mode)));
			ShowAvoid(Find<Primitives::ToggleButton>(L"RouteAvoid").IsChecked().Value());
			FindRoute();
		});
	Find<Primitives::ToggleButton>(L"RouteAvoid").Click([this](auto&&, auto&&) { ShowAvoid(Find<Primitives::ToggleButton>(L"RouteAvoid").IsChecked().Value()); });
	Find<Button>(L"AvoidKeep").Click([this](auto&&, auto&&) { KeepOptions(m_mode, Options()); WriteAvoid(); });
	m_avoiding.Interval(std::chrono::milliseconds(400));
	m_avoiding.Tick([this](auto&&, auto&&) { m_avoiding.Stop(); if (m_bar == Bar::Route) FindRoute(); });
	for (auto const& [name, mode] : { std::pair{ L"KeptCar", RouteMode::Car }, { L"KeptBike", RouteMode::Bike }, { L"KeptFoot", RouteMode::Foot } })
		Find<Primitives::ToggleButton>(name).Click([this, mode = mode](auto&&, auto&&) { ShowKept(mode); });
	m_mode = static_cast<RouteMode>(std::clamp(unbox_value_or<int32_t>(Settings().TryLookup(L"mode"), 0), 0, 2));
	StartTrips();
	Find<Button>(L"SpotClose").Click([this](auto&&, auto&&) { Deselect(); });
	Find<Button>(L"MeasureUndo").Click([this](auto&&, auto&&) {
		if (m_line.size() > 2) m_line.resize(m_line.size() - 2);
		ShowMeasured();
	});
	Find<Button>(L"MeasureDone").Click([this](auto&&, auto&&) { Deselect(); });
	Windows::ApplicationModel::DataTransfer::DataTransferManager::GetForCurrentView().DataRequested([this](auto&&, Windows::ApplicationModel::DataTransfer::DataRequestedEventArgs const& e) {
		if (m_bar == Bar::Tracks) { m_tracks.Share(e.Request()); return; }
		if (!m_spot) return;
		wchar_t links[200];
		swprintf_s(links, L"https://www.openstreetmap.org/?mlat=%.5f&mlon=%.5f#map=17/%.5f/%.5f\ngeo:%.5f,%.5f", m_spot->Latitude, m_spot->Longitude, m_spot->Latitude, m_spot->Longitude, m_spot->Latitude, m_spot->Longitude);
		auto const data = e.Request().Data();
		data.Properties().Title(NameOf(*m_spot));
		data.SetText(NameOf(*m_spot) + L"\n" + links);
	});

	Find<Button>(L"TracksOpen").Click([this](auto&&, auto&&) { m_tracks.entered(); });
	m_tracks.entered = [this] {
		if (m_drive.IsOn()) EndDrive();
		ShowSettings(false);
		m_pick = Pick::Nothing;
		if (m_bar == Bar::Route || m_bar == Bar::Along || m_below) { m_spot.reset(); EndRoute(); }
		else if (m_spot || m_bar == Bar::Measure) Deselect();
		ShowBar(Bar::Tracks);
	};
	m_tracks.left = [this] { ShowBar(Bar::Home); };
	m_tracks.keep = [this](std::vector<Spot> const& places) {
		for (auto const& s : places) if (Saved(s) == m_places.end()) m_places.push_back({ s, { s.Latitude, s.Longitude, ZoomFor(s.Kind), 0, 0 } });
		SavePlaces();
	};
	m_tracks.fit = [this](double south, double west, double north, double east) { m_sheet.UpdateLayout(); Show(south, west, north, east); };
	Find<Button>(L"Locate").Click([this](auto&&, auto&&) { LocateClick(); });
	m_location.moved = [this](double latitude, double longitude, double accuracy) {
		bool const first = !m_here || (m_rough && accuracy <= 150); // a radio mast comes before the satellites
		m_here = { latitude, longitude };
		m_rough = accuracy > 150;
		m_tracks.Moved(latitude, longitude, accuracy, m_location.Altitude());
		if (m_drive.IsOn()) { m_drive.Moved(latitude, longitude, accuracy); return; }
		m_map.ShowLocation(latitude, longitude, accuracy);
		Write();
		if (first && m_bar == Bar::Route && (IsHere(m_from) || IsHere(m_to))) FindRoute(m_goLive); // it was waiting for this
	};
	m_location.turned = [this](double degrees) { if (m_drive.IsOn()) m_drive.Turned(degrees); else m_map.Heading(degrees); };
	m_location.refused = [this] {
		if (m_drive.IsOn()) EndDrive();
		m_tracks.Stop();
		m_here.reset();
		m_map.IsFollowing(false);
		m_map.HideLocation();
		ShowLocating();
		if (IsHere(m_from)) m_from.reset();
		if (IsHere(m_to)) m_to.reset();
		if (m_bar == Bar::Route) FindRoute();
		TellRefused();
	};
	Window::Current().VisibilityChanged([this](auto&&, Windows::UI::Core::VisibilityChangedEventArgs const& e) {
		m_location.SetVisible(e.Visible());
		m_drive.SetVisible(e.Visible());
		m_tracks.SetVisible(e.Visible());
		if (!e.Visible()) return;
		if (m_departing.IsEnabled()) FindDepartures(); // what it shows is from before
		RenewTrips();
		if (TilesAreOld()) WriteTiles();
	});
	for (auto const& [name, look] : { std::pair{ L"LookSystem", Look::System }, { L"LookLight", Look::Light }, { L"LookDark", Look::Dark } })
		Find<Primitives::ToggleButton>(name).Click([this, look = look](auto&&, auto&&) { SetLook(look, true); });
	m_system.ColorValuesChanged([this, dispatcher = m_root.Dispatcher()](auto&&, auto&&) {
		dispatcher.RunAsync(Windows::UI::Core::CoreDispatcherPriority::Normal, [this] { ApplyLook(); });
	});
	Find<Button>(L"SettingsOpen").Click([this](auto&&, auto&&) {
		if (m_bar == Bar::Layers || m_bar == Bar::Area) Back();
		ShowSettings(true);
	});
	Find<Button>(L"RouteMaps").Click([this](auto&&, auto&&) { ShowSettings(true); });
	Find<Button>(L"SettingsClose").Click([this](auto&&, auto&&) { ShowSettings(false); });
	Find<Button>(L"SourceRow").Click([this](auto&&, auto&&) { askForKey(); });
	Find<Button>(L"PriceRow").Click([this](auto&&, auto&&) { askForPriceKey(); });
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
	auto const keep = [&](wchar_t const* name, wchar_t const* key, bool usual, std::function<void(bool)> use) {
		auto const box = Find<ToggleSwitch>(name);
		box.IsOn(unbox_value_or<bool>(settings.TryLookup(key), usual));
		if (use) use(box.IsOn());
		box.Toggled([key, use](Windows::Foundation::IInspectable const& sender, auto&&) {
			bool const on = sender.as<ToggleSwitch>().IsOn();
			Settings().Insert(key, box_value(on));
			if (use) use(on);
		});
	};
	keep(L"BlackRow", L"black", false, [this](bool on) { SetBlack(on); });
	SetGlass(std::clamp(unbox_value_or<int32_t>(settings.TryLookup(L"glass"), 1), 0, 2));
	for (int32_t i = 0; i < 3; ++i) Find<Primitives::ToggleButton>(clears[i]).Click([this, i](auto&&, auto&&) { Settings().Insert(L"glass", box_value(i)); SetGlass(i); });
	keep(L"StartHere", L"startHere", false, {});
	static constexpr std::pair<wchar_t const*, double> sizes[]{ { L"TextSmall", 0.85 }, { L"TextNormal", 1 }, { L"TextLarge", 1.2 } };
	auto const size = [this](int32_t chosen) {
		for (int32_t i = 0; i < 3; ++i) Find<Primitives::ToggleButton>(sizes[i].first).IsChecked(i == chosen);
		m_map.TextSize(sizes[chosen].second);
	};
	size(std::clamp(unbox_value_or<int32_t>(settings.TryLookup(L"mapText"), 1), 0, 2));
	for (int32_t i = 0; i < 3; ++i) Find<Primitives::ToggleButton>(sizes[i].first).Click([size, i](auto&&, auto&&) { Settings().Insert(L"mapText", box_value(i)); size(i); });
	// A mouse's wheel or two fingers do the same, so a phone has them only when asked.
	keep(L"ZoomRow", L"zoomButtons", Windows::System::Profile::AnalyticsInfo::VersionInfo().DeviceFamily() != L"Windows.Mobile", [this](bool on) { m_zooms = on; Arrange(); });
	keep(L"AwakeRow", L"awake", true, [this](bool on) { m_drive.KeepAwake(on); });
	Find<ToggleSwitch>(L"VoiceRow").Toggled([this](Windows::Foundation::IInspectable const& sender, auto&&) { m_drive.Mute(!sender.as<ToggleSwitch>().IsOn()); });
	Windows::System::Power::PowerManager::EnergySaverStatusChanged([this, dispatcher = m_root.Dispatcher()](auto&&, auto&&) {
		dispatcher.RunAsync(Windows::UI::Core::CoreDispatcherPriority::Normal, [this] { PaintGlass(); });
	});
	Find<Button>(L"LayersOpen").Click([this](auto&&, auto&&) { ShowLayers(); });
	Find<Button>(L"LayersClose").Click([this](auto&&, auto&&) { Back(); });
	m_map.IsCreditVisible(false); // the corner has a button for it
	m_crediting.Interval(std::chrono::seconds(5));
	m_crediting.Tick([this](auto&&, auto&&) { ShowCredit(false); });
	m_map.AddHandler(UIElement::PointerPressedEvent(), box_value(Input::PointerEventHandler([this](auto&&, auto&&) { ShowCredit(false); })), true);
	m_map.AddHandler(UIElement::PointerWheelChangedEvent(), box_value(Input::PointerEventHandler([this](auto&&, auto&&) { ShowCredit(false); })), true);
	Find<Button>(L"CreditOpen").Click([this](auto&&, auto&&) { ShowCredit(Find(L"CreditAll").Visibility() == Visibility::Collapsed); });
	m_map.OriginChanged([this](auto&&, auto&&) { WriteOrigin(); });
	WriteOrigin();
	Find<Button>(L"AreaChoose").Click([this](auto&&, auto&&) { ChooseArea(); });
	Find<Button>(L"AreaCancel").Click([this](auto&&, auto&&) { Back(); });
	Find<Button>(L"AreaLoad").Click([this](auto&&, auto&&) { LoadArea(); });
	m_map.RegionsChanged([this](auto&&, auto&&) { ShowRegions(); });
	ShowRegions();
	keep(L"KeyAllows", L"keyOffline", false, [this](bool on) { m_map.KeyAllowsOffline(on); });
	keep(L"KeyGuides", L"keyGuides", false, {});
	keep(L"StatsRow", L"stats", false, [this](bool on) { ShowStats(on); });
	auto const own = Windows::ApplicationModel::Package::Current().Id().Version();
	wchar_t about[60];
	swprintf_s(about, L"Cartograph %u.%u.%u", own.Major, own.Minor, own.Build);
	Find<TextBlock>(L"About").Text(about);
	ShowSource();
	LoadPlaces();
	if (TilesAreOld()) WriteTiles();
	TurnCompass();
	Write();
	if (Find<ToggleSwitch>(L"StartHere").IsOn()) LocateClick();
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
	// On a phone the search takes the whole screen, and the keyboard needs half of it.
	bool const whole = !m_wide && m_bar == Bar::Search;
	// A place leaves the middle of the map free, where its pin is.
	double const most = std::max(100.0, !m_wide && (m_bar == Bar::Spot || m_bar == Bar::Route || m_bar == Bar::Along || m_bar == Bar::Tracks) ? std::max((height - m_keyboard) * (m_bar == Bar::Spot ? 0.46 : 0.6), 200.0) + bottom : whole ? height : height - top - (m_wide ? bottom + 20 : 56));
	m_sheet.HorizontalAlignment(m_wide ? HorizontalAlignment::Left : HorizontalAlignment::Stretch);
	m_sheet.VerticalAlignment(m_wide ? VerticalAlignment::Top : VerticalAlignment::Bottom);
	m_sheet.Width(m_wide ? std::min(std::clamp(width * 0.28, 340.0, 440.0), width * 0.56) : std::nan(""));
	// The list along a route changes while the finger is on the slider, which must stay where it is.
	bool const steady = !m_wide && m_bar == Bar::Along && m_searched;
	m_sheet.Height(whole || steady ? most : std::nan(""));
	m_sheet.as<Border>().BorderThickness(whole ? Thickness{} : m_wide ? Thickness{ 1, 1, 1, 1 } : Thickness{ 0, 1, 0, 0 });
	m_sheet.MaxHeight(most);
	bool const drive = m_bar == Bar::Drive;
	if (drive && m_wide) m_sheet.VerticalAlignment(VerticalAlignment::Bottom); // the sign is at the top
	m_sheet.Margin(m_wide ? Thickness{ left + 12, top + 8, 0, drive ? bottom + 12 : 0 } : Thickness{});
	auto const sign = Find(L"DriveSign");
	sign.HorizontalAlignment(m_wide ? HorizontalAlignment::Left : HorizontalAlignment::Stretch);
	sign.Width(m_sheet.Width());
	sign.Margin(m_wide ? Thickness{ left + 12, top + 8, 0, 0 } : Thickness{});
	m_drive.Arrange(top, m_wide);
	m_sheet.as<Border>().Padding(m_wide ? Thickness{} : Thickness{ left, whole ? top : 0, right, bottom });
	Find<Grid>(L"Settings").Padding({ left, top, right, bottom });
	// The settings fill the window: in one column, in two with the offline maps on the left, or in three.
	double const page = width - left - right;
	int const columns = page >= 1100 ? 3 : page >= 680 ? 2 : 1;
	auto const grid = Find<Grid>(L"Columns");
	grid.Width(std::min(page, 1560.0));
	for (int i = 0; i < 3; ++i)
	{
		grid.ColumnDefinitions().GetAt(i).Width(i < columns ? GridLengthHelper::FromValueAndType(1, GridUnitType::Star) : GridLengthHelper::FromPixels(0));
		auto const part = Find(i == 0 ? L"Column0" : i == 1 ? L"Column1" : L"Column2");
		Grid::SetColumn(part, std::min(i, columns - 1));
		Grid::SetRow(part, columns == 1 ? i : columns == 2 && i == 2 ? 1 : 0);
		Grid::SetRowSpan(part, columns == 2 && i == 0 ? 3 : 1);
	}
	m_left = left;
	m_top = top;
	m_right = right;
	m_bottom = bottom;
	// Keeps the clock readable on a phone, and the window's buttons on a PC, where the map's names go on beside them.
	bool const covered = drive && !m_wide;
	Find(L"Shade").Height(top > 0 && bar.Height() == 0 && !covered ? top + 16 : 0);
	Find(L"WindowButtons").Width(bar.SystemOverlayRightInset());
	Find(L"WindowButtons").Height(covered ? 0 : bar.Height());
	auto const tools = Find(L"Tools");
	tools.Margin({ 0, (drive && !m_wide ? sign.ActualHeight() : top) + 8, right + 12, 0 });
	tools.Visibility(whole ? Visibility::Collapsed : Visibility::Visible);
	auto const stats = Find(L"Stats");
	stats.VerticalAlignment(m_wide ? VerticalAlignment::Bottom : VerticalAlignment::Top);
	stats.HorizontalAlignment(m_wide ? HorizontalAlignment::Right : HorizontalAlignment::Left);
	stats.Margin({ left + 12, top + 8, right + 12, bottom + 40 });
	// A chip needs 50 at least, and the last one leads to all.
	double const row = (m_wide ? m_sheet.Width() - 2 : width - left - right) - 8;
	if (auto const chips = static_cast<size_t>(std::clamp(row / 50, 4.0, 10.0)); chips != m_chips) { m_chips = chips; MakeChips(); }
	Find(L"NearScroll").MaxHeight(50 * (std::max(1.0, std::floor(height * (m_wide ? 0.5 : 0.3) / 50)) + 0.5)); // half a row tells that there are more
	TurnCompass();
	Clear();
	PaintGlass();
}

void Chrome::Clear()
{
	double const sheet = m_wide ? 0 : m_sheet.ActualHeight();
	if (!m_wide && m_bar == Bar::Search) return; // all is covered
	// A low screen with a high sheet has no room for all buttons.
	bool const layers = m_bar == Bar::Home || m_bar == Bar::Search || m_bar == Bar::Spot || m_bar == Bar::Route || m_bar == Bar::Along || m_bar == Bar::Layers || m_bar == Bar::Aim || m_bar == Bar::Tracks;
	double const tools = 162 + (Find(L"Compass").Visibility() == Visibility::Visible ? 54 : 0); // all of them, one below the other
	double const room = m_root.ActualHeight() - sheet - m_top;
	Find(L"LayersTool").Visibility(layers && room >= tools ? Visibility::Visible : Visibility::Collapsed);
	Find(L"Zoom").Visibility(m_zooms && m_bar != Bar::Drive && room >= tools + 98 ? Visibility::Visible : Visibility::Collapsed);
	Find(L"Credit").Margin({ 0, 0, m_right, m_wide ? m_bottom : sheet });
	// The frame keeps clear of the sheet, the clock, the buttons and the makers' names.
	Find(L"Frame").Margin({ m_left + (m_wide ? m_sheet.ActualWidth() + 28 : 12), m_top + 12, m_right + 68, sheet + (m_wide ? m_bottom + 28 : 28) });
	if (m_bar == Bar::Area) WriteArea();
	bool const beside = m_wide && m_top + m_sheet.ActualHeight() > m_root.ActualHeight() - m_bottom - 56; // a sheet in the corner can reach down to the scale
	Find(L"Scale").Margin({ m_left + (beside ? m_sheet.ActualWidth() + 24 : 12), 0, 0, (m_wide ? m_bottom : sheet) + 10 });
	Find(L"DriveLimit").Margin({ m_left + 12, 0, 0, m_sheet.ActualHeight() + (m_wide ? m_bottom + 22 : 10) }); // above the bar, which lies in the corner of a wide window
}

// ---- the map ----

void Chrome::TurnCompass()
{
	m_root.FindName(L"CompassTurn").as<RotateTransform>().Angle(-m_map.Bearing());
	// Fingers turn and tilt the map by themselves, so a phone needs the compass only for the way back.
	bool const plain = std::abs(m_map.Bearing()) < 0.5 && m_map.Pitch() < 0.5;
	Find(L"Compass").Visibility(m_wide || !plain ? Visibility::Visible : Visibility::Collapsed);
	m_root.FindName(L"CompassTilt").as<PlaneProjection>().RotationX(-m_map.Pitch());
}

void Chrome::Write(bool moved)
{
	auto const v = Now();
	m_pricing.Stop();
	m_pricing.Start();
	if (m_bar == Bar::Home && m_map.Highlighted() != Cartograph::Maps::Highlight::None) { m_nearing.Stop(); m_nearing.Start(); }
	if (m_bar == Bar::Measure)
	{
		double meters = 0;
		for (size_t i = 2; i + 1 < m_line.size(); i += 2) meters += Meters(m_line[i - 2], m_line[i - 1], m_line[i], m_line[i + 1]);
		Find<TextBlock>(L"Measured").FontSize(m_line.size() < 4 ? 14 : 22);
		SetText(Find<TextBlock>(L"Measured"), m_line.size() < 4 ? L"Tap to add points" : Length(meters));
	}
	else if (m_bar == Bar::Area) WriteArea();
	else if (m_bar == Bar::Aim) WriteAim();
	else if (m_bar == Bar::Route || m_bar == Bar::Along || m_bar == Bar::Drive) {} // written when they change
	else if (m_spot && !(moved && m_around == m_map.PinAddress())) WriteSpot();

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

void Chrome::WriteSpot()
{
	std::wstring const name(m_spot->Name), kind(m_spot->Kind);
	auto const look = LookOf(*m_spot);
	Find<Border>(L"SpotTile").Background(SolidColorBrush(look.color));
	Find<ContentControl>(L"SpotSign").Template(m_root.Resources().Lookup(box_value(look.icon)).as<ControlTemplate>());
	SetText(Find<TextBlock>(L"SpotName"), !name.empty() ? name : !kind.empty() ? Kind(kind) : Coordinates(m_spot->Latitude, m_spot->Longitude));
	std::wstring about = name.empty() || kind == L"road" ? L"" : Kind(kind); // the icon tells a street and a house
	if (m_here) about += (about.empty() ? L"" : L", ") + Length(Meters(m_here->first, m_here->second, m_spot->Latitude, m_spot->Longitude));
	auto const line = Find<TextBlock>(L"SpotAbout");
	SetText(line, about);
	line.Visibility(about.empty() ? Visibility::Collapsed : Visibility::Visible);

	bool const large = kind == L"country" || kind == L"state" || kind == L"city" || kind == L"town" || kind == L"village" || kind == L"water";
	auto const around = m_around = m_map.PinAddress();
	hstring const town = around.Town.empty() ? m_spot->Town : around.Town;
	bool const stop = look.icon == std::wstring_view(L"KindStop") || look.icon == std::wstring_view(L"KindTrain");
	std::wstring address;
	if (!stop || name.empty()) for (auto const& part : { around.Quarter, town }) // a stop's name tells it
	{
		if (part.empty() || part == name) continue;
		address += (address.empty() ? L"" : L", ") + std::wstring(part);
	}
	if (!m_details.Street.empty()) // a region knows it exactly
	{
		address = m_details.Street + (m_details.Number.empty() ? L"" : L" " + m_details.Number);
		if (!m_details.Town.empty()) address += L", " + (m_details.Postcode.empty() ? L"" : m_details.Postcode + L" ") + m_details.Town;
	}
	auto const fill = [this](wchar_t const* text, wchar_t const* line, std::wstring const& value) {
		SetText(Find<TextBlock>(text), value);
		Find(line).Visibility(value.empty() ? Visibility::Collapsed : Visibility::Visible);
	};
	auto hours = Hours(m_details.Hours);
	bool open = false;
	auto state = m_details.Hours.empty() ? std::wstring() : OpenText(m_details.Hours, open);
	// The register knows it better than the map, holidays included.
	if (auto const station = kind == L"fuel" ? m_prices.At(*m_spot) : nullptr; station && station->open && (state.empty() || open != *station->open))
	{
		open = *station->open;
		state = open ? L"Open" : L"Closed";
		if (!open && m_details.Hours == L"24/7") hours.clear(); // both would contradict each other
	}
	fill(L"SpotHours", L"SpotHoursRow", hours);
	fill(L"SpotOpen", L"SpotOpen", open ? state : L"");
	fill(L"SpotClosed", L"SpotClosed", open ? L"" : state);
	Find(L"SpotHours").Visibility(state == hours || hours.empty() ? Visibility::Collapsed : Visibility::Visible);
	if (!state.empty()) Find(L"SpotHoursRow").Visibility(Visibility::Visible);
	fill(L"SpotPhoneText", L"SpotPhone", First(m_details.Phone));
	auto web = First(m_details.Website);
	if (auto const at = web.find(L"://"); at != web.npos) web.erase(0, at + 3);
	if (web.starts_with(L"www.")) web.erase(0, 4);
	if (web.ends_with(L'/')) web.pop_back();
	fill(L"SpotWebText", L"SpotWeb", web);
	auto const where = Find<TextBlock>(L"SpotAddress");
	SetText(where, address);
	where.Visibility(large || address.empty() ? Visibility::Collapsed : Visibility::Visible);
	SetText(Find<TextBlock>(L"SpotAt"), Coordinates(m_spot->Latitude, m_spot->Longitude));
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

// By a fifth of the window, with the arrow keys. A list or a slider in use keeps them.
bool Chrome::Pan(int right, int down)
{
	if (m_bar == Bar::Drive) return false;
	for (auto at = Input::FocusManager::GetFocusedElement().try_as<DependencyObject>(); at && at != m_root; at = VisualTreeHelper::GetParent(at))
		if (at.try_as<ScrollViewer>() || at.try_as<Slider>()) return false;
	auto v = Soon();
	constexpr double k = 3.14159265358979 / 180;
	double const step = std::min(m_root.ActualWidth(), m_root.ActualHeight()) / 5 / (512 * std::exp2(v.zoom)) * 360, c = std::cos(v.bearing * k), s = std::sin(v.bearing * k);
	v.longitude += step * (right * c - down * s);
	v.latitude = std::clamp(v.latitude - step * (right * s + down * c) * std::cos(v.latitude * k), -85.0, 85.0);
	m_map.IsFollowing(false);
	Go(v);
	return true;
}

void Chrome::Key(Windows::UI::Core::KeyEventArgs const& e)
{
	using Windows::System::VirtualKey;
	// Not while a dialog or the log is in front.
	if (Window::Current().Content() != m_root || VisualTreeHelper::GetOpenPopups(Window::Current()).Size()) return;
	bool const typing = Find<TextBox>(L"Query").FocusState() != FocusState::Unfocused || Find<TextBox>(L"AlongQuery").FocusState() != FocusState::Unfocused || Find<TextBox>(L"SpotNameBox").FocusState() != FocusState::Unfocused;
	if (typing && e.VirtualKey() != VirtualKey::Escape) return;
	if (Find(L"Settings").Visibility() == Visibility::Visible && e.VirtualKey() != VirtualKey::Escape) return;
	switch (e.VirtualKey())
	{
	case VirtualKey::Add: case static_cast<VirtualKey>(0xBB): ZoomBy(1); break;
	case VirtualKey::Subtract: case static_cast<VirtualKey>(0xBD): ZoomBy(-1); break;
	case VirtualKey::N: if (m_bar == Bar::Drive) m_drive.SwitchNorth(); else NorthUp(); break;
	case VirtualKey::F:
		if ((Window::Current().CoreWindow().GetKeyState(VirtualKey::Control) & Windows::UI::Core::CoreVirtualKeyStates::Down) != Windows::UI::Core::CoreVirtualKeyStates::Down || !(m_bar == Bar::Home || (m_bar == Bar::Spot && !m_below))) return;
		Search(L"", true);
		break;
	case VirtualKey::Left: if (!Pan(-1, 0)) return; break;
	case VirtualKey::Right: if (!Pan(1, 0)) return; break;
	case VirtualKey::Up: if (!Pan(0, -1)) return; break;
	case VirtualKey::Down: if (!Pan(0, 1)) return; break;
	case VirtualKey::Escape: if (!Back()) return; break;
	default: return;
	}
	e.Handled(true);
}

bool Chrome::Back()
{
	if (Find(L"Settings").Visibility() == Visibility::Visible) ShowSettings(false);
	else if (m_bar == Bar::Search) EndSearch();
	else if (m_bar == Bar::Along) { ++m_alongs; ShowBar(Bar::Route); if (m_pausing) FindRoute(true); }
	else if (Find(L"CreditAll").Visibility() == Visibility::Visible) ShowCredit(false);
	else if (m_bar == Bar::Layers) ShowBar(m_before);
	else if (m_bar == Bar::Drive) EndDrive();
	else if (m_bar == Bar::Aim) { m_typing.Stop(); m_pick = Pick::Nothing; ShowBar(Bar::Route); ShowEnd(); }
	else if (m_bar == Bar::Route) EndRoute();
	else if (m_bar == Bar::Tracks) m_tracks.Back();
	else if (m_bar == Bar::Area) { ShowBar(m_before); ShowSettings(true); }
	else if (m_bar == Bar::Measure || m_spot) Deselect();
	else if (m_map.Highlighted() != Cartograph::Maps::Highlight::None) Highlight(Cartograph::Maps::Highlight::None);
	else return false;
	return true;
}

// ---- kinds of places, stations and prices ----

namespace
{
	Border KindTile(Grid const& root, wchar_t const* icon, Color color)
	{
		ContentControl sign;
		sign.Template(root.Resources().Lookup(box_value(icon)).as<ControlTemplate>());
		sign.Foreground(SolidColorBrush(Windows::UI::Colors::White()));
		sign.IsTabStop(false);
		sign.HorizontalAlignment(HorizontalAlignment::Center);
		sign.VerticalAlignment(VerticalAlignment::Center);
		Border tile;
		tile.Width(32);
		tile.Height(32);
		tile.Background(SolidColorBrush(color));
		tile.Child(sign);
		return tile;
	}
}

void Chrome::MakeFilters()
{
	using Cartograph::Maps::Highlight;
	using Cartograph::Maps::MapLayers;
	Find<Button>(L"ChipsAll").Click([this](auto&&, auto&&) { Search(L"", false); });
	Find<Button>(L"NearClose").Click([this](auto&&, auto&&) { this->Highlight(Highlight::None); });
	Find<Button>(L"KindClose").Click([this](auto&&, auto&&) { m_along = Highlight::None; FindAlong(); });
	Find<Button>(L"NearFold").Click([this](auto&&, auto&&) { m_folded = !m_folded; WriteFilters(); ListNear(); });

	// Stations came later than the others, so a choice from before doesn't say anything about them.
	auto const settings = Settings();
	auto const old = settings.TryLookup(L"layers");
	auto const usual = static_cast<int32_t>(old ? static_cast<MapLayers>(unbox_value_or<int32_t>(old, 0)) | MapLayers::Stations : m_map.Layers());
	m_map.Layers(static_cast<MapLayers>(unbox_value_or<int32_t>(settings.TryLookup(L"mapLayers"), usual)));
	std::vector<std::tuple<MapLayers, wchar_t const*, wchar_t const*>> layers;
	for (auto const& c : Categories()) if (c.layer != MapLayers::None) layers.push_back({ c.layer, c.icon, c.word });
	layers.push_back({ MapLayers::HouseNumbers, L"KindNumber", L"Addresses" });
	layers.push_back({ MapLayers::Buildings, L"KindTown", L"Buildings" });
	layers.push_back({ MapLayers::Paths, L"KindPath", L"Paths" });
	auto const place = [this](wchar_t const* grid, size_t i, wchar_t const* icon, wchar_t const* word) {
		Primitives::ToggleButton box;
		box.Style(StyleOf(m_root, L"Layer"));
		box.Tag(m_root.Resources().Lookup(box_value(icon)));
		box.Content(box_value(word));
		Automation::AutomationProperties::SetName(box, word);
		Grid::SetRow(box, static_cast<int32_t>(i / 4));
		Grid::SetColumn(box, static_cast<int32_t>(i % 4));
		Find<Grid>(grid).Children().Append(box);
		return box;
	};
	for (size_t i = 0; i < layers.size(); ++i)
	{
		auto const [layer, icon, word] = layers[i];
		auto const box = place(L"LayerGrid", i, icon, word);
		box.IsChecked((m_map.Layers() & layer) != MapLayers::None);
		box.Click([this, layer = layer](auto&&, auto&&) {
			m_map.Layers(m_map.Layers() ^ layer);
			Settings().Insert(L"mapLayers", box_value(static_cast<int32_t>(m_map.Layers())));
			WantPrices();
		});
	}
	for (size_t i = 0; i < Fuels().size(); ++i)
	{
		auto const& f = Fuels()[i];
		bool const plug = f.is & Plugs;
		auto const box = place(plug ? L"PlugGrid" : L"FuelGrid", plug ? i % 7 : i, f.icon, f.word);
		box.Click([this, fuel = uint32_t(f.is)](auto&&, auto&&) { UseFuels(ChosenFuels() ^ fuel); });
		m_fuels.push_back({ f.is, box });
	}
	UseFuels(ChosenFuels());
}

void Chrome::UseFuels(uint32_t fuels)
{
	KeepFuels(fuels);
	for (auto const& [fuel, box] : m_fuels) box.IsChecked((fuels & fuel) != 0);
	Find(L"PlugBox").Visibility(fuels & Electric ? Visibility::Visible : Visibility::Collapsed);
	m_hours.clear(); // they name the plug that fits
	m_map.CarRunsOn(EnergiesOf(fuels));
	MakeChips();
	WriteFilters();
	FindNear();
	WritePrices();
}

// The kind as it looks with the user's fuel.
static Category KindWith(Cartograph::Maps::Highlight kind, Cartograph::Maps::Energies runs)
{
	using Cartograph::Maps::Energies;
	using Cartograph::Maps::Highlight;
	auto const find = [](Highlight is) { return *std::find_if(Categories().begin(), Categories().end(), [is](Category const& c) { return c.is == is; }); };
	auto own = find(kind);
	if (kind != Highlight::Stations) return own;
	auto const like = find((static_cast<uint32_t>(runs) & 63) == static_cast<uint32_t>(Energies::Electric) ? Highlight::Charging : runs == Energies::Hydrogen ? Highlight::Hydrogen : Highlight::Fuel);
	own.icon = like.icon;
	own.color = like.color;
	return own;
}

void Chrome::MakeChips()
{
	using Cartograph::Maps::Energies;
	using Cartograph::Maps::Highlight;
	auto const grid = Find<Grid>(L"Chips");
	grid.Children().Clear();
	grid.ColumnDefinitions().Clear();
	if (m_chips < 2) return;
	// Who chose a fuel gets the stations that fit, and who did not gets the usual ones. The rest is a tap away.
	auto const runs = m_map.CarRunsOn();
	std::vector<Highlight> kinds{ Highlight::Food };
	if (runs != Energies::None) kinds.push_back(Highlight::Stations);
	else kinds.insert(kinds.end(), { Highlight::Fuel, Highlight::Charging });
	kinds.insert(kinds.end(), { Highlight::Shops, Highlight::Stops, Highlight::Parking, Highlight::Toilets, Highlight::Health, Highlight::Lodging });
	kinds.resize(std::min(kinds.size(), m_chips - 1));
	for (auto const kind : kinds)
	{
		auto const c = KindWith(kind, runs);
		Button button;
		button.Style(StyleOf(m_root, L"Tool"));
		button.Width(std::nan(""));
		button.Height(50);
		button.Content(KindTile(m_root, c.icon, c.color));
		Automation::AutomationProperties::SetName(button, c.word);
		ToolTipService::SetToolTip(button, box_value(c.word));
		button.Click([this, kind](auto&&, auto&&) { this->Highlight(kind); });
		Grid::SetColumn(button, static_cast<int32_t>(grid.ColumnDefinitions().Size()));
		grid.ColumnDefinitions().Append(ColumnDefinition());
		grid.Children().Append(button);
	}
}

void Chrome::WriteFilters()
{
	using Cartograph::Maps::Highlight;
	auto const show = [this](wchar_t const* name, bool shown) { Find(name).Visibility(shown ? Visibility::Visible : Visibility::Collapsed); };
	auto const head = [&](Highlight kind, wchar_t const* tile, wchar_t const* name) {
		if (kind == Highlight::None) return;
		auto const c = KindWith(kind, m_map.CarRunsOn());
		Find<Border>(tile).Child(KindTile(m_root, c.icon, c.color));
		SetText(Find<TextBlock>(name), c.word);
	};
	auto const places = m_map.Highlighted();
	head(places, L"NearTile", L"NearName");
	head(m_along, L"KindTile", L"KindName");
	show(L"Start", places == Highlight::None);
	show(L"NearHead", places != Highlight::None);
	show(L"NearScroll", places != Highlight::None && !m_folded);
	show(L"KindHead", m_along != Highlight::None);
	SetText(Find<TextBlock>(L"NearFoldSign"), m_folded ? L"\uE70E" : L"\uE70D");
}

double Chrome::Across() const
{
	auto const v = Now();
	return std::hypot(m_root.ActualWidth(), m_root.ActualHeight()) * 40075016.686 * std::cos(v.latitude * 3.14159265358979 / 180) / (512 * std::exp2(v.zoom));
}

static std::wstring HoursKey(Spot const& s) { return Coordinates(s.Latitude, s.Longitude) + std::wstring(s.Name); }

fire_and_forget Chrome::FindNear()
{
	using Cartograph::Maps::Highlight;
	auto const kind = m_map.Highlighted();
	if (kind == Highlight::None || m_bar != Bar::Home) co_return;
	int const mine = ++m_nears;
	auto const v = Now();
	std::vector<Spot> places;
	try { for (auto const& s : co_await m_map.FindNearbyAsync(kind, v.latitude, v.longitude, std::clamp(Across() / 2, 15000.0, 100000.0))) places.push_back(s); }
	catch (hresult_error const&) {} // already in the log
	if (mine != m_nears || m_bar != Bar::Home || m_map.Highlighted() != kind) co_return;
	// The posts of one charging park are one row. The map has each of them.
	m_nearMost = places.size() >= 200;
	m_nearRowsMost = 50;
	m_near.clear();
	m_posts.clear();
	for (auto& s : places)
	{
		auto const same = s.Kind != L"charging_station" || s.Name.empty() ? m_near.end() : std::find_if(m_near.begin(), m_near.end(), [&](Spot const& o) {
			return o.Name == s.Name && o.Kind == s.Kind && Meters(o.Latitude, o.Longitude, s.Latitude, s.Longitude) < 60; });
		if (same == m_near.end()) m_near.push_back(std::move(s));
		else ++m_posts[HoursKey(*same)];
	}
	ListNear();
}

// The icon of a closed place is pale, so that the others stand out.
static void Pale(Button const& row) { row.Content().as<Grid>().Children().GetAt(0).Opacity(0.4); }

// Those in sight, or else where the nearest ones are.
void Chrome::ListNear(bool again)
{
	double const height = m_sheet.ActualHeight();
	std::vector<Spot> shown;
	for (auto const& s : m_near) if (InSight(s)) shown.push_back(s);
	size_t const count = shown.size();
	// No more than 200 are told, and then those at the edges may be missing.
	bool const more = m_nearMost && !m_near.empty() && Meters(Now().latitude, Now().longitude, m_near.back().Latitude, m_near.back().Longitude) < Across() / 2;
	auto const line = Find<TextBlock>(L"NearCount");
	SetText(line, m_near.empty() ? Now().zoom < 14 ? L"Zoom in" : L"None nearby" : !count ? L"None in view" : std::to_wstring(count) + (more ? L"+ in view" : L" in view"));
	if (!count) shown.assign(m_near.begin(), m_near.begin() + std::min<size_t>(m_near.size(), 5));
	// From the user, or for places out of sight from the middle of the map.
	auto const middle = std::pair(Now().latitude, Now().longitude);
	auto const away = [from = m_here ? std::pair<double, double>(m_here->first, m_here->second) : middle](Spot const& s) { return Meters(from.first, from.second, s.Latitude, s.Longitude); };
	bool const tell = m_here || !count;
	if (m_here) std::stable_sort(shown.begin(), shown.end(), [&](Spot const& a, Spot const& b) { return away(a) < away(b); });
	shown.resize(m_folded ? 0 : std::min(shown.size(), m_nearRowsMost));
	// Rows are slow to make, and a small move of the map often leaves them as they are.
	std::wstring rows;
	bool open = true;
	for (auto const& s : shown) rows += s.Name + s.Town + L"|" + (s.Kind == L"fuel" ? m_prices.Text(s) : std::wstring()) + L"|" + GistOf(s) + OpenOf(s, open) + L"|" + (tell ? Length(away(s)) : L"") + L"|" + Coordinates(s.Latitude, s.Longitude) + L"\n";
	FindHours(shown);
	if (rows == m_nearRows) return;
	m_nearRows = std::move(rows);
	auto const list = Find<StackPanel>(L"NearList");
	list.Children().Clear();
	for (auto const& s : shown)
	{
		std::wstring about = GistOf(s);
		if (about.empty() && !s.Name.empty()) about = Kind(std::wstring(s.Kind));
		if (auto const posts = m_posts.find(HoursKey(s)); posts != m_posts.end()) about += L", " + std::to_wstring(posts->second + 1) + L" chargers";
		open = true;
		if (auto const price = s.Kind == L"fuel" ? m_prices.Text(s) : std::wstring(); !price.empty()) about = price;
		else if (auto hours = OpenOf(s, open); !hours.empty())
		{
			if (!about.empty()) { hours[0] = static_cast<wchar_t>(std::towlower(hours[0])); about += L", "; }
			about += hours;
		}
		else if (about.empty()) about = s.Town;
		auto const row = PlaceRow(s, about, tell ? Length(away(s)) : L"");
		if (!open) Pale(row);
		row.Click([this, s](auto&&, auto&&) {
			bool const there = InSight(s);
			Select(s, false);
			if (there) return;
			m_map.IsFollowing(false);
			auto const v = Now();
			Go({ s.Latitude, s.Longitude, v.zoom, v.bearing, v.pitch });
		});
		list.Children().Append(row);
	}
	if (again) Find<ScrollViewer>(L"NearScroll").ChangeView(nullptr, 0.0, nullptr, true);
	// A longer list covers more of the map, so what is in view is looked at once more. Only once: a place at the edge could go on and off forever.
	m_sheet.UpdateLayout();
	if (again && m_sheet.ActualHeight() != height) ListNear(false);
}

// The hours of the listed places, each looked up once; the list is written again when there are some.
fire_and_forget Chrome::FindHours(std::vector<Spot> places)
{
	int const mine = m_nears;
	size_t const before = m_hours.size();
	for (auto const& s : places)
	{
		co_await ReadHours(s);
		if (mine != m_nears || m_bar != Bar::Home) co_return;
	}
	if (m_hours.size() > before) ListNear(false);
}

Windows::Foundation::IAsyncAction Chrome::ReadHours(Spot spot)
{
	auto const key = HoursKey(spot);
	if (m_hours.contains(key)) co_return;
	Known known;
	try
	{
		known.hours = (co_await m_map.GetDetailsAsync(spot)).Hours;
		using enum Cartograph::Maps::Highlight;
		if (auto const is = Cartograph::Maps::MapView::CategoryOf(spot.Kind); is == Food || is == Charging || is == Parking || is == Toilets)
		{
			MoreDetails more;
			for (auto const& one : co_await m_map.GetMoreAsync(spot)) more.emplace(one.Key(), one.Value());
			known.gist = Gist(spot.Kind, more, ChosenFuels());
		}
	}
	catch (hresult_error const&) {} // already in the log
	m_hours.emplace(key, std::move(known));
}

std::wstring Chrome::GistOf(Spot const& spot) const
{
	auto const at = m_hours.find(HoursKey(spot));
	return at == m_hours.end() ? std::wstring() : at->second.gist;
}

std::wstring Chrome::OpenOf(Spot const& spot, bool& open, double ahead) const
{
	auto const at = m_hours.find(HoursKey(spot));
	return at == m_hours.end() || at->second.hours.empty() ? L"" : OpenText(at->second.hours, open, ahead);
}

// All kinds: above the saved places while nothing is typed, and to search along a route.
void Chrome::ListKinds(StackPanel const& list, std::function<void(Cartograph::Maps::Highlight)> choose)
{
	constexpr int columns = 5;
	Grid grid;
	grid.Margin({ 6, 4, 6, 8 });
	for (int i = 0; i < columns; ++i) grid.ColumnDefinitions().Append(ColumnDefinition());
	int at = 0;
	for (auto const& c : Categories())
	{
		if (c.is == Cartograph::Maps::Highlight::Stations) continue; // its three kinds are there
		if (at % columns == 0)
		{
			RowDefinition row;
			row.Height(GridLengthHelper::FromPixels(62));
			grid.RowDefinitions().Append(row);
		}
		TextBlock word;
		word.Text(c.word);
		word.FontSize(12);
		word.Margin({ 0, 4, 0, 0 });
		word.HorizontalAlignment(HorizontalAlignment::Center);
		StackPanel both;
		both.Children().Append(KindTile(m_root, c.icon, c.color));
		both.Children().Append(word);
		Button button;
		button.Style(StyleOf(m_root, L"Flat"));
		button.VerticalAlignment(VerticalAlignment::Stretch);
		button.Content(both);
		Automation::AutomationProperties::SetName(button, c.word);
		button.Click([choose, kind = c.is](auto&&, auto&&) { choose(kind); });
		Grid::SetRow(button, at / columns);
		Grid::SetColumn(button, at % columns);
		grid.Children().Append(button);
		++at;
	}
	list.Children().Append(grid);
}

void Chrome::WantPrices()
{
	using Cartograph::Maps::Highlight;
	using Cartograph::Maps::MapLayers;
	uint32_t const fuels = ChosenFuels();
	if (m_bar == Bar::Drive || !HavePrices(fuels)) return;
	if (m_bar == Bar::Spot && m_spot && m_spot->Kind == L"fuel") { m_prices.Want(m_spot->Latitude, m_spot->Longitude); return; }
	auto const kind = m_map.Highlighted();
	bool const shown = kind == Highlight::Stations || kind == Highlight::Fuel || (kind == Highlight::None && (m_map.Layers() & MapLayers::Stations) != MapLayers::None);
	if (auto const v = Now(); shown && v.zoom >= (kind == Highlight::None ? 15 : 13)) m_prices.Want(v.latitude, v.longitude);
}

void Chrome::WritePrices()
{
	auto const notes = m_prices.Notes();
	m_map.ShowPrices(notes);
	auto const state = m_prices.State();
	SetText(Find<TextBlock>(L"PriceSource"), std::wstring(L"Prices in Germany") + (!m_prices.HasKey() ? L": add key" : state == PriceState::Asking && Find(L"Settings").Visibility() == Visibility::Visible ? L": checking\u2026" : state == PriceState::Refused ? L": key refused" :
		state == PriceState::Limited ? L": limit reached" : state == PriceState::Offline ? L": no connection" : state == PriceState::Failed ? L": not available" : L""));
	if (m_bar == Bar::Spot && m_spot && m_spot->Kind == L"fuel") { WriteMore(); WriteSpot(); }
	if (m_bar == Bar::Along && !m_found.empty())
	{
		// The same rows again, now with prices; the list stays where it is.
		auto const rows = std::exchange(m_listed, 0);
		Find<StackPanel>(L"AlongResults").Children().Clear();
		while (m_listed < std::min(rows, m_found.size())) ListFound();
	}
	if (m_bar == Bar::Home && !m_near.empty() && !m_folded && m_near.front().Kind == L"fuel") ListNear();
}

void Chrome::WriteMore()
{
	if (!m_spot) return;
	ShowMore(Find<StackPanel>(L"SpotSells"), Find<StackPanel>(L"SpotMore"), m_root.Resources(), *m_spot, m_details, m_more, m_spot->Kind == L"fuel" ? m_prices.At(*m_spot) : nullptr, ChosenFuels());
}

void Chrome::SetPriceKey(hstring const& key, bool check)
{
	m_prices.SetKey(std::wstring(key), check ? std::optional(std::pair{ m_map.Latitude(), m_map.Longitude() }) : std::nullopt);
	Automation::AutomationProperties::SetName(Find(L"PriceRow"), key.empty() ? L"Add Tankerk\u00F6nig key" : L"Change Tankerk\u00F6nig key");
	WantPrices();
}

// ---- finding places ----

void Chrome::ShowLayers()
{
	if (m_bar == Bar::Layers) { Back(); return; }
	m_before = m_bar;
	ShowBar(Bar::Layers);
}

void Chrome::WriteOrigin()
{
	using Cartograph::Maps::MapOrigin;
	auto const origin = m_map.Origin();
	auto const from = [origin](MapOrigin some) { return (origin & some) != MapOrigin::None; };
	bool const offline = from(MapOrigin::OfflineCarto | MapOrigin::OfflineOpenFreeMap), online = from(MapOrigin::OnlineCarto | MapOrigin::OnlineOpenFreeMap);
	bool const carto = from(MapOrigin::OfflineCarto | MapOrigin::OnlineCarto), free = from(MapOrigin::OfflineOpenFreeMap | MapOrigin::OnlineOpenFreeMap);
	hstring const makers = carto && free ? L"CARTO, OpenFreeMap" : carto ? L"CARTO" : L"OpenFreeMap";
	bool const here = offline || online;
	if (here && !m_credited && !m_crediting.IsEnabled()) m_crediting.Start(); // the map is there
	// OpenStreetMap is named until the first touch, for five seconds at most. After that the (i) tells.
	hstring const state = from(MapOrigin::Missing) ? L"No connection" : !here ? L"Loading\u2026" : offline && online ? L"Partly offline" : offline ? L"Offline" : L"Online";
	SetText(Find<TextBlock>(L"OriginText"), !here ? state : !m_credited ? L"\u00A9 OpenStreetMap, " + makers : makers);
	// The (i) is filled when all of the map is on the device, and a ring in the same green when a part is.
	auto const show = [this](wchar_t const* name, bool shown) { Find(name).Visibility(shown ? Visibility::Visible : Visibility::Collapsed); };
	show(L"InfoOffline", offline && !online);
	show(L"InfoSignOffline", offline && !online);
	show(L"InfoSign", !offline || online);
	show(L"InfoPartly", offline && online);
	show(L"InfoOnline", !offline);
	SetText(Find<TextBlock>(L"OriginAbout"), state);
	Automation::AutomationProperties::SetName(Find(L"CreditOpen"), state + L", " + makers); // for those who don't see the color
}

void Chrome::ShowCredit(bool all)
{
	m_crediting.Stop();
	if (!m_credited) { m_credited = true; WriteOrigin(); }
	Find(L"CreditAll").Visibility(all ? Visibility::Visible : Visibility::Collapsed);
}

void Chrome::ShowBar(Bar bar)
{
	// The dots stay while the layers or a place are open above them.
	if (HasDots(m_bar) && !HasDots(bar)) m_map.ShowDots({});
	bool const other = m_bar != bar;
	m_bar = bar;
	auto const show = [this](wchar_t const* name, bool shown) { Find(name).Visibility(shown ? Visibility::Visible : Visibility::Collapsed); };
	show(L"HomeBar", bar == Bar::Home);
	show(L"SearchBar", bar == Bar::Search);
	show(L"SpotBar", bar == Bar::Spot);
	show(L"MeasureBar", bar == Bar::Measure);
	show(L"AreaBar", bar == Bar::Area);
	show(L"AimBar", bar == Bar::Aim);
	show(L"Aim", bar == Bar::Aim);
	if (bar == Bar::Spot) OrderActions();
	show(L"RouteBar", bar == Bar::Route);
	show(L"TracksBar", bar == Bar::Tracks);
	if (bar == Bar::Tracks) m_tracks.Show();
	else m_tracks.Hide();
	show(L"AlongBar", bar == Bar::Along);
	show(L"LayersBar", bar == Bar::Layers);
	show(L"Frame", bar == Bar::Area);
	show(L"DriveBar", bar == Bar::Drive);
	show(L"DriveSign", bar == Bar::Drive);
	show(L"Scale", bar != Bar::Area && bar != Bar::Drive); // the frame lies there
	static constexpr wchar_t const* panels[]{ L"HomeBar", L"SearchBar", L"SpotBar", L"MeasureBar", L"AreaBar", L"AimBar", L"RouteBar", L"TracksBar", L"AlongBar", L"LayersBar", L"DriveBar" };
	if (other) for (auto const name : panels) if (Find(name).Visibility() == Visibility::Visible) Appear(Find(name));
	Arrange();
	if (bar == Bar::Home && other) FindNear(); // the map may have moved meanwhile
}

void Chrome::Highlight(Cartograph::Maps::Highlight kind)
{
	using Cartograph::Maps::Highlight;
	m_map.Highlighted(kind);
	m_near.clear();
	Find<StackPanel>(L"NearList").Children().Clear();
	m_nearRows.clear();
	SetText(Find<TextBlock>(L"NearCount"), kind == Highlight::None ? L"" : L"Searching\u2026");
	WriteFilters();
	WantPrices();
	FindNear(); // the map stays where it is
}

void Chrome::Search(std::wstring const& text, bool keyboard)
{
	ShowSettings(false);
	m_results.clear();
	m_street.reset();
	m_resultsFor.clear();
	m_picksFirst = false;
	ShowBar(Bar::Search);
	auto const box = Find<TextBox>(L"Query");
	box.PlaceholderText(L"Search");
	box.InputScope(ScopeOf(InputScopeNameValue::Default));
	Find(L"QueryHere").Visibility(Visibility::Collapsed);
	box.Text(text);
	box.SelectionStart(static_cast<int32_t>(text.size()));
	FindNames(text);
	if (keyboard) box.Focus(FocusState::Programmatic);
}

void Chrome::EndSearch()
{
	if (m_bar != Bar::Search) return;
	m_typing.Stop();
	ShowBar(m_pick != Pick::Nothing ? Bar::Route : m_spot ? Bar::Spot : Bar::Home);
	m_pick = Pick::Nothing;
	Find<StackPanel>(L"Results").Children().Clear();
	Find<Button>(m_spot ? L"SpotClose" : L"SearchOpen").Focus(FocusState::Pointer); // sends the keyboard away
}

// The street is settled, so only its own numbers are offered from here on, until the street's name is changed.
fire_and_forget Chrome::AddNumber(Spot street)
{
	std::vector<Spot> addresses;
	try { for (auto const& a : co_await m_map.GetAddressesAsync(street)) addresses.push_back(a); }
	catch (hresult_error const&) {} // already in the log
	if (m_bar != Bar::Search || addresses.empty()) co_return;
	m_street = street;
	m_addresses = std::move(addresses);
	auto const box = Find<TextBox>(L"Query");
	std::wstring const text = std::wstring(street.Name) + L" ";
	box.Text(text);
	box.SelectionStart(static_cast<int32_t>(text.size()));
	box.InputScope(ScopeOf(InputScopeNameValue::Number));
	box.Focus(FocusState::Programmatic);
	FindNames(text);
}

fire_and_forget Chrome::PickNumber(std::wstring number)
{
	auto const it = std::find_if(m_results.begin(), m_results.end(), [](Spot const& s) { return s.HasAddresses; });
	if (it == m_results.end()) co_return;
	AddNumber(*it);
	co_await resume_after(std::chrono::seconds(1));
	co_await resume_foreground(m_root.Dispatcher());
	if (m_street) Find<TextBox>(L"Query").Text(m_street->Name + L" " + number);
}

fire_and_forget Chrome::FindNames(std::wstring text)
{
	std::vector<Spot> found;
	if (m_street && !text.starts_with(m_street->Name)) m_street.reset();
	if (m_street)
	{
		auto const plain = [](std::wstring_view some) {
			std::wstring out;
			for (wchar_t const c : some) if (c != L' ') out += static_cast<wchar_t>(std::towlower(c));
			return out;
		};
		size_t const name = m_street->Name.size();
		auto const number = plain(std::wstring_view(text).substr(name));
		if (number.empty()) found.push_back(*m_street);
		for (auto const& a : m_addresses)
		{
			if (found.size() >= 30) break;
			if (plain(std::wstring_view(a.Name).substr(name)).starts_with(number)) found.push_back(a);
		}
	}
	// Coordinates are a place too.
	else if (auto const at = ReadCoordinates(text)) found.push_back({ L"", L"", at->first, at->second });
	else if (text.find_first_not_of(L' ') != text.npos)
	{
		// The user's own places come first, by the start of any word.
		auto const lower = [](std::wstring some) {
			for (wchar_t& c : some) c = static_cast<wchar_t>(std::towlower(c));
			return L' ' + some;
		};
		for (auto const& p : m_places) if (lower(std::wstring(p.spot.Name)).find(lower(text)) != std::wstring::npos) found.push_back(p.spot);
		size_t const own = found.size();
		try
		{
			for (auto const& s : co_await m_map.SearchAsync(text))
				if (std::none_of(found.begin(), found.begin() + own, [&](Spot const& p) { return Same(p.Latitude, s.Latitude) && Same(p.Longitude, s.Longitude); })) found.push_back(s);
		}
		catch (hresult_error const&) {} // already in the log
	}
	if (m_bar != Bar::Search || Find<TextBox>(L"Query").Text() != text) co_return; // there is a newer one
	m_results = std::move(found);
	m_resultsFor = text;
	if (std::exchange(m_picksFirst, false) && PickFirst()) co_return;
	ListNames(false);
}

fire_and_forget Chrome::FindOnline()
{
	std::wstring const text(Find<TextBox>(L"Query").Text());
	auto const list = Find<StackPanel>(L"Results");
	m_typing.Stop();
	m_results.clear();
	m_resultsFor = text;
	list.Children().Clear();
	list.Children().Append(Said(L"Searching\u2026"));
	auto const v = Now();
	std::vector<Spot> found;
	bool reached = true;
	try { for (auto const& s : co_await FindOnlineAsync(text, v.latitude, v.longitude, v.zoom)) found.push_back(s); }
	catch (hresult_error const&) { reached = false; } // already in the log
	if (m_bar != Bar::Search || Find<TextBox>(L"Query").Text() != text) co_return; // there is a newer one
	m_results = std::move(found);
	if (reached) { ListNames(true); co_return; }
	list.Children().Clear();
	list.Children().Append(Said(L"No connection"));
}

void Chrome::ListNames(bool online)
{
	auto const& text = m_resultsFor;
	auto const list = Find<StackPanel>(L"Results");
	list.Children().Clear();
	auto const add = [&](Spot const& s, auto action) {
		std::wstring line = s.Name.empty() || s.Kind == L"road" ? L"" : Kind(std::wstring(s.Kind));
		if (!s.Town.empty() && s.Town != s.Name) line += (line.empty() ? L"" : L", ") + std::wstring(s.Town);
		auto const row = PlaceRow(s, line, m_here ? Length(Meters(m_here->first, m_here->second, s.Latitude, s.Longitude)) : L"");
		row.Click([action](auto&&, auto&&) { action(); });
		if (!s.HasAddresses || m_street) { list.Children().Append(row); return; }
		ContentControl sign;
		sign.Template(m_root.Resources().Lookup(box_value(L"AddNumber")).as<ControlTemplate>());
		sign.IsTabStop(false);
		Button number;
		number.Style(StyleOf(m_root, L"Tool"));
		number.VerticalAlignment(VerticalAlignment::Stretch);
		number.HorizontalAlignment(HorizontalAlignment::Right);
		number.Height(std::nan(""));
		number.Content(sign);
		Automation::AutomationProperties::SetName(number, L"Add house number");
		ToolTipService::SetToolTip(number, box_value(L"Add house number"));
		number.Click([this, s](auto&&, auto&&) { AddNumber(s); });
		row.Margin({ 0, 0, 44, 0 });
		Grid both;
		both.Children().Append(row);
		both.Children().Append(number);
		list.Children().Append(both);
	};
	if (text.find_first_not_of(L' ') == text.npos)
	{
		if (m_pick != Pick::Nothing)
		{
			auto const row = PlaceRow({ L"Choose on map" }, L"", L"");
			row.Click([this](auto&&, auto&&) { Aim({}); });
			list.Children().Append(row);
		}
		else ListKinds(list, [this](Cartograph::Maps::Highlight kind) {
			if (m_spot) Deselect();
			EndSearch();
			Highlight(kind);
		});
		auto const sign = [this](wchar_t const* glyph, HorizontalAlignment side) {
			TextBlock block;
			block.Style(StyleOf(m_root, L"Glyph"));
			block.Text(glyph);
			block.HorizontalAlignment(side);
			block.Opacity(0.7);
			return block;
		};
		// What follows, and what can be done with all of it.
		auto const head = [&](wchar_t const* glyph, wchar_t const* name, wchar_t const* tool, wchar_t const* does, auto act) {
			auto const what = sign(glyph, HorizontalAlignment::Left);
			what.Margin({ 21, 0, 0, 0 });
			Automation::AutomationProperties::SetName(what, name);
			Button button;
			button.Style(StyleOf(m_root, L"Tool"));
			button.HorizontalAlignment(HorizontalAlignment::Right);
			button.Content(sign(tool, HorizontalAlignment::Center));
			Automation::AutomationProperties::SetName(button, does);
			ToolTipService::SetToolTip(button, box_value(does));
			button.Click([act](auto&&, auto&&) { act(); });
			Grid line;
			line.Children().Append(what);
			line.Children().Append(button);
			list.Children().Append(line);
		};
		if (!m_places.empty()) head(L"\uE735", L"Saved", L"\uE74E", L"Save to file", [this] { ExportPlaces(); });
		auto places = m_places;
		std::stable_sort(places.begin(), places.end(), [](Place const& a, Place const& b) { return Daily(a.spot.Name) < Daily(b.spot.Name); });
		for (auto const& p : places) add(p.spot, [this, p] {
			bool const end = m_pick != Pick::Nothing;
			Select(p.spot, false);
			if (end) return;
			m_map.IsFollowing(false);
			Go(p.view);
		});
		std::vector<Spot> recent;
		for (auto const& s : m_recent.Places()) if (Saved(s) == m_places.end()) recent.push_back(s);
		if (recent.empty()) return;
		head(L"\uE81C", L"Recent", L"\uE74D", L"Clear recent", [this] { m_recent.Clear(); ListNames(false); });
		for (auto const& s : recent) add(s, [this, s] { Select(s, true); });
		return;
	}
	for (auto const& s : m_results) add(s, [this, s] { Select(s, true); });
	if (online && m_results.empty()) list.Children().Append(Said(L"No results"));
	if (online || m_street) return;
	TextBlock globe, words;
	globe.Style(StyleOf(m_root, L"Glyph"));
	globe.Text(L"\uE774");
	globe.Width(32);
	globe.TextAlignment(TextAlignment::Center);
	globe.HorizontalAlignment(HorizontalAlignment::Left);
	words.Text(L"Search online");
	words.FontSize(14);
	words.VerticalAlignment(VerticalAlignment::Center);
	words.Margin({ 44, 0, 0, 0 });
	Grid both;
	both.Children().Append(globe);
	both.Children().Append(words);
	Button row;
	row.Style(StyleOf(m_root, L"Row"));
	row.Content(both);
	Automation::AutomationProperties::SetName(row, L"Search online");
	row.Click([this](auto&&, auto&&) { FindOnline(); });
	list.Children().Append(row);
}

// What and where a place is, and how far.
Button Chrome::PlaceRow(Spot const& spot, std::wstring const& line, std::wstring const& aside)
{
	auto const look = LookOf(spot);
	ContentControl icon;
	icon.Template(m_root.Resources().Lookup(box_value(look.icon)).as<ControlTemplate>());
	icon.Foreground(SolidColorBrush(Windows::UI::Colors::White()));
	icon.IsTabStop(false);
	icon.HorizontalAlignment(HorizontalAlignment::Center);
	icon.VerticalAlignment(VerticalAlignment::Center);
	Border tile;
	tile.Width(32);
	tile.Height(32);
	tile.Background(SolidColorBrush(look.color));
	tile.HorizontalAlignment(HorizontalAlignment::Left);
	tile.Child(icon);
	TextBlock name, about, side;
	name.Text(NameOf(spot));
	name.FontSize(14);
	name.TextTrimming(TextTrimming::CharacterEllipsis);
	about.Text(line);
	about.FontSize(12);
	about.Opacity(0.7);
	about.TextTrimming(TextTrimming::CharacterEllipsis);
	StackPanel both;
	both.VerticalAlignment(VerticalAlignment::Center);
	both.Margin({ 44, 0, aside.empty() ? 0.0 : 72.0, 0 });
	both.Children().Append(name);
	if (!line.empty()) both.Children().Append(about);
	side.Text(aside);
	side.FontSize(13);
	side.HorizontalAlignment(HorizontalAlignment::Right);
	side.VerticalAlignment(VerticalAlignment::Center);
	Grid all;
	all.Children().Append(tile);
	all.Children().Append(both);
	all.Children().Append(side);
	Button row;
	row.Style(StyleOf(m_root, L"Row"));
	row.Content(all);
	Automation::AutomationProperties::SetName(row, NameOf(spot) + L", " + line + L", " + aside);
	return row;
}

void Chrome::StartMeasure()
{
	if (!m_spot) return;
	m_line.clear();
	ShowBar(Bar::Measure);
	Measure(m_spot->Latitude, m_spot->Longitude);
}

bool Chrome::PickFirst()
{
	std::wstring const text(Find<TextBox>(L"Query").Text());
	if (text != m_resultsFor) // faster than the search
	{
		m_typing.Stop();
		m_picksFirst = true;
		FindNames(text);
		return true;
	}
	if (m_results.empty())
	{
		if (text.find_first_not_of(L' ') == text.npos) return false;
		FindOnline();
		return true;
	}
	auto const first = m_results.front();
	Select(first, true);
	return true;
}

void Chrome::Select(Spot const& spot, bool go)
{
	Rename(); // what is still being typed belongs to the place before
	if (go || m_pick != Pick::Nothing) m_recent.Add(spot);
	if (m_pick != Pick::Nothing)
	{
		if (m_pick == Pick::Via) AddStop(spot);
		else (m_pick == Pick::From ? m_from : m_to) = spot;
		EndSearch();
		if (m_bar == Bar::Aim) Back();
		FindRoute();
		return;
	}
	ShowSettings(false);
	m_spot = spot;
	m_details = {};
	m_more.clear();
	WriteMore();
	if (!spot.Name.empty() || (!spot.Kind.empty() && spot.Kind != L"here")) FindDetails(spot); // many places have no name
	BeginDepartures();
	EndSearch();
	ShowBar(Bar::Spot);
	Find<TextBlock>(L"SpotCopied").Text(L"\uE8C8");
	Find(L"SpotCopy").Visibility(Visibility::Collapsed);
	m_map.ShowPin(spot.Latitude, spot.Longitude);
	if (go)
	{
		m_map.IsFollowing(false);
		auto const v = Now();
		Go({ spot.Latitude, spot.Longitude, ZoomFor(spot.Kind), v.bearing, v.pitch });
	}
	ShowPlatforms(); // when they are known already
	Write();
	if (!go) Uncover(spot);
}

fire_and_forget Chrome::FindDetails(Spot spot)
{
	Cartograph::Maps::PlaceDetails details;
	MoreDetails more;
	try
	{
		details = co_await m_map.GetDetailsAsync(spot);
		for (auto const& one : co_await m_map.GetMoreAsync(spot)) more.emplace(one.Key(), one.Value());
	}
	catch (hresult_error const&) { co_return; } // already in the log
	if (!m_spot || *m_spot != spot || (details == Cartograph::Maps::PlaceDetails{} && more.empty())) co_return;
	m_details = details;
	m_more = std::move(more);
	WriteMore();
	Write();
	Uncover(spot);
}

Windows::Foundation::Point Chrome::OnScreen(Spot const& spot, View const& v) const
{
	constexpr double k = 3.14159265358979 / 180;
	double const world = 512 * std::exp2(v.zoom);
	auto const down = [&](double latitude) { return -std::asinh(std::tan(latitude * k)) / (2 * 3.14159265358979) * world; };
	double const x = (spot.Longitude - v.longitude) / 360 * world, y = down(spot.Latitude) - down(v.latitude), c = std::cos(v.bearing * k), s = std::sin(v.bearing * k);
	return { static_cast<float>(m_root.ActualWidth() / 2 + x * c + y * s), static_cast<float>(m_root.ActualHeight() / 2 + y * c - x * s) };
}

bool Chrome::InSight(Spot const& spot, bool soon) const // soon: once the map has come to rest
{
	auto const at = OnScreen(spot, soon ? Soon() : Now());
	if (at.X < 0 || at.Y < m_top || at.X > m_root.ActualWidth() || at.Y > m_root.ActualHeight()) return false;
	return m_wide ? at.X > m_sheet.ActualWidth() + 12 || at.Y > m_top + 8 + m_sheet.ActualHeight() : at.Y < m_root.ActualHeight() - m_sheet.ActualHeight();
}

// Moves the map when the sheet lies over the place. The tilt is left out, as the place only has to come into sight.
void Chrome::Uncover(Spot const& spot)
{
	m_sheet.UpdateLayout();
	auto const v = Soon(); // not a zoom that it only passes through
	auto const at = OnScreen(spot, v);
	bool const covered = m_wide ? at.X < m_sheet.ActualWidth() + 30 && at.Y < m_sheet.ActualHeight() + 80 : at.Y > m_root.ActualHeight() - m_sheet.ActualHeight() - 40;
	if (covered) Go({ spot.Latitude, spot.Longitude, v.zoom, v.bearing, v.pitch });
}

void Chrome::Deselect()
{
	m_line.clear();
	m_map.ShowLine({});
	if (m_below) { LeaveSpot(); return; }
	m_spot.reset();
	BeginDepartures();
	m_map.HidePin();
	ShowBar(m_tracks.IsOpen() ? Bar::Tracks : Bar::Home); // the place lay above it
	Write();
}

// ---- points of a route, on the map ----

void Chrome::AimAt(Spot const& spot)
{
	FindWhere(Pick::To);
	Aim(spot);
}

void Chrome::Aim(std::optional<Spot> const& at)
{
	auto const what = m_pick;
	EndSearch();
	m_pick = what;
	m_aimed.reset();
	m_map.IsFollowing(false);
	auto const& end = what == Pick::From ? m_from : m_to;
	auto const old = what != Pick::Via && end && !IsHere(end) ? end : std::optional<Spot>();
	if (what == Pick::To || (what == Pick::From && !m_to)) m_map.HidePin(); // the fixed one takes its place
	Find<ContentControl>(L"AimSign").Template(m_root.Resources().Lookup(box_value(what == Pick::From ? L"WayFrom" : what == Pick::To ? L"WayTo" : L"TurnStop")).as<ControlTemplate>());
	Find<TextBlock>(L"AimAt").Text(L"");
	Find<TextBlock>(L"AimName").Text(L"");
	ShowBar(Bar::Aim);
	auto const v = Now();
	if (at) Go({ at->Latitude, at->Longitude, v.zoom, v.bearing, v.pitch });
	else if (old)
	{
		if (!old->Name.empty() && !old->Kind.empty()) m_aimed = old;
		Go({ old->Latitude, old->Longitude, std::max(v.zoom, 16.0), v.bearing, v.pitch });
	}
	WriteAim();
}

void Chrome::WriteAim()
{
	auto const text = Coordinates(m_map.Latitude(), m_map.Longitude());
	if (Find<TextBlock>(L"AimAt").Text() == text) return;
	Find<TextBlock>(L"AimAt").Text(text);
	m_typing.Stop();
	m_typing.Start(); // the address, once the map rests
}

fire_and_forget Chrome::NameAim()
{
	auto const v = Now();
	auto const name = Find<TextBlock>(L"AimName");
	if (m_aimed && Meters(m_aimed->Latitude, m_aimed->Longitude, v.latitude, v.longitude) < 2) { SetText(name, NameOf(*m_aimed)); co_return; }
	Windows::Foundation::IReference<Spot> closest{ nullptr };
	try { closest = co_await m_map.GetClosestAsync(v.latitude, v.longitude); }
	catch (hresult_error const&) {} // already in the log
	if (m_bar != Bar::Aim || m_map.Latitude() != v.latitude || m_map.Longitude() != v.longitude) co_return; // it moved on
	SetText(name, closest ? NameOf(closest.Value()) : L"No address");
}

bool Chrome::HasDots(Bar bar) const
{
	return bar == Bar::Along || (bar == Bar::Spot && m_below == Bar::Along) || (bar == Bar::Layers && m_before != Bar::Layers && HasDots(m_before));
}

void Chrome::ShowSpot(Spot const& spot)
{
	if (!m_below)
	{
		m_below = m_bar;
		m_under = m_spot;
	}
	crashlog::Write(L"app: a place above the route");
	Select(spot, false);
}

void Chrome::LeaveSpot()
{
	m_spot = m_under;
	m_details = {};
	m_more.clear();
	ShowBar(*m_below);
	m_below.reset();
	m_under.reset();
	m_departing.Stop();
	m_ride = nullptr;
	DrawTrip();
	ShowEnd();
	if (m_from && m_to && !m_route && m_trips.empty() && (IsHere(m_from) || IsHere(m_to))) FindRoute(m_goLive); // the user's place may be known by now
}

void Chrome::Take(Pick what)
{
	if (!m_spot || !m_below) return;
	auto const spot = *m_spot;
	LeaveSpot();
	if (what == Pick::Via) AddStop(spot);
	else (what == Pick::From ? m_from : m_to) = spot;
	++m_alongs;
	ShowBar(Bar::Route);
	FindRoute(m_pausing);
}

void Chrome::AddStop(Spot const& spot)
{
	size_t best = m_vias.size();
	if (m_from && m_to)
	{
		std::vector<Spot> way{ Placed(*m_from) };
		way.insert(way.end(), m_vias.begin(), m_vias.end());
		way.push_back(Placed(*m_to));
		auto const apart = [](Spot const& a, Spot const& b) { return Meters(a.Latitude, a.Longitude, b.Latitude, b.Longitude); };
		double least = 1e18;
		for (size_t i = 0; i + 1 < way.size(); ++i)
			if (double const more = apart(way[i], spot) + apart(spot, way[i + 1]) - apart(way[i], way[i + 1]); more < least) { least = more; best = i; }
	}
	m_vias.insert(m_vias.begin() + best, spot);
}

void Chrome::ShowEnd()
{
	if (auto const& pin = m_to && !IsHere(m_to) ? m_to : m_from; pin && !IsHere(pin)) m_map.ShowPin(pin->Latitude, pin->Longitude);
	else m_map.HidePin();
}

// The likely one comes first, in blue: a stop of a complete route, or else the end that is still open.
void Chrome::OrderActions()
{
	bool const stop = m_below && m_from && m_to && !m_transit, from = m_below && !m_from && m_to;
	std::vector<wchar_t const*> order;
	if (stop) order.push_back(L"SpotStop");
	order.insert(order.end(), { from ? L"SpotFrom" : L"SpotRoute", from ? L"SpotRoute" : L"SpotFrom", L"SpotSave", L"SpotShare" });
	bool const saved = m_spot && Saved(*m_spot) != m_places.end(), pin = saved && !m_below;
	if (pin) order.push_back(L"SpotPin");
	if (!m_below) order.push_back(L"SpotMeasure"); // its line would lie among the routes
	order.push_back(L"SpotWhere");
	Find(L"SpotStop").Visibility(stop ? Visibility::Visible : Visibility::Collapsed);
	Find(L"SpotRename").Visibility(pin && (m_spot->Kind.empty() || m_spot->Kind == L"road") ? Visibility::Visible : Visibility::Collapsed); // others have a name of their own
	SetText(Find<TextBlock>(L"SpotSaveSign"), saved ? L"\uE735" : L"\uE734"); // a star, filled or not
	Automation::AutomationProperties::SetName(Find(L"SpotSave"), saved ? L"Remove" : L"Save");
	bool const pinned = saved && Windows::UI::StartScreen::SecondaryTile::Exists(TileId(*m_spot));
	SetText(Find<TextBlock>(L"SpotPinSign"), pinned ? L"\uE77A" : L"\uE718");
	Automation::AutomationProperties::SetName(Find(L"SpotPin"), pinned ? L"Unpin from Start" : L"Pin to Start");
	ToolTipService::SetToolTip(Find(L"SpotPin"), box_value(pinned ? L"Unpin from Start" : L"Pin to Start"));
	Find(L"SpotPin").Visibility(pin ? Visibility::Visible : Visibility::Collapsed);
	Find(L"SpotMeasure").Visibility(m_below ? Visibility::Collapsed : Visibility::Visible);
	auto const columns = Find<Grid>(L"SpotActions").ColumnDefinitions();
	for (uint32_t i = 0; i < columns.Size(); ++i)
	{
		if (i < order.size()) Grid::SetColumn(Find(order[i]), i);
		columns.GetAt(i).Width(GridLengthHelper::FromValueAndType(i >= order.size() ? 0 : i ? 1 : 1.5, GridUnitType::Star));
	}
	Brush const way = Find<Button>(L"SpotStop").Background(), none = Find<Button>(L"SpotSave").Background(), white = Find<TextBlock>(L"SpotStopSign").Foreground(), ink = Find<TextBlock>(L"SpotName").Foreground();
	for (auto const& [button, sign] : { std::pair{ L"SpotRoute", L"SpotRouteSign" }, { L"SpotFrom", L"SpotFromSign" } })
	{
		bool const first = std::wstring_view(order.front()) == button;
		Find<Button>(button).Background(first ? way : none);
		Find<ContentControl>(sign).Foreground(first ? white : ink);
	}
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

// For the tile: near what, and since when.
void Chrome::NoteCar(std::wstring const& place)
{
	auto const now = winrt::clock::now();
	using Windows::Globalization::DateTimeFormatting::DateTimeFormatter;
	Settings().Insert(L"car", box_value(place + L"\n" + DateTimeFormatter(L"dayofweek.abbreviated").Format(now) + L" " + Clock(now)));
}

// There is only one: where it stood before is of no use.
void Chrome::ForgetCar()
{
	std::erase_if(m_places, [](Place const& p) { return Daily(p.spot.Name) == 0; });
}

void Chrome::Rename()
{
	auto const box = Find<TextBox>(L"SpotNameBox");
	if (box.Visibility() == Visibility::Collapsed) return;
	box.Visibility(Visibility::Collapsed);
	Find(L"SpotDaily").Visibility(Visibility::Collapsed);
	Find(L"SpotName").Visibility(Visibility::Visible);
	auto const at = m_spot ? Saved(*m_spot) : m_places.end();
	if (at == m_places.end() || box.Text().empty() || box.Text() == Find<TextBlock>(L"SpotName").Text()) return;
	m_spot->Name = box.Text();
	m_spot->Kind = L"";
	at->spot = *m_spot;
	if (Daily(m_spot->Name) == 0)
	{
		NoteCar(std::wstring(Find<TextBlock>(L"SpotAddress").Text()));
		auto const car = *at;
		ForgetCar();
		m_places.push_back(car);
	}
	SavePlaces();
	Write();
}

// The tile opens the place again.
fire_and_forget Chrome::PinToStart()
{
	using namespace Windows::UI::StartScreen;
	if (!m_spot) co_return;
	auto const id = TileId(*m_spot);
	try
	{
		if (SecondaryTile::Exists(id)) co_await SecondaryTile(id).RequestDeleteAsync();
		else
		{
			auto const name = NameOf(*m_spot);
			wchar_t at[60];
			swprintf_s(at, L"geo:0,0?q=%.6f,%.6f", m_spot->Latitude, m_spot->Longitude);
			SecondaryTile const tile(id, name, at + (L"(" + Windows::Foundation::Uri::EscapeComponent(name)) + L")&kind=" + m_spot->Kind, Windows::Foundation::Uri(L"ms-appx:///Assets/Logo150.png"), TileSize::Square150x150);
			tile.VisualElements().ShowNameOnSquare150x150Logo(true);
			tile.VisualElements().Wide310x150Logo(Windows::Foundation::Uri(L"ms-appx:///Assets/Wide310.png"));
			tile.VisualElements().ShowNameOnWide310x150Logo(true);
			if (co_await tile.RequestCreateAsync()) WriteTiles();
		}
		OrderActions();
	}
	catch (hresult_error const&) {} // Start can't take it now; already in the log
}

void Chrome::OpenLink(std::wstring const& link)
{
	auto const value = [&](std::wstring_view name) {
		size_t const at = link.find(name);
		std::wstring text = at == link.npos ? L"" : link.substr(at + name.size(), link.find(L'&', at) - at - name.size());
		std::replace(text.begin(), text.end(), L'+', L' ');
		try { return std::wstring(Windows::Foundation::Uri::UnescapeComponent(text)); }
		catch (hresult_error const&) { return text; }
	};
	double latitude = 0, longitude = 0, zoom = 0;
	bool const drive = link.starts_with(L"ms-drive-to:"), walk = link.starts_with(L"ms-walk-to:");
	if (drive || walk)
	{
		latitude = std::wcstod(value(L"destination.latitude=").c_str(), nullptr);
		longitude = std::wcstod(value(L"destination.longitude=").c_str(), nullptr);
		if (!(std::abs(latitude) <= 85 && std::abs(longitude) <= 180) || (latitude == 0 && longitude == 0)) return;
	}
	else if (swscanf_s(link.c_str(), L"geo:%lf,%lf", &latitude, &longitude) != 2 || !(std::abs(latitude) <= 90 && std::abs(longitude) <= 180)) return;
	// It comes at any time, and ends what was going on.
	m_pick = Pick::Nothing;
	if (m_drive.IsOn()) EndDrive();
	m_spot.reset();
	EndRoute();
	if (drive || walk)
	{
		SetMode(drive ? Cartograph::Maps::RouteMode::Car : Cartograph::Maps::RouteMode::Foot);
		StartRoute({}, Spot{ hstring(value(L"destination.name=")), L"", latitude, longitude });
		return;
	}
	if (auto const z = link.find(L"z="); z != link.npos) swscanf_s(link.c_str() + z, L"z=%lf", &zoom);
	std::wstring label;
	if (auto const query = value(L"q="); !query.empty())
	{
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
	Select({ hstring(label), hstring(value(L"kind=")), latitude, longitude }, true);
	if (zoom >= 1) Go({ latitude, longitude, std::min(zoom, 20.0), 0, 0 });
}

// ---- routes ----

void Chrome::StartRoute(std::optional<Spot> from, std::optional<Spot> to)
{
	m_below.reset();
	m_from = std::move(from);
	m_to = std::move(to);
	if (m_to) m_recent.Add(*m_to);
	m_vias.clear();
	m_avoiding.Stop();
	m_tripTime.reset();
	m_tripArrive = false;
	Find(L"TripPanel").Visibility(Visibility::Collapsed);
	for (int i = 0; i < int(m_options.size()); ++i) m_options[size_t(i)] = DefaultOptions(static_cast<Cartograph::Maps::RouteMode>(i));
	ShowTurns(false);
	ShowAvoid(false);
	m_map.IsFollowing(false);
	ShowBar(Bar::Route);
	FindRoute();
}

void Chrome::ShowAvoid(bool show)
{
	Find<Primitives::ToggleButton>(L"RouteAvoid").IsChecked(show);
	Find(L"AvoidBar").Visibility(show ? Visibility::Visible : Visibility::Collapsed);
	if (show)
	{
		ShowOptions(Find<StackPanel>(L"AvoidPanel"), m_root.Resources(), m_mode, Options(), [this](auto const& options) { Avoid(options); });
		Find<ScrollViewer>(L"RouteScroll").ChangeView(nullptr, 0.0, nullptr, true);
	}
	WriteAvoid();
}

void Chrome::Avoid(Cartograph::Maps::RouteOptions const& options)
{
	if (Options() == options) return;
	Options() = options;
	WriteAvoid();
	m_avoiding.Stop();
	m_avoiding.Start();
}

void Chrome::WriteAvoid()
{
	auto const show = [this](wchar_t const* name, bool shown) { Find(name).Visibility(shown ? Visibility::Visible : Visibility::Collapsed); };
	bool const any = IsAny(Options());
	show(L"AvoidNone", !any);
	show(L"AvoidSome", any);
	show(L"AvoidKeep", !(Options() == DefaultOptions(m_mode)));
	show(L"AvoidAbout", m_route && m_route.LacksRoadData());
}

void Chrome::ShowKept(Cartograph::Maps::RouteMode mode)
{
	using Cartograph::Maps::RouteMode;
	for (auto const& [name, own] : { std::pair{ L"KeptCar", RouteMode::Car }, { L"KeptBike", RouteMode::Bike }, { L"KeptFoot", RouteMode::Foot } })
		Find<Primitives::ToggleButton>(name).IsChecked(own == mode);
	ShowOptions(Find<StackPanel>(L"KeptPanel"), m_root.Resources(), mode, DefaultOptions(mode), [this, mode](auto const& options) {
		// A route that is open follows, unless it was given options of its own.
		bool const same = m_options[size_t(mode)] == DefaultOptions(mode);
		KeepOptions(mode, options);
		if (!same) return;
		m_options[size_t(mode)] = options;
		if (mode != m_mode || m_bar != Bar::Route || m_transit) return;
		ShowAvoid(Find<Primitives::ToggleButton>(L"RouteAvoid").IsChecked().Value());
		m_avoiding.Stop();
		m_avoiding.Start();
	});
}

// Back to the place that it led to.
void Chrome::EndRoute()
{
	m_pausing = false;
	++m_routes; // what is still being searched comes too late
	m_below.reset();
	m_map.ShowDots({});
	m_map.CancelRoutes();
	m_route = nullptr;
	m_choices.clear();
	m_trips.clear();
	m_map.ShowRoutes(m_choices, 0);
	m_map.ShowLine({});
	BeginDepartures();
	if (!m_spot) { Deselect(); return; }
	ShowBar(Bar::Spot);
	m_map.ShowPin(m_spot->Latitude, m_spot->Longitude);
	ShowPlatforms();
	if (m_details == Cartograph::Maps::PlaceDetails{} && m_more.empty() && (!m_spot->Name.empty() || !m_spot->Kind.empty())) FindDetails(*m_spot);
	Write();
}

void Chrome::FindWhere(Pick what)
{
	m_pick = what;
	Search(L"");
	Find<TextBox>(L"Query").PlaceholderText(what == Pick::From ? L"From" : what == Pick::To ? L"To" : L"Stop");
	Find(L"QueryHere").Visibility(what != Pick::Via || m_here ? Visibility::Visible : Visibility::Collapsed);
}

// Only when it is asked for: the user's place may have nothing to do with the route.
void Chrome::UseHere(Pick what)
{
	if (what == Pick::Nothing) return;
	if (what == Pick::Via) { if (m_here) AddStop({ L"My location", L"", m_here->first, m_here->second }); }
	else
	{
		auto& end = what == Pick::From ? m_from : m_to;
		if (IsHere(end) && m_bar == Bar::Route) end.reset();
		else end = Spot{ L"My location", L"here", 0, 0 };
	}
	EndSearch();
	FindRoute();
}

Spot Chrome::Placed(Spot const& end) const
{
	auto s = end;
	if (IsHere(end) && m_here) std::tie(s.Latitude, s.Longitude) = *m_here;
	return s;
}

void Chrome::ListVias()
{
	auto const list = Find<StackPanel>(L"RouteVias");
	list.Children().Clear();
	for (size_t i = 0; i < m_vias.size(); ++i)
	{
		TextBlock name, cross;
		ContentControl via;
		via.Template(m_root.Resources().Lookup(box_value(L"TurnStop")).as<ControlTemplate>());
		via.VerticalAlignment(VerticalAlignment::Center);
		via.HorizontalAlignment(HorizontalAlignment::Left);
		via.Margin({ 10, 0, 0, 0 });
		via.IsTabStop(false);
		name.Text(NameOf(m_vias[i]));
		name.FontSize(14);
		name.TextTrimming(TextTrimming::CharacterEllipsis);
		name.VerticalAlignment(VerticalAlignment::Center);
		name.Margin({ 44, 0, 48, 0 });
		cross.Style(StyleOf(m_root, L"Glyph"));
		cross.Text(L"\uE738"); // a minus, as the cross above closes the route
		Button away;
		away.Style(StyleOf(m_root, L"Tool"));
		away.Height(40);
		away.HorizontalAlignment(HorizontalAlignment::Right);
		away.Content(cross);
		Automation::AutomationProperties::SetName(away, L"Remove stop");
		away.Click([this, i](auto&&, auto&&) {
			m_vias.erase(m_vias.begin() + i);
			FindRoute();
		});
		Grid line;
		line.Children().Append(via);
		line.Children().Append(name);
		line.Children().Append(away);
		list.Children().Append(line);
	}
}

void Chrome::WriteEnds()
{
	for (auto const& [name, dot, here, empty, end] : { std::tuple{ L"RouteFromText", L"RouteFromDot", L"RouteFromHere", L"From", &m_from }, { L"RouteToText", L"RouteToDot", L"RouteToHere", L"To", &m_to } })
	{
		auto const text = Find<TextBlock>(name);
		SetText(text, *end ? NameOf(**end) : empty);
		text.Opacity(*end ? 1 : 0.6);
		Find(dot).Opacity(IsHere(*end) ? 1 : 0);
		Find(here).Visibility(!*end || IsHere(*end) ? Visibility::Visible : Visibility::Collapsed); // a filled field needs its width for the name
	}
	ListVias();
}

fire_and_forget Chrome::NameEnds()
{
	int const mine = m_routes;
	std::vector<Spot> bare;
	auto const isBare = [](Spot const& s) { return s.Name.empty() && s.Kind.empty(); };
	for (auto const end : { &m_from, &m_to }) if (*end && isBare(**end)) bare.push_back(**end);
	for (auto const& v : m_vias) if (isBare(v)) bare.push_back(v);
	bool named = false;
	for (auto const& b : bare)
	{
		Windows::Foundation::IReference<Spot> closest{ nullptr };
		try { closest = co_await m_map.GetClosestAsync(b.Latitude, b.Longitude); }
		catch (hresult_error const&) {} // already in the log
		if (mine != m_routes) co_return; // the next search asks again
		if (!closest) continue;
		auto const give = [&](Spot& s) { if (isBare(s) && s.Latitude == b.Latitude && s.Longitude == b.Longitude) { s.Name = closest.Value().Name; s.Town = closest.Value().Town; named = true; } };
		for (auto const end : { &m_from, &m_to }) if (*end) give(**end);
		for (auto& v : m_vias) give(v);
	}
	if (!named) co_return;
	WriteEnds();
	ListSteps();
}

fire_and_forget Chrome::FindRoute(bool live)
{
	m_goLive = live;
	using Cartograph::Maps::RouteMode;
	int const mine = ++m_routes;
	auto const time = Find<TextBlock>(L"RouteTime"), about = Find<TextBlock>(L"RouteAbout");
	for (auto const& [name, mode] : { std::pair{ L"ByCar", RouteMode::Car }, { L"ByBike", RouteMode::Bike }, { L"OnFoot", RouteMode::Foot } })
		Find<Primitives::ToggleButton>(name).IsChecked(mode == m_mode && !m_transit);
	Find<Primitives::ToggleButton>(L"ByTransit").IsChecked(m_transit);
	Find(L"RouteAvoid").Visibility(m_transit ? Visibility::Collapsed : Visibility::Visible);
	if (m_transit) Find(L"AvoidBar").Visibility(Visibility::Collapsed); // it is about roads
	Find(L"RouteVias").Visibility(m_transit ? Visibility::Collapsed : Visibility::Visible);
	WriteTripTime();
	m_trips.clear();
	m_legsOpen = false;
	DrawTrip();
	WriteEnds();
	NameEnds();
	m_route = nullptr;
	m_choices.clear();
	m_map.ShowRoutes(m_choices, 0);
	ShowEnd();
	m_map.ShowLine({});
	ListRoutes();
	ListSteps();
	about.Text(L"");
	Find(L"RouteMaps").Visibility(Visibility::Collapsed);
	if (!m_from || !m_to)
	{
		bool installed = false;
		for (auto const& r : m_map.Regions()) installed = installed || r.HasPlaces;
		time.Text(L"Offline map required");
		Find(L"RouteMaps").Visibility(Visibility::Visible);
		if (installed || m_transit) Find(L"RouteState").Visibility(Visibility::Collapsed); // the empty field says it
		co_return;
	}
	if ((IsHere(m_from) || IsHere(m_to)) && !m_here)
	{
		time.Text(L"Locating\u2026");
		if (!m_location.IsOn()) m_location.Start();
		ShowLocating();
		co_return;
	}
	time.Text(L"Searching\u2026");
	if (m_transit) { FindTrips(0); co_return; }
	Cartograph::Maps::Route route{ nullptr };
	std::vector<Spot> ends{ Placed(*m_from) };
	ends.insert(ends.end(), m_vias.begin(), m_vias.end());
	ends.push_back(Placed(*m_to));
	std::vector<double> places;
	for (auto const& e : ends) places.insert(places.end(), { e.Latitude, e.Longitude });
	try { route = co_await m_map.FindRouteAsync(places, m_mode, std::nan(""), Options()); }
	catch (hresult_error const&) {} // already in the log
	if (mine != m_routes) co_return;
	if (!route)
	{
		m_pausing = false;
		time.Text(L"No route found");
		auto const regions = m_map.Regions();
		for (auto const& e : ends)
		{
			bool inside = false;
			for (auto const& r : regions) inside = inside || (r.HasPlaces && e.Latitude >= r.South && e.Latitude <= r.North && e.Longitude >= r.West && e.Longitude <= r.East);
			if (inside) continue;
			time.Text(L"Offline map required");
			about.Text(NameOf(e));
			Find(L"RouteMaps").Visibility(Visibility::Visible);
			break;
		}
		co_return;
	}
	m_choices = { route };
	Choose(0);
	Find<ScrollViewer>(L"RouteScroll").ChangeView(nullptr, 0.0, nullptr);
	if (m_bar == Bar::Route) ShowChoices();
	if (live && m_bar == Bar::Route) { StartDrive(); co_return; }
	if (m_pausing && m_bar == Bar::Route) { SearchAlong(Cartograph::Maps::Highlight::None); co_return; }
	// The others take longer, so they come after the first.
	try { for (auto const& other : co_await m_map.FindAlternativesAsync(route)) if (mine == m_routes) m_choices.push_back(other); }
	catch (hresult_error const&) {} // already in the log
	if (mine != m_routes || m_choices.size() < 2) co_return;
	Choose(0);
	if (m_bar == Bar::Route) ShowChoices();
}

void Chrome::ShowChoices()
{
	m_sheet.UpdateLayout();
	double south = 90, west = 180, north = -90, east = -180;
	for (auto const& r : m_choices)
	{
		south = std::min(south, r.South());
		west = std::min(west, r.West());
		north = std::max(north, r.North());
		east = std::max(east, r.East());
	}
	// The ends may lie far from any road.
	for (auto const& end : { m_from, m_to })
	{
		if (!end || (IsHere(end) && !m_here)) continue;
		auto const at = Placed(*end);
		south = std::min(south, at.Latitude);
		west = std::min(west, at.Longitude);
		north = std::max(north, at.Latitude);
		east = std::max(east, at.Longitude);
	}
	Show(south, west, north, east);
}

void Chrome::Choose(size_t index)
{
	if (index >= m_choices.size()) return;
	m_route = m_choices[index];
	WriteAvoid();
	m_map.ShowRoutes(m_choices, static_cast<uint32_t>(index));
	ListRoutes();
	ListSteps();
}

// For each route the street that sets it apart most from the others.
static std::vector<std::wstring> StreetsApart(std::vector<Cartograph::Maps::Route> const& routes)
{
	std::vector<std::map<std::wstring, double>> meters(routes.size());
	for (size_t i = 0; i < routes.size(); ++i) for (auto const& s : routes[i].Steps()) if (!s.Road.empty()) meters[i][std::wstring(s.Road)] += s.Meters;
	std::vector<std::wstring> streets(routes.size());
	for (size_t i = 0; i < routes.size(); ++i)
	{
		double best = 0;
		for (auto const& [name, here] : meters[i])
		{
			double there = 0;
			for (size_t k = 0; k < routes.size(); ++k) if (auto const it = meters[k].find(name); k != i && it != meters[k].end()) there = std::max(there, it->second);
			if (double const lead = here - 0.9 * there; lead > best) { best = lead; streets[i] = name; }
		}
	}
	return streets;
}

// Each route with its time, its main roads and a band that shows which kinds of road it takes, and for how long.
void Chrome::ListRoutes()
{
	if (m_transit) { ListTrips(); return; }
	auto const list = Find<StackPanel>(L"RouteOptions");
	list.Children().Clear();
	auto const shown = [](bool yes) { return yes ? Visibility::Visible : Visibility::Collapsed; };
	Find(L"RouteState").Visibility(shown(!m_route));
	Find(L"RouteTools").Visibility(shown(!!m_route));
	Find(L"RouteGoReal").Visibility(shown(IsHere(m_from)));
	Find(L"RouteGoLook").Visibility(shown(!IsHere(m_from)));
	auto const go = box_value(IsHere(m_from) ? L"Go" : L"Preview");
	ToolTipService::SetToolTip(Find(L"RouteGo"), go);
	Automation::AutomationProperties::SetName(Find(L"RouteGo"), unbox_value<hstring>(go));
	if (!m_route) return;
	bool const turns = Find<Primitives::ToggleButton>(L"RouteTurns").IsChecked().Value();
	auto const streets = StreetsApart({ m_choices.begin(), m_choices.end() });
	for (size_t i = 0; i < m_choices.size(); ++i)
	{
		auto const route = m_choices[i];
		bool const chosen = route == m_route;
		if (!chosen && turns) continue; // the turns take their place
		std::vector<std::pair<double, std::wstring>> roads; // meters on each
		std::vector<std::pair<double, Road>> band;
		auto signs = route.Against();
		for (auto const& s : route.Steps())
		{
			if (s.Turn == Cartograph::Maps::RouteTurn::Ferry) signs = signs | Cartograph::Maps::RoadTraits::Ferries;
			auto const numbers = Numbers(s.Ref);
			auto const road = numbers.empty() ? Road::Other : ClassOf(numbers.front());
			if (m_mode != Cartograph::Maps::RouteMode::Car) {} // the kind of road says little there
			else if (!band.empty() && band.back().second == road) band.back().first += s.Meters;
			else band.push_back({ s.Meters, road });
			if (numbers.empty()) continue;
			auto const it = std::find_if(roads.begin(), roads.end(), [&](auto const& r) { return r.second == numbers.front(); });
			if (it != roads.end()) it->first += s.Meters;
			else roads.push_back({ s.Meters, numbers.front() });
		}
		std::sort(roads.begin(), roads.end(), std::greater<>());

		TextBlock time, length, aside;
		time.Text(TimeText(route.Seconds()));
		time.FontSize(chosen ? 18 : 15);
		time.VerticalAlignment(VerticalAlignment::Center);
		time.FontWeight(chosen ? Windows::UI::Text::FontWeights::SemiBold() : Windows::UI::Text::FontWeights::Normal());
		time.Margin({ 0, 0, 12, 0 });
		StackPanel top;
		top.Orientation(Orientation::Horizontal);
		top.Children().Append(time);
		for (size_t r = 0; m_mode == Cartograph::Maps::RouteMode::Car && r < roads.size() && r < (chosen ? 2u : 1u); ++r) if (roads[r].first > route.Meters() * 0.1) top.Children().Append(Shield(roads[r].second));
		// What it could not keep clear of, and always a ferry: nobody here knows when it goes.
		for (auto const& t : TraitsOf(signs))
		{
			ContentControl sign;
			sign.Template(m_root.Resources().Lookup(box_value(t.icon)).as<ControlTemplate>());
			sign.Foreground(Find<TextBlock>(L"AvoidAbout").Foreground());
			sign.IsTabStop(false);
			sign.VerticalAlignment(VerticalAlignment::Center);
			sign.Margin({ 0, 0, 6, 0 });
			ToolTipService::SetToolTip(sign, box_value(t.word));
			Automation::AutomationProperties::SetName(sign, t.word);
			top.Children().Append(sign);
		}
		bool const climbs = route.HasHeights() && (m_mode != Cartograph::Maps::RouteMode::Car || m_options[0].MaxClimb > 0 || m_options[0].MaxDescent > 0);
		length.Text(Length(route.Meters()) + (climbs ? L"  \u2191 " + Length(route.Climb()) + (chosen ? L"  \u2193 " + Length(route.Descent()) : L"") : L""));
		length.FontSize(13);
		length.Opacity(chosen ? 0.7 : 1); // the whole row is paler
		auto const takes = std::chrono::duration_cast<Windows::Foundation::TimeSpan>(std::chrono::minutes(Minutes(route.Seconds())));
		auto const start = m_tripTime.value_or(winrt::clock::now()), end = m_tripArrive ? start - takes : start + takes;
		int const more = Minutes(route.Seconds()) - Minutes(m_route.Seconds()); // as the times are shown
		aside.Text(chosen ? hstring((!m_tripTime ? L"" : m_tripArrive ? L"Leave " : L"Arrive ") + Clock(end))
			: hstring(more == 0 ? std::wstring() : (more > 0 ? L"+" : L"\u2212") + TimeText(std::abs(more) * 60)));
		aside.FontSize(14);
		aside.HorizontalAlignment(HorizontalAlignment::Right);
		aside.VerticalAlignment(VerticalAlignment::Center);
		auto const profile = route.Profile();
		float low = 1e9f, high = -1e9f;
		if (chosen && climbs) for (auto const& p : profile) { low = std::min(low, p.Y); high = std::max(high, p.Y); }
		bool const hills = high - low >= 40; // the numbers say enough about a flat one
		double const clear = hills ? 24 : band.empty() ? 0 : 8; // of the band, or of the profile
		aside.Margin({ 0, 0, 0, clear });
		StackPanel both;
		both.VerticalAlignment(VerticalAlignment::Center);
		both.Margin({ 0, 0, 0, clear });
		both.Children().Append(top);
		length.VerticalAlignment(VerticalAlignment::Center);
		TextBlock street;
		street.Text(L"via " + streets[i]);
		street.FontSize(13);
		street.TextTrimming(TextTrimming::CharacterEllipsis);
		street.Margin({ 0, 0, 64, 0 }); // of the time at the right
		if (!streets[i].empty()) both.Children().Append(street);
		(chosen ? both : top).Children().Append(length); // the others are lower, so that four fit on a phone
		Grid stripes;
		stripes.Height(4);
		stripes.VerticalAlignment(VerticalAlignment::Bottom);
		for (auto const& [meters, road] : band)
		{
			ColumnDefinition column;
			column.Width(GridLengthHelper::FromValueAndType(std::max(1.0, meters), GridUnitType::Star));
			stripes.ColumnDefinitions().Append(column);
			Shapes::Rectangle part;
			part.Fill(SolidColorBrush(road == Road::Motorway ? Color{ 255, 46, 134, 222 } : road == Road::Federal ? Color{ 255, 232, 184, 0 } : Color{ 255, 140, 148, 158 }));
			Grid::SetColumn(part, static_cast<int32_t>(stripes.ColumnDefinitions().Size()) - 1);
			stripes.Children().Append(part);
		}
		Grid line;
		line.Children().Append(both);
		line.Children().Append(aside);
		line.Children().Append(stripes);
		if (hills)
		{
			Shapes::Polygon shape;
			shape.Points().Append({ 0, high - low });
			for (auto const& p : profile) shape.Points().Append({ p.X, high - p.Y });
			shape.Points().Append({ profile.GetAt(profile.Size() - 1).X, high - low });
			shape.Stretch(Stretch::Fill);
			shape.Height(std::min((high - low) / 4., 20.));
			shape.VerticalAlignment(VerticalAlignment::Bottom);
			shape.Fill(Find<Button>(L"RouteGo").Background());
			shape.Opacity(0.5);
			line.Children().Append(shape);
		}
		Button row;
		row.Style(StyleOf(m_root, L"Row"));
		row.Height((hills ? 82 : chosen ? 66 : 44) + (streets[i].empty() ? 0 : chosen ? 16 : 10));
		row.Opacity(chosen ? 1 : 0.85);
		row.Content(line);
		Automation::AutomationProperties::SetName(row, TimeText(route.Seconds()) + L", " + Length(route.Meters()) + (streets[i].empty() ? L"" : L", via " + streets[i]));
		row.Click([this, i](auto&&, auto&&) { Choose(i); });
		list.Children().Append(row);
	}
}

void Chrome::ShowTurns(bool show)
{
	Find<Primitives::ToggleButton>(L"RouteTurns").IsChecked(show);
	ListRoutes();
	ListSteps();
}

void Chrome::ListSteps()
{
	if (m_transit) return;
	auto const list = Find<StackPanel>(L"RouteSteps");
	list.Children().Clear();
	if (!m_route || !Find<Primitives::ToggleButton>(L"RouteTurns").IsChecked().Value()) return;
	std::vector<Cartograph::Maps::RouteStep> steps;
	for (auto const& s : m_route.Steps()) steps.push_back(s);
	std::vector<std::wstring> ends;
	for (auto const& v : m_vias) ends.push_back(NameOf(v));
	if (m_to) ends.push_back(NameOf(*m_to));
	for (size_t n = 0; n < steps.size(); ++n)
	{
		auto const& s = steps[n];
		using Cartograph::Maps::RouteTurn;
		auto const sign = Turn(s);
		ContentControl icon;
		ShowTurn(icon, m_root.Resources(), s);
		icon.IsTabStop(false);
		icon.VerticalAlignment(VerticalAlignment::Center);
		icon.HorizontalAlignment(HorizontalAlignment::Left);
		icon.Margin({ -4, 0, 0, 0 });
		TextBlock name, follow;
		// The arrow tells the turn, the name the way after it, and the line below for how long.
		auto words = WayOn(steps, n, ends);
		if (s.Turn == RouteTurn::Start)
		{
			if (s.Road.empty() && s.Toward.empty() && !words.empty()) words[0] = static_cast<wchar_t>(std::towlower(words[0]));
			words = Direction(s.Heading) + (words.empty() ? L"" : L" on " + words);
		}
		name.Text(words);
		name.FontSize(14);
		name.TextTrimming(TextTrimming::CharacterEllipsis);
		name.VerticalAlignment(VerticalAlignment::Center);
		Grid road;
		ColumnDefinition signs, rest;
		signs.Width(GridLengthHelper::Auto());
		road.ColumnDefinitions().Append(signs);
		road.ColumnDefinitions().Append(rest);
		StackPanel shields;
		shields.Orientation(Orientation::Horizontal);
		auto const numbers = Numbers(s.Ref);
		for (size_t i = 0; i < numbers.size() && i < 2; ++i) shields.Children().Append(Shield(numbers[i]));
		Grid::SetColumn(name, 1);
		road.Children().Append(shields);
		road.Children().Append(name);
		StackPanel text;
		text.VerticalAlignment(VerticalAlignment::Center);
		text.Margin({ 30, 0, 0, 0 });
		text.Children().Append(road);
		if (s.Turn != RouteTurn::Arrive)
		{
			follow.Text(Length(s.Meters) + (s.Turn == RouteTurn::Stop && !s.Road.empty() ? L" on " + std::wstring(s.Road) : s.Toward.empty() || words == s.Toward ? L"" : L" toward " + std::wstring(s.Toward)));
			follow.FontSize(12);
			follow.Opacity(0.7);
			follow.TextTrimming(TextTrimming::CharacterEllipsis);
			text.Children().Append(follow);
		}
		Grid line;
		line.Children().Append(icon);
		line.Children().Append(text);
		Button row;
		row.Style(StyleOf(m_root, L"Row"));
		row.Height(46);
		row.Content(line);
		Automation::AutomationProperties::SetName(row, sign.words + L", " + words + L", " + Length(s.Meters));
		row.Click([this, s](auto&&, auto&&) { Show(s.Latitude, s.Longitude, s.Latitude, s.Longitude); });
		list.Children().Append(row);
	}
}

void Chrome::StartDrive() { BeginDrive(IsHere(m_from) ? Drive::Kind::Live : Drive::Kind::Preview); }

void Chrome::Simulate(double skip)
{
	BeginDrive(Drive::Kind::Simulated);
	m_drive.Skip(skip);
}

void Chrome::BeginDrive(Drive::Kind kind)
{
	if (!m_route || m_drive.IsOn()) return;
	m_pausing = false;
	++m_routes; // no other routes any more
	m_map.CancelRoutes();
	auto stops = m_vias;
	stops.push_back(Placed(*m_to));
	ShowBar(Bar::Drive);
	m_sheet.UpdateLayout();
	m_drive.Start(m_route, std::move(stops), m_mode, Options(), kind);
	ShowLocating();
}

void Chrome::EndDrive()
{
	bool const arrived = m_drive.HasArrived();
	if (size_t const all = m_vias.size() + 1, left = m_drive.StopsLeft(); left && left < all) m_vias.erase(m_vias.begin(), m_vias.begin() + (all - left)); // where the user was already
	m_drive.Stop();
	m_night.reset();
	ApplyLook();
	m_map.HideLocation();
	if (m_here && m_location.IsOn()) m_map.ShowLocation(m_here->first, m_here->second, 0);
	m_sheet.as<Border>().UpdateLayout();
	ShowBar(Bar::Route);
	ShowLocating();
	if (arrived)
	{
		if (m_mode == Cartograph::Maps::RouteMode::Car && m_here)
		{
			ForgetCar(); // the user may have parked elsewhere since
			NoteCar(m_to ? NameOf(*m_to) : L"");
			m_places.push_back({ { L"My car", L"", m_here->first, m_here->second }, { m_here->first, m_here->second, 17, 0, 0 } });
			SavePlaces();
		}
		EndRoute();
		return;
	}
	if (IsHere(m_from)) { FindRoute(); return; } // from where the user is now
	m_map.ShowRoutes(m_choices, static_cast<uint32_t>(std::find(m_choices.begin(), m_choices.end(), m_route) - m_choices.begin()));
	ShowChoices();
}

void Chrome::SearchAlong(Cartograph::Maps::Highlight kind)
{
	if (!m_route) return;
	m_along = kind;
	SetDetour();
	m_searched = false;
	m_found.clear();
	Find<StackPanel>(L"AlongResults").Children().Clear();
	ShowBar(Bar::Along);
	FindAlong();
}

void Chrome::SetDetour()
{
	int32_t step = 0;
	// At most a quarter of the way, and for a walk no more than a kilometer.
	static constexpr double most[]{ 5000, 2000, 1000 };
	while (step < 7 && Detours[step + 1] <= std::min(most[int(m_mode)], m_route.Meters() / 4)) ++step;
	// What the user chose, unless this route is shorter than that.
	int32_t own = unbox_value_or<int32_t>(Settings().TryLookup(L"detour" + to_hstring(static_cast<int32_t>(m_mode))), -1);
	while (own > 0 && Detours[std::min(own, 7)] > m_route.Meters()) --own;
	m_settingDetour = true;
	Find<Slider>(L"Detour").Value(own < 0 ? step : std::min(own, 7));
	m_settingDetour = false;
}

fire_and_forget Chrome::FindAlong()
{
	using Cartograph::Maps::Highlight;
	int const mine = ++m_alongs;
	WriteFilters();
	auto const list = Find<StackPanel>(L"AlongResults");
	auto const say = [&](wchar_t const* words) {
		list.Children().Clear();
		list.Children().Append(Said(words));
	};
	auto const text = Find<TextBox>(L"AlongQuery").Text();
	m_searched = m_route && (!text.empty() || m_along != Highlight::None);
	Find(L"DetourRow").Visibility(m_searched ? Visibility::Visible : Visibility::Collapsed);
	SetText(Find<TextBlock>(L"KindCount"), L"");
	Arrange();
	if (!m_searched)
	{
		m_found.clear();
		m_map.ShowDots({});
		list.Children().Clear();
		ListKinds(list, [this](Highlight kind) { m_along = kind; FindAlong(); });
		co_return;
	}
	if (m_found.empty()) say(L"Searching\u2026"); // else the last ones stay until then
	auto const step = static_cast<size_t>(Find<Slider>(L"Detour").Value());
	Windows::Foundation::Collections::IVectorView<Cartograph::Maps::AlongSpot> found{ nullptr };
	try { found = co_await m_map.FindAlongAsync(m_route, text, m_along, Detours[step]); }
	catch (hresult_error const&) {} // already in the log
	if (mine != m_alongs || !HasDots(m_bar)) co_return;
	m_found.clear();
	if (found) for (auto const& f : found) m_found.push_back(f);
	// Map and list show the same ones: those with the shortest detours, if there are too many.
	constexpr size_t most = 300;
	auto closest = m_found;
	std::stable_sort(closest.begin(), closest.end(), [](auto const& a, auto const& b) { return a.DetourMeters < b.DetourMeters; });
	if (closest.size() > most)
	{
		closest.resize(most);
		double const limit = closest.back().DetourMeters;
		m_found.erase(std::remove_if(m_found.begin(), m_found.end(), [&](auto const& f) { return f.DetourMeters > limit; }), m_found.end());
	}
	std::vector<Spot> dots;
	double south = m_route.South(), west = m_route.West(), north = m_route.North(), east = m_route.East();
	for (auto const& f : closest)
	{
		dots.push_back(f.Spot);
		south = std::min(south, f.Spot.Latitude);
		north = std::max(north, f.Spot.Latitude);
		west = std::min(west, f.Spot.Longitude);
		east = std::max(east, f.Spot.Longitude);
	}
	m_map.ShowDots(dots); // the first ones lie on top
	SetText(Find<TextBlock>(L"KindCount"), m_found.empty() ? std::wstring() : std::to_wstring(m_found.size()) + L" along route");
	if (m_found.empty()) { say(L"No results"); co_return; }
	list.Children().Clear();
	m_listed = 0;
	ListFound();
	Find<ScrollViewer>(L"AlongScroll").ChangeView(nullptr, 0.0, nullptr, true);
	m_sheet.UpdateLayout();
	Show(south, west, north, east);
}

// The next ones, as far as the list is scrolled: all at once would take a phone too long.
void Chrome::ListFound()
{
	auto const list = Find<StackPanel>(L"AlongResults");
	std::vector<std::pair<Button, Cartograph::Maps::AlongSpot>> rows;
	for (size_t const end = std::min(m_found.size(), m_listed + 25); m_listed < end; ++m_listed)
	{
		auto const f = m_found[m_listed];
		auto const price = f.Spot.Kind == L"fuel" ? m_prices.Text(f.Spot) : std::wstring();
		auto const row = PlaceRow(f.Spot, Length(f.MetersFromStart) + (IsHere(m_from) ? L"" : L" from start") + (price.empty() ? L"" : L", " + price), f.DetourMeters < 50 || f.DetourSeconds < 30 ? std::wstring() : L"+" + TimeText(f.DetourSeconds));
		row.Click([this, spot = f.Spot](auto&&, auto&&) { ShowSpot(spot); }); // its first button adds the stop
		list.Children().Append(row);
		if (price.empty()) rows.emplace_back(row, f);
	}
	// Prices around the first of them that has none: the next station counts most, and more would be too many requests.
	auto const without = std::find_if(rows.begin(), rows.end(), [](auto const& r) { return r.second.Spot.Kind == L"fuel"; });
	auto const at = without == rows.end() ? std::nullopt : std::optional(without->second.Spot);
	TellHours(std::move(rows));
	if (at && HavePrices(ChosenFuels())) m_prices.Want(at->Latitude, at->Longitude);
}

// Whether they are open when the user gets there, if the trip began now.
fire_and_forget Chrome::TellHours(std::vector<std::pair<Button, Cartograph::Maps::AlongSpot>> rows)
{
	int const mine = m_alongs;
	for (auto const& [row, f] : rows)
	{
		co_await ReadHours(f.Spot);
		if (mine != m_alongs || !m_route) co_return;
		bool open = true;
		auto hours = OpenOf(f.Spot, open, f.MetersFromStart / std::max(1.0, m_route.Meters()) * m_route.Seconds());
		if (!hours.empty()) hours[0] = static_cast<wchar_t>(std::towlower(hours[0]));
		if (auto const gist = GistOf(f.Spot); !gist.empty()) hours = hours.empty() || hours == L"open 24 hours" ? gist : hours + L", " + gist; // last, as a narrow row ends early
		if (hours.empty()) continue;
		auto const about = row.Content().as<Grid>().Children().GetAt(1).as<StackPanel>().Children().GetAt(1).as<TextBlock>();
		about.Text(about.Text() + L", " + hours);
		Automation::AutomationProperties::SetName(row, Automation::AutomationProperties::GetName(row) + L", " + hours);
		if (!open) Pale(row);
	}
}

void Chrome::Show(double south, double west, double north, double east, double most)
{
	constexpr double pi = 3.14159265358979;
	auto const down = [](double latitude) { return 0.5 - std::asinh(std::tan(latitude * pi / 180)) / (2 * pi); };
	double const aside = m_wide ? m_sheet.ActualWidth() + 12 : 0, below = m_wide ? 0 : m_sheet.ActualHeight() + 32, top = m_top + 16; // clear of the scale and the clock
	double const tools = m_right + 60; // the buttons at the right
	double const width = std::max(60.0, m_root.ActualWidth() - aside - tools - 48), height = std::max(60.0, m_root.ActualHeight() - below - top - 64);
	double const zoom = std::clamp(std::log2(std::min(width / std::max(1e-9, (east - west) / 360), height / std::max(1e-9, down(south) - down(north))) / 512), 2.0, most);
	double const world = 512 * std::exp2(zoom);
	// The middle of the free part goes to the middle of the area.
	double const x = (west + east) / 2 - (aside - tools) / 2 / world * 360, y = (down(south) + down(north)) / 2 + (below - top) / 2 / world;
	Go({ std::atan(std::sinh((0.5 - y) * 2 * pi)) * 180 / pi, x, zoom, 0, 0 });
}

// ---- offline maps ----

// North up and flat, so that the frame is the area.
void Chrome::ChooseArea()
{
	if (m_bar == Bar::Drive) return;
	ShowSettings(false);
	EndSearch();
	m_before = m_bar;
	m_map.IsFollowing(false);
	auto const v = Now();
	Go({ v.latitude, v.longitude, v.zoom, 0, 0 });
	ShowBar(Bar::Area);
	Write();
}

Chrome::Area Chrome::Framed() const
{
	constexpr double pi = 3.14159265358979;
	auto const v = Now();
	auto const m = Find(L"Frame").Margin();
	double const world = 512 * std::exp2(v.zoom), width = m_root.ActualWidth(), height = m_root.ActualHeight();
	double const middle = std::asinh(std::tan(v.latitude * pi / 180));
	// Both corners from the middle of the map, turned when the user has turned it: the area then holds the whole frame.
	double const c = std::cos(v.bearing * pi / 180), s = std::sin(v.bearing * pi / 180);
	Area a{ 90, 180, -90, -180 };
	for (double const x : { m.Left - width / 2, width / 2 - m.Right })
		for (double const y : { m.Top - height / 2, height / 2 - m.Bottom })
		{
			double const longitude = v.longitude + (x * c - y * s) / world * 360, latitude = std::atan(std::sinh(middle - (x * s + y * c) / world * 2 * pi)) * 180 / pi;
			a = { std::min(a.south, latitude), std::min(a.west, longitude), std::max(a.north, latitude), std::max(a.east, longitude) };
		}
	return { std::max(a.south, -85.0), std::max(a.west, -180.0), std::min(a.north, 85.0), std::min(a.east, 180.0) };
}

void Chrome::WriteArea()
{
	auto const v = Now();
	std::wstring const place(m_map.Place());
	SetText(Find<TextBlock>(L"AreaName"), place.empty() ? Coordinates(v.latitude, v.longitude) : place);
	auto const a = Framed();
	// Far out the count would not even fit.
	uint32_t const tiles = v.zoom < 6 || a.south >= a.north || a.west >= a.east ? UINT32_MAX : m_map.CountTiles(a.south, a.west, a.north, a.east);
	bool const fits = tiles <= m_map.OfflineLimit();
	wchar_t text[160];
	// A tile takes 15 KB on average over a whole state, but the middle of Dresden took 145 KB.
	double const least = std::max(1.0, tiles * 0.0145), most = least + std::min(tiles, 300u) * 0.13;
	if (fits) swprintf_s(text, L"%.0f\u2013%.0f MB", least, most);
	else swprintf_s(text, L"Area too large");
	if (!m_loadingArea) SetText(Find<TextBlock>(L"AreaAbout"), text);
	Find<Button>(L"AreaLoad").IsEnabled(fits && !m_loadingArea);
	Find<Button>(L"AreaLoad").Opacity(fits && !m_loadingArea ? 1 : 0.4);
}

fire_and_forget Chrome::LoadArea()
{
	if (m_loadingArea) co_return;
	m_loadingArea = true;
	auto const a = Framed();
	auto const name = Find<TextBlock>(L"AreaName").Text();
	auto const about = Find<TextBlock>(L"AreaAbout");
	WriteArea();
	about.Text(L"Starting\u2026");
	std::wstring problem;
	try { co_await m_map.DownloadRegionAsync(name, a.south, a.west, a.north, a.east); }
	catch (hresult_error const& e) { problem = L"Download failed: " + std::wstring(e.message()); }
	m_loadingArea = false;
	if (m_bar != Bar::Area) co_return; // the user went on
	WriteArea();
	if (!problem.empty()) about.Text(problem);
	else
	{
		ShowBar(m_before);
		ShowSettings(true); // the list shows how far it is
	}
}

// One row for each region, whether it is here or can be: its state, and the one thing to do about it.
// A tap on one that is here tells what its size is made of.
void Chrome::ShowRegions(bool again)
{
	using Cartograph::Maps::OfflineRegion;
	using Cartograph::Maps::RegionState;
	auto const regions = m_map.Regions();
	bool loading = false, same = regions.Size() == m_regions.size();
	for (uint32_t i = 0; i < regions.Size(); ++i)
	{
		auto const r = regions.GetAt(i);
		loading = loading || r.State == RegionState::Loading;
		same = same && m_regions[i].first.Id == r.Id && m_regions[i].first.State == r.State && m_regions[i].first.HasPlaces == r.HasPlaces;
	}
	// The download stops when the screen goes dark.
	if (loading && !m_awake) { m_awake = Windows::System::Display::DisplayRequest(); m_awake.RequestActive(); }
	else if (!loading && m_awake) { m_awake.RequestRelease(); m_awake = nullptr; }

	auto const offer = [this](hstring const& source) { return std::find_if(m_offers.begin(), m_offers.end(), [&](auto const& o) { return !source.empty() && o.Id == source; }); };
	if (!same || again)
	{
		auto const list = Find<StackPanel>(L"Regions");
		list.Children().Clear();
		m_regions.clear();
		auto const tool = [&](wchar_t const* glyph, hstring const& label) {
			TextBlock sign;
			sign.Style(StyleOf(m_root, L"Glyph"));
			sign.Text(glyph);
			Button b;
			b.Style(StyleOf(m_root, L"Tool"));
			b.Content(sign);
			Automation::AutomationProperties::SetName(b, label);
			return b;
		};
		auto const soft = [] {
			TextBlock text;
			text.FontSize(13);
			text.Opacity(0.7);
			text.TextTrimming(TextTrimming::CharacterEllipsis);
			return text;
		};
		// The row with its name; the button at its end, if any, is what to do.
		auto const add = [&](hstring const& title, TextBlock const& about, Button const& action) {
			TextBlock name;
			name.Text(title);
			name.FontSize(15);
			name.TextTrimming(TextTrimming::CharacterEllipsis);
			StackPanel both;
			both.Children().Append(name);
			both.Children().Append(about);
			Button row;
			row.Style(StyleOf(m_root, L"Row"));
			row.Content(both);
			Grid line;
			ColumnDefinition rest, end;
			end.Width(GridLengthHelper::Auto());
			line.ColumnDefinitions().Append(rest);
			line.ColumnDefinitions().Append(end);
			line.Children().Append(row);
			if (action) { Grid::SetColumn(action, 1); line.Children().Append(action); }
			list.Children().Append(line);
			return row;
		};
		auto const install = [&](Cartograph::Maps::RegionOffer const& o, wchar_t const* glyph, wchar_t const* verb) {
			auto const b = tool(glyph, verb + o.Name);
			b.IsEnabled(m_installing.empty());
			b.Opacity(m_installing.empty() ? 1 : 0.4);
			b.Click([this, id = o.Id](auto&&, auto&&) { Install(id); });
			return b;
		};

		for (OfflineRegion const& r : regions)
		{
			Button action{ nullptr };
			if (r.State != RegionState::Ready)
			{
				bool const pauses = r.State == RegionState::Loading;
				action = tool(pauses ? L"\uE769" : L"\uE768", pauses ? L"Pause" : L"Resume");
				action.Click([this, id = r.Id, pauses](auto&&, auto&&) { pauses ? m_map.PauseRegion(id) : m_map.ResumeRegion(id); });
			}
			else if (auto const o = offer(r.Source); o != m_offers.end() && o->Newer) action = install(*o, L"\uE895", L"Update ");
			auto const about = soft();
			add(r.Name, about, action).Click([this, id = r.Id](auto&&, auto&&) {
				m_opened = m_opened == id ? 0 : id;
				ShowRegions(true);
			});
			m_regions.emplace_back(r, about);
			if (m_opened != r.Id) continue;

			StackPanel parts;
			parts.VerticalAlignment(VerticalAlignment::Center);
			auto const part = [&](std::wstring const& text) { auto const t = soft(); t.Text(text); parts.Children().Append(t); };
			part(L"Map " + Megabytes(r.Bytes - r.PlacesBytes) + (r.FromCarto ? L", CARTO" : L", OpenFreeMap"));
			if (r.PlacesBytes) part(L"Places and roads " + Megabytes(r.PlacesBytes));
			auto const see = tool(L"", L"Show on map");
			ContentControl eye;
			eye.Template(m_root.Resources().Lookup(box_value(L"Eye")).as<ControlTemplate>());
			eye.IsTabStop(false);
			see.Content(eye);
			see.Click([this, r](auto&&, auto&&) {
				ShowSettings(false);
				m_map.IsFollowing(false);
				Show(r.South, r.West, r.North, r.East);
			});
			auto const bin = tool(L"\uE74D", L"Delete");
			MenuFlyoutItem remove;
			remove.Text(L"Delete");
			remove.Click([this, id = r.Id](auto&&, auto&&) { m_map.RemoveRegion(id); });
			MenuFlyout menu;
			menu.Items().Append(remove);
			bin.Flyout(menu);
			StackPanel tools;
			tools.Orientation(Orientation::Horizontal);
			tools.HorizontalAlignment(HorizontalAlignment::Right);
			tools.Children().Append(see);
			tools.Children().Append(bin);
			Grid detail;
			detail.Padding({ 14, 0, 0, 8 });
			detail.Children().Append(parts);
			detail.Children().Append(tools);
			list.Children().Append(detail);
		}
		for (auto const& o : m_offers)
		{
			if (std::any_of(m_regions.begin(), m_regions.end(), [&](auto const& r) { return r.first.Source == o.Id; })) continue;
			auto const about = soft();
			about.Text(m_installing == o.Id ? std::wstring(L"Starting\u2026") : Megabytes(o.Bytes) + L" + map");
			add(o.Name, about, install(o, L"\uE896", L"Download ")).Click([this, id = o.Id](auto&&, auto&&) { Install(id); });
		}
		if (!same && Find(L"Settings").Visibility() == Visibility::Visible) ShowOffers();
	}
	for (uint32_t i = 0; i < regions.Size(); ++i)
	{
		auto const r = regions.GetAt(i);
		std::wstring text = Megabytes(r.Bytes);
		if (r.State == RegionState::Ready)
		{
			if (auto const o = offer(r.Source); o != m_offers.end() && o->Newer) text += m_installing == o->Id ? L", updating" : L", update " + Megabytes(o->Bytes);
		}
		else text = (r.State == RegionState::Loading ? L"" : r.State == RegionState::Paused ? L"Paused, " : L"Failed, ") + std::to_wstring(r.Tiles ? unsigned(100.0 * r.TilesReady / r.Tiles) : 0) + L" %, " + text;
		SetText(m_regions[i].second, text);
	}
}

void Chrome::OpenRegion(uint32_t id)
{
	m_opened = id;
	ShowRegions(true);
}

fire_and_forget Chrome::ShowOffers()
{
	std::vector<Cartograph::Maps::RegionOffer> offers;
	bool reached = true;
	try { for (auto const& o : co_await m_map.GetRegionOffersAsync()) offers.push_back(o); }
	catch (hresult_error const&) { reached = false; }
	if (reached) m_offers = std::move(offers);
	auto const about = Find<TextBlock>(L"RegionsAbout");
	about.Text(L"No connection");
	about.Visibility(reached ? Visibility::Collapsed : Visibility::Visible);
	ShowRegions(true);
}

fire_and_forget Chrome::Install(hstring id)
{
	if (!m_installing.empty()) co_return;
	m_installing = id;
	ShowRegions(true);
	std::wstring problem;
	try { co_await m_map.InstallRegionAsync(id); }
	catch (hresult_error const& e) { problem = L"Download failed: " + std::wstring(e.message()); }
	m_installing.clear();
	if (problem.empty())
	{
		ShowOffers();
		if (m_bar == Bar::Route && !m_route && m_trips.empty()) FindRoute(); // it may have been missing for this
		co_return;
	}
	ShowRegions(true);
	auto const about = Find<TextBlock>(L"RegionsAbout");
	about.Text(problem);
	about.Visibility(Visibility::Visible);
}

// ---- my location ----

// Off, following, off again; a map that was dragged away first comes back.
void Chrome::LocateClick()
{
	if (m_bar == Bar::Drive) { m_drive.Recenter(); ShowLocating(); return; }
	if (m_location.IsOn() && m_map.IsFollowing() && !m_tracks.IsRecording())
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

void Chrome::ShowLocating()
{
	Find(L"LocateFill").Opacity(!m_location.IsOn() ? 0 : m_map.IsFollowing() ? 1 : 0.6);
	// While navigating it is the way back, and stays out of sight until then.
	Find(L"Locate").Parent().as<FrameworkElement>().Visibility(m_bar == Bar::Drive && m_map.IsFollowing() ? Visibility::Collapsed : Visibility::Visible);
}

fire_and_forget Chrome::TellRefused()
{
	TextBlock about;
	about.Text(L"Turn on location access in Windows settings.");
	about.TextWrapping(TextWrapping::Wrap);
	ContentDialog dialog;
	dialog.RequestedTheme(m_root.RequestedTheme());
	dialog.Title(box_value(L"Location is off"));
	dialog.Content(about);
	dialog.PrimaryButtonText(L"Settings");
	dialog.SecondaryButtonText(L"Cancel");
	try
	{
		if (co_await dialog.ShowAsync() == ContentDialogResult::Primary) co_await Windows::System::Launcher::LaunchUriAsync(Windows::Foundation::Uri(L"ms-settings:privacy-location"));
	}
	catch (hresult_error const&) {} // another dialog is open
}

// ---- places ----

std::vector<Chrome::Place>::iterator Chrome::Saved(Spot const& spot)
{
	return std::find_if(m_places.begin(), m_places.end(), [&](Place const& p) { return Same(p.spot.Latitude, spot.Latitude) && Same(p.spot.Longitude, spot.Longitude); });
}

static hstring PlacesSetting(int part) { return part ? L"places" + to_hstring(part) : hstring(L"places"); }

// A line for each: the view, the name and the kind, which older lines lack.
void Chrome::LoadPlaces()
{
	std::wstring text;
	for (int i = 0;; ++i)
	{
		auto const part = Settings().TryLookup(PlacesSetting(i));
		if (!part) break;
		text += unbox_value_or<hstring>(part, L"");
	}
	for (size_t at = 0; at < text.size();)
	{
		size_t const end = std::min(text.find(L'\n', at), text.size()), tab = text.find(L'\t', at);
		Place p;
		if (tab < end && FromText(text.c_str() + at, p.view))
		{
			size_t const second = std::min(text.find(L'\t', tab + 1), end);
			p.spot = { hstring(text.substr(tab + 1, second - tab - 1)), hstring(second < end ? text.substr(second + 1, end - second - 1) : L""), p.view.latitude, p.view.longitude };
			m_places.push_back(std::move(p));
		}
		at = end + 1;
	}
}

fire_and_forget Chrome::ExportPlaces()
{
	std::vector<Gpx::Place> places;
	for (auto const& p : m_places) places.push_back({ to_string(NameOf(p.spot)), to_string(p.spot.Kind), p.spot.Latitude, p.spot.Longitude });
	try
	{
		Windows::Storage::Pickers::FileSavePicker picker;
		picker.FileTypeChoices().Insert(L"GPX", single_threaded_vector<hstring>({ L".gpx" }));
		picker.SuggestedFileName(L"Places");
		if (auto const file = co_await picker.PickSaveFileAsync()) co_await Windows::Storage::FileIO::WriteTextAsync(file, to_hstring(GpxOf(places)));
	}
	catch (hresult_error const&) {} // already in the log
}

void Chrome::SavePlaces()
{
	// One setting holds 8 KB, which is 4,000 letters, so there are as many as it takes.
	std::wstring text;
	int parts = 0;
	for (auto const& p : m_places)
	{
		std::wstring name = NameOf(p.spot).substr(0, 80);
		std::replace_if(name.begin(), name.end(), [](wchar_t c) { return c == L'\n' || c == L'\t'; }, L' ');
		auto const line = ToText(p.view) + L'\t' + name + L'\t' + std::wstring(p.spot.Kind) + L'\n';
		if (text.size() + line.size() > 3900) Settings().Insert(PlacesSetting(parts++), box_value(std::exchange(text, {})));
		text += line;
	}
	Settings().Insert(PlacesSetting(parts++), box_value(text));
	for (; Settings().HasKey(PlacesSetting(parts)); ++parts) Settings().Remove(PlacesSetting(parts));
	WriteTiles();
}

void Chrome::WriteTiles()
{
	std::vector<StopTile> stops;
	std::wstring car;
	for (auto const& p : m_places)
	{
		if (Daily(p.spot.Name) == 0) car = unbox_value_or<hstring>(Settings().TryLookup(L"car"), L"");
		if (Cartograph::Maps::MapView::CategoryOf(p.spot.Kind) != Cartograph::Maps::Highlight::Stops) continue;
		stops.push_back({ p.spot, L"" });
		if (auto const id = TileId(p.spot); Windows::UI::StartScreen::SecondaryTile::Exists(id)) stops.push_back({ p.spot, id });
	}
	UpdateTiles(m_map, std::move(stops), std::move(car));
}

// ---- settings ----

void Chrome::ShowSettings(bool show)
{
	auto const page = Find(L"Settings");
	if (show && page.Visibility() == Visibility::Collapsed) Appear(page);
	page.Visibility(show ? Visibility::Visible : Visibility::Collapsed);
	Find<Button>(L"AreaChoose").IsEnabled(m_bar != Bar::Drive);
	Find<Button>(L"SimulateRow").IsEnabled(m_route && (m_bar == Bar::Route || m_bar == Bar::Along));
	if (show) { ShowOffers(); ShowKept(m_mode); Find<ToggleSwitch>(L"VoiceRow").IsOn(!m_drive.IsMute()); }
	ColorBars();
}

bool Chrome::WantsDark()
{
	auto const look = static_cast<Look>(unbox_value_or<int32_t>(Settings().TryLookup(L"look"), 0));
	return look == Look::System ? Windows::UI::ViewManagement::UISettings().GetColorValue(Windows::UI::ViewManagement::UIColorType::Background).R < 128 : look == Look::Dark;
}

void Chrome::SetLook(Look look, bool remember)
{
	m_look = look;
	if (remember) Settings().Insert(L"look", box_value(static_cast<int32_t>(look)));
	for (auto const& [name, own] : { std::pair{ L"LookSystem", Look::System }, { L"LookLight", Look::Light }, { L"LookDark", Look::Dark } })
		Find<Primitives::ToggleButton>(name).IsChecked(own == look);
	ApplyLook();
}

// The rim of a shadow, which fades out over Reach. It lies all around a panel and never below it, where it would darken the glass.
namespace
{
	constexpr int Reach = 20;

	Grid ShadowRim()
	{
		auto const ink = [](double away) { return static_cast<uint8_t>(std::lround(255 * 0.5 * std::erfc(away / 9) * (1 - away / Reach))); };
		Media::Imaging::WriteableBitmap corner(Reach, Reach); // the lower right one
		auto* pixel = reinterpret_cast<uint32_t*>(corner.PixelBuffer().data());
		for (int y = 0; y < Reach; ++y) for (int x = 0; x < Reach; ++x) *pixel++ = uint32_t(ink(std::min<double>(Reach, std::hypot(x + 0.5, y + 0.5)))) << 24;
		corner.Invalidate();
		Grid rim;
		for (int i = 0; i < 3; ++i)
		{
			auto const size = i == 1 ? GridLengthHelper::FromValueAndType(1, GridUnitType::Star) : GridLengthHelper::FromPixels(Reach);
			ColumnDefinition column;
			column.Width(size);
			rim.ColumnDefinitions().Append(column);
			RowDefinition row;
			row.Height(size);
			rim.RowDefinitions().Append(row);
		}
		for (int i = 0; i < 9; ++i)
		{
			int const x = i % 3, y = i / 3;
			if (x == 1 && y == 1) continue;
			Shapes::Rectangle part;
			if (x != 1 && y != 1)
			{
				Media::ImageBrush brush;
				brush.ImageSource(corner);
				part.Fill(brush);
				Media::ScaleTransform turned;
				turned.ScaleX(x - 1);
				turned.ScaleY(y - 1);
				part.RenderTransformOrigin({ 0.5f, 0.5f });
				part.RenderTransform(turned);
			}
			else
			{
				Media::LinearGradientBrush brush;
				brush.StartPoint({ x ? 0.f : 1.f, y ? 0.f : 1.f });
				brush.EndPoint({ x == 2 ? 1.f : 0.f, y == 2 ? 1.f : 0.f });
				for (int k = 0; k <= 5; ++k)
				{
					Media::GradientStop stop;
					stop.Offset(k / 5.0);
					stop.Color({ ink(Reach * k / 5.0), 0, 0, 0 });
					brush.GradientStops().Append(stop);
				}
				part.Fill(brush);
			}
			Grid::SetColumn(part, x);
			Grid::SetRow(part, y);
			rim.Children().Append(part);
		}
		return rim;
	}
}

// A shadow below each thing above the map. Builds before 14393 have only the edges.
void Chrome::CastShadows()
{
	using Windows::UI::Xaml::Hosting::ElementCompositionPreview;
	static constexpr wchar_t const* names[]{ L"Sheet", L"Compass", L"LocateBox", L"ToolBox", L"Zoom", L"DriveGround", L"CreditAll", L"Scale", L"CreditPlate", L"WindowButtons" }; // the last three cast none
	auto const host = Find<Canvas>(L"Shadows");
	if (m_shadows.empty())
	{
		static bool const can = Windows::Foundation::Metadata::ApiInformation::IsTypePresent(L"Windows.UI.Composition.CompositionCapabilities"); // blur, see GlassNow
		if (can) m_blurs = ElementCompositionPreview::GetElementVisual(host).Compositor().CreateContainerVisual();
		for (auto const name : names)
		{
			Shadow s{ Find(name) };
			if (m_shadows.size() < std::size(names) - 3)
			{
				s.rim = ShadowRim();
				s.rim.Visibility(Visibility::Collapsed);
				host.Children().Append(s.rim);
			}
			if (can)
			{
				s.blur = m_blurs.Compositor().CreateSpriteVisual();
				m_blurs.Children().InsertAtTop(s.blur);
			}
			m_shadows.push_back(s);
		}
		if (can) ElementCompositionPreview::SetElementChildVisual(host, m_blurs);
		PaintGlass();
	}
	double const strength = m_root.RequestedTheme() == ElementTheme::Dark ? 0.8 : 0.4;
	for (auto& s : m_shadows)
	{
		// Seen only if all that it lies in is.
		bool seen = true;
		for (auto e = s.of; e && e != m_root; e = Media::VisualTreeHelper::GetParent(e).try_as<FrameworkElement>()) seen = seen && e.Visibility() == Visibility::Visible;
		Windows::Foundation::Rect box{};
		if (seen)
		{
			auto const at = s.of.TransformToVisual(m_root).TransformPoint({ 0, 0 });
			box = { at.X, at.Y, static_cast<float>(s.of.ActualWidth()), static_cast<float>(s.of.ActualHeight()) };
		}
		if (s.rim && s.rim.Opacity() != strength) s.rim.Opacity(strength);
		if (box == s.box) continue;
		s.box = box;
		bool const any = box.Width > 0 && box.Height > 0;
		if (s.rim)
		{
			s.rim.Visibility(any ? Visibility::Visible : Visibility::Collapsed);
			Canvas::SetLeft(s.rim, box.X - Reach);
			Canvas::SetTop(s.rim, box.Y - Reach);
			s.rim.Width(box.Width + 2 * Reach);
			s.rim.Height(box.Height + 2 * Reach);
		}
		if (s.blur)
		{
			s.blur.IsVisible(any);
			s.blur.Offset({ box.X, box.Y, 0 });
			s.blur.Size({ box.Width, box.Height });
		}
	}
}

void Chrome::SetGlass(int step)
{
	for (int i = 0; i < 3; ++i) Find<Primitives::ToggleButton>(clears[i]).IsChecked(i == step);
	m_clear = step;
	PaintGlass();
}

// What lies over the map lets it through, as much as chosen, but not where all eyes belong on the words: on the way, and in the
// search that fills a phone's screen. In pure black the panels to read from stay black until the most is chosen, or their
// pixels would not be off; the buttons and the panels that soon go again don't.
void Chrome::PaintGlass()
{
	bool const dark = m_root.RequestedTheme() == ElementTheme::Dark, black = m_black && dark, brief = m_bar == Bar::Layers || m_bar == Bar::Measure || m_bar == Bar::Aim || m_bar == Bar::Area;
	std::wstring why;
	auto glass = !m_clear || m_bar == Bar::Drive || (!m_wide && m_bar == Bar::Search) || m_contrast.HighContrast() ? Glass::Solid : m_blursAlways ? Glass::Blurred : GlassNow(why);
	if (glass == Glass::Blurred && (!m_blurs || m_blurFails)) glass = Glass::Clear;
	if (glass == Glass::Blurred && (!m_blur || m_blurIsDark != dark)) try
	{
		m_blur = BlurBrush(m_blurs.Compositor(), dark);
		m_blurIsDark = dark;
		for (auto const& s : m_shadows) s.blur.Brush(m_blur);
	}
	catch (hresult_error const& e)
	{
		m_blurFails = true;
		glass = Glass::Clear;
		crashlog::Write(L"blur: " + std::wstring(e.message()));
	}
	bool const solid = glass == Glass::Solid || (black && !brief && m_clear < 2), blurred = glass == Glass::Blurred, most = m_clear == 2;
	if (m_blurs) m_blurs.IsVisible(blurred);
	auto const looks = m_root.Resources().ThemeDictionaries();
	// Without blur the map's lines stay sharp below the words, which need more of the tint then.
	auto const paint = [&](wchar_t const* brush, int cover) {
		auto const set = [&](wchar_t const* look, Color color) { looks.Lookup(box_value(look)).as<ResourceDictionary>().Lookup(box_value(brush)).as<SolidColorBrush>().Color(color); };
		auto const a = static_cast<uint8_t>(cover);
		set(L"Light", { a, 255, 255, 255 });
		set(L"Dark", m_black ? Color{ a, 0, 0, 0 } : Color{ a, 32, 38, 45 });
	};
	int const panel = solid ? 255 : blurred ? (most ? 50 : 165) : most ? 155 : 222, button = glass == Glass::Solid ? 255 : blurred ? (most ? 40 : 140) : most ? 125 : 200;
	paint(L"Glass", panel);
	paint(L"Float", button);
	std::wstring const now = L"glass: step " + std::to_wstring(m_clear) + L", panels " + std::to_wstring(panel * 100 / 255) + L" %, buttons " + std::to_wstring(button * 100 / 255) + L" %, " + (glass == Glass::Solid ? L"solid" : blurred ? L"blurred" : L"no blur") + (why.empty() ? L"" : L": " + why);
	if (now != m_glass) crashlog::Write(now);
	m_glass = now;
}

// Dark panels in black, for screens whose black pixels are off. The edges are what tells them apart then.
void Chrome::SetBlack(bool black)
{
	auto const dark = m_root.Resources().ThemeDictionaries().Lookup(box_value(L"Dark")).as<ResourceDictionary>();
	auto const paint = [&](wchar_t const* name, Color color) { dark.Lookup(box_value(name)).as<SolidColorBrush>().Color(color); };
	Color const none{ 255, 0, 0, 0 };
	paint(L"Ground", black ? none : Color{ 255, 11, 13, 16 });
	paint(L"Surface", black ? none : Color{ 255, 32, 38, 45 });
	paint(L"Raised", black ? Color{ 70, 0, 0, 0 } : Color{ 14, 192, 216, 240 });
	paint(L"Edge", black ? Color{ 255, 92, 103, 115 } : Color{ 255, 74, 85, 98 });
	m_drive.Black(black);
	m_black = black;
	PaintGlass();
}

void Chrome::ApplyLook()
{
	bool const dark = m_look == Look::System && m_night ? *m_night : m_look == Look::System ? m_system.GetColorValue(Windows::UI::ViewManagement::UIColorType::Background).R < 128 : m_look == Look::Dark;
	m_map.IsDark(dark);
	m_root.RequestedTheme(dark ? ElementTheme::Dark : ElementTheme::Light);
	ColorTimes(dark);
	m_drive.Look(dark);
	PaintGlass();
	if (m_bar == Bar::Spot) OrderActions(); // in the colors of this look
	ColorBars();
}

void Chrome::ColorBars()
{
	bool const dark = m_root.RequestedTheme() == ElementTheme::Dark;
	// On narrow windows the sign lies under them.
	Color const ink = m_bar == Bar::Drive && !m_wide && Find(L"Settings").Visibility() == Visibility::Collapsed ? m_drive.Ink() : dark ? Color{ 255, 232, 234, 237 } : Color{ 255, 35, 39, 44 }, clear{ 0, 0, 0, 0 };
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

void Chrome::ShowSource()
{
	bool const own = !m_map.CartoKey().empty();
	Find<TextBlock>(L"Source").Text(own ? L"CARTO" : L"OpenFreeMap");
	Find(L"KeyOffline").Visibility(own ? Visibility::Visible : Visibility::Collapsed);
	Automation::AutomationProperties::SetName(Find(L"SourceRow"), own ? L"Change CARTO key" : L"Add CARTO key");
}

void Chrome::ShowStats(bool show)
{
	m_showStats = show;
	Find(L"Stats").Visibility(show ? Visibility::Visible : Visibility::Collapsed);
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
