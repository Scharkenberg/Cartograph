// Everything around the map: the sheet, the map's tools, and the settings on a page of their own.
// The sheet holds one thing at a time: the way to places, the search, the chosen place, what is measured,
// or the area to download.
// On narrow windows it lies at the bottom edge, on wide ones in the corner.
#pragma once
#include <unknwn.h>
#include <inspectable.h>
#include "Drive.h"
#include "Glass.h"
#include "Location.h"
#include "PlaceCard.h"
#include "Recent.h"
#include "RouteOptions.h"
#include "Tracks.h"
#include <array>
#include <functional>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>
#include <winrt/Cartograph.Maps.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.System.Display.h>
#include <winrt/Windows.UI.Composition.h>
#include <winrt/Windows.UI.ViewManagement.h>
#include <winrt/Windows.UI.Xaml.h>
#include <winrt/Windows.UI.Xaml.Controls.h>
#include <winrt/Windows.UI.Xaml.Controls.Primitives.h>
#include <winrt/Windows.UI.Xaml.Media.h>
#include <winrt/Windows.UI.Xaml.Shapes.h>

struct View { double latitude, longitude, zoom, bearing, pitch; };

struct Chrome
{
	Chrome(winrt::Cartograph::Maps::MapView map, bool logStats);

	winrt::Windows::UI::Xaml::Controls::Grid Root() const { return m_root; }
	std::function<void()> showLog, askForKey, askForPriceKey;

	enum class Look { System, Light, Dark };
	void SetLook(Look look, bool remember);
	void SetBlack(bool black); // the panels in dark mode
	void SetGlass(int step); // 0 solid, 2 the most see-through
	void BlurAlways() { m_blursAlways = true; PaintGlass(); } // also where Windows calls it slow, for tests
	void OpenRegion(uint32_t id); // tells what its size is made of
	void StartMeasure(); // from the chosen place
	static bool WantsDark(); // as the user chose, for a page without a map
	void ShowSettings(bool show);
	void UseFuels(uint32_t fuels); // what the user's car takes: those of Prices.h
	void SetPriceKey(winrt::hstring const& key, bool check); // for fuel prices in Germany
	void Pretend(std::wstring const& answer) { m_prices.pretend = answer; } // see Prices
	void ShowSource(); // after the key changed
	bool Back();       // closes what is in front; false when there is nothing to close

	void Search(std::wstring const& text, bool keyboard = true); // opens the search
	bool PickFirst(); // of what was found
	winrt::fire_and_forget FindOnline(); // the words of the search, in the whole world
	winrt::fire_and_forget PickNumber(std::wstring number); // of the first street that was found
	void ChooseArea(); // to download
	void SearchAlong(winrt::Cartograph::Maps::Highlight kind); // along the route
	void ShowLayers(); // the choice of what the map shows
	void ShowTurns(bool show); // of the route
	// Either end can be left open, and is then asked for.
	void StartRoute(std::optional<winrt::Cartograph::Maps::Spot> from, std::optional<winrt::Cartograph::Maps::Spot> to);
	void AimAt(winrt::Cartograph::Maps::Spot const& spot); // for the destination
	void ShowSpot(winrt::Cartograph::Maps::Spot const& spot); // above the route, which stays
	std::optional<winrt::Cartograph::Maps::Spot> const& Chosen() const { return m_spot; }
	void StartDrive(); // along the route: live from where the user is, else a preview of its turns
	void Simulate(double skip = 0); // a made-up drive, for tests
	void ShowAvoid(bool show); // the options of this route
	void Avoid(winrt::Cartograph::Maps::RouteOptions const& options); // on this route
	void SetMode(winrt::Cartograph::Maps::RouteMode mode) { m_mode = mode; SetTransit(false); } // of the next route
	void SetTransit(bool on); // public transport instead
	void SetTime(winrt::Windows::Foundation::DateTime time, bool arrive); // of the open route, or else of the open stop
	void OpenTrip();
	::Tracks& MyTracks() { return m_tracks; }
	void OpenLink(std::wstring const& link); // "geo:51.05,13.74?q=..." or "ms-drive-to:?destination.latitude=51.05&..."
	void Highlight(winrt::Cartograph::Maps::Highlight kind);

