// Everything around the map: a sheet that says where the map is and holds places and settings, and the map's tools.
// On narrow windows the sheet rises from the bottom edge, on wide ones it is a card in the corner.
#pragma once
#include <unknwn.h>
#include <inspectable.h>
#include "Location.h"
#include <functional>
#include <optional>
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
	bool Back();       // closes what is in front; false when there is nothing to close

	void Search(std::wstring const& text); // opens the search
	void OpenGeo(std::wstring const& link); // "geo:51.05,13.74?q=..."
	void Highlight(winrt::Cartograph::Maps::Highlight kind);

	static bool LastView(View& view); // where the map was when the app was left
	void SaveView() const;

private:
	using Element = winrt::Windows::UI::Xaml::FrameworkElement;
	template <typename T = Element> T Find(wchar_t const* name) const { return m_root.FindName(name).as<T>(); }
	View Now() const { return { m_map.Latitude(), m_map.Longitude(), m_map.Zoom(), m_map.Bearing(), m_map.Pitch() }; }
	void Go(View const& v) { m_map.MoveTo(v.latitude, v.longitude, v.zoom, v.bearing, v.pitch); }

	enum class Bar { Chips, Search, Spot, Measure };
	void ShowBar(Bar bar);
	void EndSearch();
	winrt::fire_and_forget FindNames(std::wstring text);
	void Select(winrt::Cartograph::Maps::Spot const& spot, bool go);
	void Deselect();
	void Measure(double latitude, double longitude);
	void ShowMeasured();
	void Share();
	void AddPlace(std::wstring name, View const& view);
	void LocateClick();
	void ShowLocating();
	winrt::fire_and_forget TellRefused();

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
	Location m_location;
	std::optional<std::pair<double, double>> m_here;
	std::optional<winrt::Cartograph::Maps::Spot> m_spot;
	std::vector<double> m_line; // latitude, longitude, latitude...
	std::vector<winrt::Cartograph::Maps::Spot> m_results;
	winrt::Windows::UI::Xaml::DispatcherTimer m_typing;
	Bar m_bar{ Bar::Chips };
	double m_keyboard{}; // height of the part that the keyboard covers
	Look m_look{ Look::System };
	bool m_open{}, m_wide{}, m_dragging{}, m_logStats{}, m_showStats{};
	double m_hidden{};     // how much of the open sheet lies below the edge when it is closed
	double m_zoomGoal{};   // of the last press, so that quick presses add up
	uint64_t m_zoomedAt{};
};
