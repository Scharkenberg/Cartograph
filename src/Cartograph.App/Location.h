// Where the user is and which way the device points. Both sensors run only while the map shows them and the app is on the screen.
#pragma once
#include <unknwn.h>
#include <cmath>
#include <functional>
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
	void Pause(bool pause) { m_paused = pause; if (pause) Halt(); else if (m_on) Run(); }

private:
	winrt::fire_and_forget Run();
	void Halt();
	void StartCompass();
	void StopCompass();
	void Refuse();

	winrt::Windows::UI::Core::CoreDispatcher m_dispatcher{ winrt::Windows::UI::Core::CoreWindow::GetForCurrentThread().Dispatcher() };
	winrt::Windows::Devices::Geolocation::Geolocator m_locator{ nullptr };
	winrt::Windows::Devices::Sensors::Compass m_compass{ nullptr };
	winrt::event_token m_moved{}, m_status{}, m_turned{};
	bool m_on{}, m_paused{}, m_asking{}, m_allowed{}, m_precise{}, m_useCompass{ true };
	double m_speed{ NAN }, m_course{ NAN };
	double m_heading{ 999 };
};