	static bool LastView(View& view); // where the map was when the app was left
	void SaveView() const;

private:
	using Element = winrt::Windows::UI::Xaml::FrameworkElement;
	template <typename T = Element> T Find(wchar_t const* name) const { return m_root.FindName(name).as<T>(); }
	View Now() const { return { m_map.Latitude(), m_map.Longitude(), m_map.Zoom(), m_map.Bearing(), m_map.Pitch() }; }
	void Go(View const& v) { m_map.MoveTo(v.latitude, v.longitude, v.zoom, v.bearing, v.pitch); m_goal = v; m_went = GetTickCount64(); }
	View Soon() const { return GetTickCount64() - m_went < 700 ? m_goal : Now(); } // where the map is, or is on its way to

	enum class Bar { Home, Search, Spot, Measure, Area, Route, Along, Layers, Drive, Aim, Tracks };
	void ShowBar(Bar bar);
	void EndSearch();
	winrt::fire_and_forget AddNumber(winrt::Cartograph::Maps::Spot street); // goes on with its house numbers
	winrt::fire_and_forget FindNames(std::wstring text);
	void ListNames(bool online); // what was found for them
	void Select(winrt::Cartograph::Maps::Spot const& spot, bool go);
	void Deselect();
	winrt::fire_and_forget FindDetails(winrt::Cartograph::Maps::Spot spot);
	void Measure(double latitude, double longitude);
	void ShowMeasured();

	enum class Pick { Nothing, From, To, Via };
	void EndRoute();
	winrt::Cartograph::Maps::RouteOptions& Options() { return m_options[size_t(m_mode)]; }
	void WriteAvoid();
	void ShowKept(winrt::Cartograph::Maps::RouteMode mode); // the defaults, in the settings
	winrt::fire_and_forget FindRoute(bool live = false); // and then begins to navigate
	void BeginDrive(Drive::Kind kind);

	// Public transport: Trips.cpp.
	void StartTrips();
	void DrawTrip();
	void BeginDepartures(); // of the chosen place, if it is a stop
	winrt::fire_and_forget FindDepartures();
	void ListDepartures();
	winrt::fire_and_forget FindPlatforms();
	winrt::fire_and_forget FindLines();
	void ListLines(winrt::Windows::UI::Xaml::Controls::StackPanel const& list);
	void ShowPlatforms(); // brings them into sight when the whole stop is chosen
	void ShowHalt(winrt::Cartograph::Maps::ConnectionStop const& stop);
	void ListPlatforms(winrt::Windows::UI::Xaml::Controls::StackPanel const& list);
	winrt::fire_and_forget ShowRide(winrt::Cartograph::Maps::Departure departure);
	void WriteTripTime();
	void SetTripTime(std::optional<winrt::Windows::Foundation::DateTime> time, bool arrive);
	void WriteDepartTime();
	void SetDepartTime(std::optional<winrt::Windows::Foundation::DateTime> time);
	winrt::fire_and_forget FindTrips(int more);
	winrt::fire_and_forget RenewTrips(); // with the delays of now
	void ShowTrip();
	void ListTrips();
	void ListLegs(winrt::Windows::UI::Xaml::Controls::StackPanel const& list, winrt::Cartograph::Maps::Connection const& trip);

