// Where the user is and which way the device points. Both sensors run only while the map shows them and the app is on the screen.
#pragma once
#include <unknwn.h>
#include <cmath>
#include <functional>
#include <winrt/Windows.ApplicationModel.ExtendedExecution.h>
#include <winrt/Windows.Devices.Geolocation.h>
#include <winrt/Windows.Devices.Sensors.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.UI.Core.h>

struct Location
{
	// All called on the thread that made this.
	std::function<void(double latitude, double longitude, double accuracy)> moved;
	std::function<void(double degrees)> turned;
	std::function<void()> refused; // the user or the system does not allow it

	void Start() { m_on = true; Run(); }
	void Stop() { m_on = false; Halt(); }
	bool IsOn() const { return m_on; }
	// Every second instead of after some meters, for navigation.
	void Precise(bool precise) { if (precise == m_precise) return; m_precise = precise; if (m_locator) { Halt(); Run(); } }
	// With the last position: meters per second and degrees from north, or not a number.
	double Speed() const { return m_speed; }
	double Course() const { return m_course; }
	// Only needed while the map is seen.
	void UseCompass(bool use) { m_useCompass = use; if (!use) StopCompass(); else if (m_locator && !m_compass) StartCompass(); }
	double Altitude() const { return m_altitude; } // in meters
	// A dark screen needs no satellites, unless someone is guided or records a track.
	enum User { Guidance = 1, Recorder = 2 };
	void NeedInBackground(User who, bool needs);
	void SetVisible(bool visible);
	bool KeepsGoing() const { return m_session != nullptr; } // with the screen off

private:
	winrt::fire_and_forget Run();
	winrt::fire_and_forget Extend();
	void Release();
	void Adapt();
	void Halt();
	void StartCompass();
	void StopCompass();
	void Refuse();

	winrt::Windows::UI::Core::CoreDispatcher m_dispatcher{ winrt::Windows::UI::Core::CoreWindow::GetForCurrentThread().Dispatcher() };
	winrt::Windows::Devices::Geolocation::Geolocator m_locator{ nullptr };
	winrt::Windows::Devices::Sensors::Compass m_compass{ nullptr };
	winrt::event_token m_moved{}, m_status{}, m_turned{};
	winrt::Windows::ApplicationModel::ExtendedExecution::ExtendedExecutionSession m_session{ nullptr };
	int m_users{}; // of the background
	uint32_t m_extension{}; // counts the sessions, for what ends later
	bool m_extending{}, m_visible{ true };
	bool m_on{}, m_paused{}, m_asking{}, m_allowed{}, m_precise{}, m_useCompass{ true };
	double m_speed{ NAN }, m_course{ NAN }, m_altitude{ NAN };
	double m_heading{ 999 };
	uint64_t m_since{}; // when the first position was asked for, until it comes
	uint64_t m_last{}; // when the last one came
};
