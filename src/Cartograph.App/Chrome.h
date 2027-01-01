// Everything around the map: a sheet that says where the map is and holds places and settings, and the map's tools.
// On narrow windows the sheet rises from the bottom edge, on wide ones it is a card in the corner.
#pragma once
#include <unknwn.h>
#include <inspectable.h>
#include <functional>
#include <string>
#include <vector>
#include <winrt/Cartograph.Maps.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.UI.ViewManagement.h>
#include <winrt/Windows.UI.Xaml.h>
#include <winrt/Windows.UI.Xaml.Controls.h>
#include <winrt/Windows.UI.Xaml.Media.h>
#include <winrt/Windows.UI.Xaml.Shapes.h>

struct View { double latitude, longitude, zoom, bearing, pitch; };

struct Chrome
{
	Chrome(winrt::Cartograph::Maps::MapView map, bool logStats);

	winrt::Windows::UI::Xaml::Controls::Grid Root() const { return m_root; }
	std::function<void()> showLog, askForKey;

	enum class Look { System, Light, Dark };
	void SetLook(Look look, bool remember);
	void Open(bool open);
	bool IsOpen() const { return m_open; }
	void ShowSource(); // after the key changed

	static bool LastView(View& view); // where the map was when the app was left
	void SaveView() const;

private:
	using Element = winrt::Windows::UI::Xaml::FrameworkElement;
	template <typename T = Element> T Find(wchar_t const* name) const { return m_root.FindName(name).as<T>(); }
	View Now() const { return { m_map.Latitude(), m_map.Longitude(), m_map.Zoom(), m_map.Bearing(), m_map.Pitch() }; }
	void Go(View const& v) { m_map.MoveTo(v.latitude, v.longitude, v.zoom, v.bearing, v.pitch); }

	void Arrange();
	void Settle(bool open, double from); // slides the sheet to its place
	void Rest();
	void TurnCompass();
	void Write();
	void ZoomBy(double step);
	void NorthUp();
	void Key(winrt::Windows::UI::Core::KeyEventArgs const& e);
	void ShowStats(bool show);
	void Tick();
	void ApplyLook();

	struct Place { std::wstring name; View view; };
	void LoadPlaces();
	void SavePlaces();
	void ListPlaces();

	winrt::Cartograph::Maps::MapView m_map;
	winrt::Windows::UI::Xaml::Controls::Grid m_root{ nullptr };
	Element m_sheet{ nullptr }, m_content{ nullptr };
	winrt::Windows::UI::Xaml::Media::TranslateTransform m_slide{ nullptr };
	winrt::Windows::UI::Xaml::Media::Animation::Storyboard m_sliding{ nullptr };
	winrt::Windows::UI::Xaml::DispatcherTimer m_writing, m_ticking;
	winrt::Windows::UI::ViewManagement::UISettings m_system;
	std::vector<Place> m_places;
	Look m_look{ Look::System };
	bool m_open{}, m_wide{}, m_dragging{}, m_logStats{}, m_showStats{};
	double m_hidden{};     // how much of the open sheet lies below the edge when it is closed
	double m_zoomGoal{};   // of the last press, so that quick presses add up
	uint64_t m_zoomedAt{};
};