	void FindWhere(Pick what); // searches for an end of the route or a stop
	void Aim(std::optional<winrt::Cartograph::Maps::Spot> const& at); // chooses it on the map, which moves under a fixed pin
	void WriteAim();
	winrt::fire_and_forget NameAim();
	void Take(Pick what); // the chosen place, for the route that it was opened from
	void LeaveSpot(); // back to that route
	void AddStop(winrt::Cartograph::Maps::Spot const& spot); // where it is the least detour
	void ShowEnd(); // the pin at the route's destination, or else at its start
	bool HasDots(Bar bar) const; // of the search along the route
	void OrderActions();
	void WriteEnds();
	void UseHere(Pick what); // the user's place, for that end or stop
	winrt::Cartograph::Maps::Spot Placed(winrt::Cartograph::Maps::Spot const& end) const; // with where the user is now, if it is that
	void ListVias();
	winrt::fire_and_forget FindAlong();
	void ListFound();
	void SetDetour(); // that suits the route and the way of travel
	winrt::fire_and_forget NameEnds(); // those that are only a point on the map
	void ListRoutes(); // the chosen one and the others
	void Choose(size_t route);
	void ShowChoices(); // all of them, on the map
	void ListSteps();
	winrt::Windows::UI::Xaml::Controls::Button PlaceRow(winrt::Cartograph::Maps::Spot const& spot, std::wstring const& line, std::wstring const& aside);
	void Show(double south, double west, double north, double east, double most = 17); // in the part of the map that is free

	struct Area { double south, west, north, east; };
	Area Framed() const; // what the frame on the map holds
	void WriteArea();
	winrt::fire_and_forget LoadArea();
	void ShowRegions(bool again = false); // after they changed, or again with what else is known
	winrt::fire_and_forget ShowOffers(); // ready-made regions, from the network
	winrt::fire_and_forget Install(winrt::hstring id);
	void Share();
	winrt::fire_and_forget PinToStart();
	void ForgetCar();
	void NoteCar(std::wstring const& place);
	void Rename(); // a saved place, to what was typed
	void Uncover(winrt::Cartograph::Maps::Spot const& spot);
	void LocateClick();
	void ShowLocating();
	winrt::fire_and_forget TellRefused();

	void Arrange();
	void Clear();
	void TurnCompass();
	void WriteOrigin(); // offline or online, and whose map
	void ShowCredit(bool all);
	void Write(bool moved = false); // moved: only the map
	void WriteSpot();
	winrt::Cartograph::Maps::Address m_around; // the one on the card
	void WriteMore(); // what a station sells, and other details of the place
	void WritePrices(); // on the map and the card
	void WantPrices(); // for what the map or the card shows
	void MakeFilters();
	void ListKinds(winrt::Windows::UI::Xaml::Controls::StackPanel const& list, std::function<void(winrt::Cartograph::Maps::Highlight)> choose);
	void MakeChips(); // as many as fit, and the way to all
	void WriteFilters(); // the chosen kind, in place of the choice
	winrt::fire_and_forget FindNear(); // places of the chosen kind, around the middle of the map
	void ListNear(bool again = true);
	winrt::fire_and_forget FindHours(std::vector<winrt::Cartograph::Maps::Spot> places);
	winrt::Windows::Foundation::IAsyncAction ReadHours(winrt::Cartograph::Maps::Spot spot);
	winrt::fire_and_forget TellHours(std::vector<std::pair<winrt::Windows::UI::Xaml::Controls::Button, winrt::Cartograph::Maps::AlongSpot>> rows);
	std::wstring GistOf(winrt::Cartograph::Maps::Spot const& spot) const; // see Gist; once it was read
	std::wstring OpenOf(winrt::Cartograph::Maps::Spot const& spot, bool& open, double ahead = 0) const; // in so many seconds, as far as its hours are known
	winrt::Windows::Foundation::Point OnScreen(winrt::Cartograph::Maps::Spot const& spot, View const& v) const; // leaves out the tilt
	double Across() const; // the map from corner to corner, in meters
	bool InSight(winrt::Cartograph::Maps::Spot const& spot, bool soon = false) const; // on the free part of the map
	void ZoomBy(double step);
	void NorthUp();
	bool Pan(int right, int down);
	void Key(winrt::Windows::UI::Core::KeyEventArgs const& e);
	void ShowStats(bool show);
	void Tick();
	void ApplyLook();
	void CastShadows();
	void ColorTimes(bool dark);
	void PaintGlass();
	void ColorBars(); // the clock and the window's buttons
	void EndDrive();

