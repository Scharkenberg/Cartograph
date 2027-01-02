// Navigation along a route: listens to the position, moves the map, and shows and says what comes next.
// It moves only when the user does. A preview goes from turn to turn by hand; the made-up drive is for tests.
#pragma once
#include "Location.h"
#include "Voice.h"
#include <algorithm>
#include <functional>
#include <optional>
#include <string>
#include <vector>
#include <winrt/Cartograph.Maps.h>
#include <winrt/Windows.ApplicationModel.ExtendedExecution.h>
#include <winrt/Windows.System.Display.h>
#include <winrt/Windows.UI.Xaml.Controls.h>
#include <winrt/Windows.UI.Xaml.Media.h>

struct Drive
{
	Drive(winrt::Cartograph::Maps::MapView map, winrt::Windows::UI::Xaml::Controls::Grid root, Location& location);

	enum class Kind { Live, Preview, Simulated };

	std::function<void()> ended;          // by its own button
	std::function<void()> live;           // wanted instead of the preview
	std::function<void(winrt::Cartograph::Maps::Route const&)> overview; // all of it, until the map is brought back
	std::function<void()> resized;        // the sign
	std::function<void(bool dark)> night; // it has become so, or day

	// The stops and the destination, for when another way has to be found.
	void Start(winrt::Cartograph::Maps::Route route, std::vector<winrt::Cartograph::Maps::Spot> stops, winrt::Cartograph::Maps::RouteMode mode, winrt::Cartograph::Maps::RouteOptions const& options, Kind kind);
	void Stop();
	bool IsOn() const { return m_on; }
	bool KeepsGoing() const { return m_on && m_session; } // with the screen off
	void Skip(double meters) { m_along += meters; } // when simulated

	void Moved(double latitude, double longitude, double accuracy);
	void Turned(double heading); // of the device
	void Look(bool dark); // the app's
	void Black(bool black); // in its dark one
	void SetVisible(bool visible);
	bool HasArrived() const { return m_kind == Kind::Live && m_state.HasArrived; }
	size_t StopsLeft() const { return m_stops.size() - (m_kind == Kind::Live ? std::min<size_t>(m_state.Stops, m_stops.size()) : 0); } // with the destination
	void SwitchNorth(); // north up, or the way ahead
	void Recenter();
	void Arrange(double top, bool wide); // what the system covers there, and whether the sign stands beside the map
	winrt::Windows::UI::Color Ink() const; // on the sign

private:
	using Element = winrt::Windows::UI::Xaml::FrameworkElement;
	template <typename T = Element> T Find(wchar_t const* name) const { return m_root.FindName(name).as<T>(); }
	winrt::fire_and_forget KeepRunning();
	winrt::fire_and_forget Finish();
	void Release(); // the background
	void Tick();
	bool IsLost() const { return m_kind == Kind::Live && !m_state.HasArrived && m_silent > 6; }
	void StepBy(int by); // at another turn of the preview
	void Follow(double latitude, double longitude, double accuracy, double heading, double speed);
	winrt::fire_and_forget FindAgain();
	void Move(double seconds);
	void Write();
	void WriteSign();
	void Paint(winrt::Cartograph::Maps::RouteStep const& step);
	void Tell(winrt::Cartograph::Maps::GuidanceCall call);
	std::wstring Words(winrt::Cartograph::Maps::RouteStep const& step, bool whole) const;

	winrt::Cartograph::Maps::MapView m_map;
	winrt::Windows::UI::Xaml::Controls::Grid m_root;
	Location& m_location;
	Voice m_voice;
	winrt::Windows::UI::Xaml::DispatcherTimer m_ticking;
	winrt::Windows::System::Display::DisplayRequest m_awake{ nullptr };
	winrt::Windows::ApplicationModel::ExtendedExecution::ExtendedExecutionSession m_session{ nullptr };

	winrt::Cartograph::Maps::Route m_route{ nullptr };
	winrt::Cartograph::Maps::Guidance m_guidance{ nullptr };
	winrt::Cartograph::Maps::RouteMode m_mode{};
	winrt::Cartograph::Maps::RouteOptions m_options{}; // also of the routes found on the way
	std::vector<winrt::Cartograph::Maps::Spot> m_stops; // still ahead when the route was found
	winrt::Cartograph::Maps::GuidanceState m_state{};
	std::vector<winrt::Cartograph::Maps::RouteStep> m_steps;
	Kind m_kind{};
	uint32_t m_drive{}, m_extension{}; // count them, for what ends later
	uint64_t m_lastAt{}, m_nextSearch{}; // milliseconds since Windows started
	bool m_extending{};
	bool m_on{}, m_visible{ true }, m_north{}, m_mute{}, m_german{}, m_searching{}, m_wide{}, m_darkInk{}, m_dark{}, m_black{}, m_day{}, m_lit{};
	double m_lastLatitude{}, m_lastLongitude{}; // where the last position was that counted
	size_t m_turn{}; // in the preview
	double m_along{}, m_speed{}, m_heading{}, m_zoom{}, m_compass{};
	int m_pace{ 1 }, m_silent{}, m_apart{}, m_failed{}; // seconds without a position and without following, searches without a way
	uint32_t m_shown{ UINT32_MAX }; // the step on the sign
};