	struct Place { winrt::Cartograph::Maps::Spot spot; View view; };
	std::vector<Place>::iterator Saved(winrt::Cartograph::Maps::Spot const& spot);
	void LoadPlaces();
	void SavePlaces();
	void WriteTiles(); // of Start
	winrt::fire_and_forget ExportPlaces(); // as .gpx, which Tracks reads

	winrt::Cartograph::Maps::MapView m_map;
	winrt::Windows::UI::Xaml::Controls::Grid m_root{ nullptr };
	Element m_sheet{ nullptr };
	winrt::Windows::UI::Xaml::DispatcherTimer m_writing, m_ticking, m_crediting;
	winrt::Windows::UI::ViewManagement::UISettings m_system;
	std::vector<Place> m_places;
	Recent m_recent;
	Location m_location;
	::Drive m_drive;
	::Tracks m_tracks;
	bool m_goLive{}; // once the route is found
	bool m_pausing{}; // the user looks for a place to stop at, and then the navigation goes on
	bool m_rough{}; // the user's place is known only to some hundred meters
	std::optional<std::pair<double, double>> m_here;
	std::optional<winrt::Cartograph::Maps::Spot> m_spot;
	winrt::Cartograph::Maps::PlaceDetails m_details; // of the spot
	MoreDetails m_more;
	Prices m_prices;
	winrt::Windows::UI::Xaml::DispatcherTimer m_pricing, m_nearing; // until the map has come to rest
	size_t m_chips{}; // that fit into the row
	std::vector<winrt::Cartograph::Maps::Spot> m_near; // of the chosen kind, the nearest first
	std::wstring m_nearRows; // what their list shows
	int m_nears{}; // searches for them so far
	size_t m_nearRowsMost{ 50 }; // grows when the list is scrolled to its end
	bool m_nearMost{}; // there are more than FindNearbyAsync gives
	std::unordered_map<std::wstring, int> m_posts; // how many more chargers stand beside one, by point and name
	struct Known { winrt::hstring hours; std::wstring gist; };
	std::unordered_map<std::wstring, Known> m_hours; // by point and name; empty for most
	bool m_folded{}; // without their list
	std::vector<std::pair<uint32_t, winrt::Windows::UI::Xaml::Controls::Primitives::ToggleButton>> m_fuels; // in the settings
	std::optional<winrt::Cartograph::Maps::Spot> m_from, m_to; // of the route; of the kind "here": the user's place
	winrt::Cartograph::Maps::Route m_route{ nullptr }; // the chosen one
	std::vector<winrt::Cartograph::Maps::Route> m_choices; // it and the alternatives
	winrt::Cartograph::Maps::RouteMode m_mode{};
	bool m_transit{}, m_legsOpen{}, m_tripArrive{}, m_settingTrip{}, m_allDepartures{}, m_departuresKnown{};
	std::vector<winrt::Cartograph::Maps::Connection> m_trips;
	size_t m_trip{}; // the chosen one
	winrt::Cartograph::Maps::Connection m_reminded{ nullptr }; // the one with notifications
	uint64_t m_tripsAt{}; // when they were asked for, in milliseconds since Windows started
	std::optional<winrt::Windows::Foundation::DateTime> m_tripTime, m_departTime; // of the route, and of the departures at a stop; none: now
	std::vector<winrt::Cartograph::Maps::Departure> m_departures;
	winrt::Cartograph::Maps::Connection m_ride{ nullptr }; // of a departure
	winrt::hstring m_rideOf;
	std::vector<winrt::Cartograph::Maps::StopPlatform> m_platforms; // the stop itself, then each of its platforms
	bool m_platformsOpen{};
	std::vector<winrt::Cartograph::Maps::StopLine> m_lines; // of the chosen platform
	int m_departs{}, m_departTicks{};
	winrt::Windows::UI::Xaml::DispatcherTimer m_departing;
	std::array<winrt::Cartograph::Maps::RouteOptions, 4> m_options{}; // of this route, for each way of travel, and one to spare
	winrt::Windows::UI::Xaml::DispatcherTimer m_avoiding; // until the finger rests
	int m_routes{}, m_alongs{}; // searches so far
	winrt::Cartograph::Maps::Highlight m_along{}; // the kind to find along the way
	std::vector<winrt::Cartograph::Maps::AlongSpot> m_found; // along the way
	std::vector<winrt::Cartograph::Maps::Spot> m_vias;
	Pick m_pick{}; // what the search is for
	std::optional<winrt::Cartograph::Maps::Spot> m_aimed; // the place that the pin was sent to
	std::optional<Bar> m_below; // the route's panel that the place lies above
	std::optional<winrt::Cartograph::Maps::Spot> m_under; // the place before that
	std::vector<double> m_line; // latitude, longitude, latitude...
	std::vector<winrt::Cartograph::Maps::Spot> m_results;
	std::optional<winrt::Cartograph::Maps::Spot> m_street; // whose number is being typed
	std::vector<winrt::Cartograph::Maps::Spot> m_addresses; // of that street
	std::wstring m_resultsFor; // these words
	bool m_picksFirst{}; // once they are there
	winrt::Windows::UI::Xaml::DispatcherTimer m_typing;
	std::vector<std::pair<winrt::Cartograph::Maps::OfflineRegion, winrt::Windows::UI::Xaml::Controls::TextBlock>> m_regions; // as listed
	std::vector<winrt::Cartograph::Maps::RegionOffer> m_offers; // ready-made regions, also those that are here
	winrt::hstring m_installing; // the one that is on its way
	uint32_t m_opened{}; // the region whose size is explained
	winrt::Windows::System::Display::DisplayRequest m_awake{ nullptr }; // while a region loads
	bool m_loadingArea{}, m_credited{}; // the map data's makers were named once
	Bar m_bar{ Bar::Home }, m_before{ Bar::Home }; // before the layers
	double m_keyboard{}; // height of the part that the keyboard covers
	Look m_look{ Look::System };
	std::optional<bool> m_night; // while navigating: the look follows the sun
	bool m_settingDetour{}, m_searched{}; // the slider is moved by the app; there is something to find along the way
	size_t m_listed{}; // of m_found
	struct Shadow { Element of; winrt::Windows::UI::Xaml::Controls::Grid rim{ nullptr }; winrt::Windows::UI::Composition::SpriteVisual blur{ nullptr }; winrt::Windows::Foundation::Rect box{}; };
	std::vector<Shadow> m_shadows;
	winrt::Windows::UI::Composition::ContainerVisual m_blurs{ nullptr }; // one below each panel
	winrt::Windows::UI::Composition::CompositionBrush m_blur{ nullptr };
	winrt::Windows::UI::ViewManagement::AccessibilitySettings m_contrast;
	std::wstring m_glass; // as the log has it
	bool m_wide{}, m_logStats{}, m_showStats{}, m_black{}, m_zooms{}, m_blursAlways{}, m_blurFails{}, m_blurIsDark{};
	int m_clear{ 1 }; // 0 solid, 2 the most
	double m_left{}, m_top{}, m_right{}, m_bottom{}; // what the system covers there
	View m_goal{}; // of the last Go
	uint64_t m_went{};
	double m_zoomGoal{};   // of the last press, so that quick presses add up
	uint64_t m_zoomedAt{};
};
