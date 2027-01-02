#include "Location.h"
#include "CrashLog.h"
#include <algorithm>
#include <cmath>
#include <winrt/Windows.Graphics.Display.h>

using namespace winrt;
using namespace Windows::Devices::Geolocation;
using namespace Windows::ApplicationModel::ExtendedExecution;
using namespace Windows::Devices::Sensors;
using namespace Windows::Graphics::Display;
using Windows::UI::Core::CoreDispatcherPriority;

namespace
{
	// A compass counts from the top of the device, not of the picture on it.
	double ScreenTurn()
	{
		auto const display = DisplayInformation::GetForCurrentView();
		auto const quarter = [](DisplayOrientations o) { return o == DisplayOrientations::Portrait ? 1 : o == DisplayOrientations::LandscapeFlipped ? 2 : o == DisplayOrientations::PortraitFlipped ? 3 : 0; };
		return (quarter(display.NativeOrientation()) - quarter(display.CurrentOrientation()) + 4) % 4 * 90;
	}
}

fire_and_forget Location::Run()
{
	if (m_locator || m_asking || m_paused) co_return;
	if (!m_allowed) // it can be asked only while the app is on the screen
	{
		m_asking = true;
		auto access = GeolocationAccessStatus::Unspecified;
		try { access = co_await Geolocator::RequestAccessAsync(); }
		catch (hresult_error const&) {} // already in the log
		m_asking = false;
		m_allowed = access == GeolocationAccessStatus::Allowed;
		crashlog::Write(m_allowed ? L"location: allowed" : L"location: not allowed");
		if (!m_on || m_paused) co_return;
		if (!m_allowed) { Refuse(); co_return; }
	}
	try
	{
		m_locator = Geolocator();
		m_since = GetTickCount64();
		m_last = 0;
		m_locator.DesiredAccuracy(PositionAccuracy::High);
		if (m_precise) m_locator.ReportInterval(1000);
		else m_locator.MovementThreshold(4); // no news from a phone that lies still, so the map rests
		m_moved = m_locator.PositionChanged([this](auto&&, PositionChangedEventArgs const& e) {
			auto const c = e.Position().Coordinate();
			auto const p = c.Point().Position();
			auto const speed = c.Speed(), course = c.Heading();
			m_dispatcher.RunAsync(CoreDispatcherPriority::Normal, [this, p, accuracy = c.Accuracy(), source = static_cast<int>(c.PositionSource()), altitude = c.AltitudeAccuracy() ? p.Altitude : NAN, speed = speed ? speed.Value() : NAN, course = course ? course.Value() : NAN] {
				if (!m_locator) return;
				if (m_since) crashlog::Write(L"location: first position after " + std::to_wstring((GetTickCount64() - std::exchange(m_since, 0)) / 1000) + L" s, to " + std::to_wstring(std::lround(accuracy)) + L" m, source " + std::to_wstring(source) + L" (0 mobile, 1 satellite, 2 Wi-Fi, 3 internet address, 4 unknown, 5 set by hand)");
				auto const now = GetTickCount64(), before = std::exchange(m_last, now);
				if (m_precise && before && now - before > 20000) crashlog::Write(L"location: positions missing for " + std::to_wstring((now - before) / 1000) + (m_visible ? L" s" : L" s, in the background")); // one a second was asked for
				m_speed = speed;
				m_course = course;
				m_altitude = altitude;
				moved(p.Latitude, p.Longitude, accuracy);
			});
		});
		m_status = m_locator.StatusChanged([this](auto&&, StatusChangedEventArgs const& e) {
			crashlog::Write(L"location: status " + std::to_wstring(static_cast<int>(e.Status())));
			if (e.Status() == PositionStatus::Disabled) m_dispatcher.RunAsync(CoreDispatcherPriority::Normal, [this] { if (m_locator) Refuse(); });
		});
		if (m_useCompass) StartCompass();
	}
	catch (hresult_error const&) { Refuse(); }
}

void Location::NeedInBackground(User who, bool needs)
{
	m_users = needs ? m_users | who : m_users & ~who;
	if (!m_users) Release();
	else if (m_visible) Extend(); // Windows gives it only to an app on the screen
}

void Location::SetVisible(bool visible)
{
	m_visible = visible;
	if (visible && m_users) Extend();
	Adapt();
}

void Location::Adapt()
{
	m_paused = !m_visible && !m_session;
	if (m_paused) Halt();
	else if (m_on) Run();
}

fire_and_forget Location::Extend()
{
	if (m_session || m_extending) co_return; // Windows allows one
	m_extending = true;
	uint32_t const mine = ++m_extension;
	try
	{
		ExtendedExecutionSession session;
		session.Reason(ExtendedExecutionReason::LocationTracking);
		session.Description(L"Cartograph");
		session.Revoked([this, mine](auto&&, ExtendedExecutionRevokedEventArgs const& e) {
			crashlog::Write(L"location: no longer in the background, reason " + std::to_wstring(static_cast<int>(e.Reason())));
			m_dispatcher.RunAsync(CoreDispatcherPriority::Normal, [this, mine, resumed = e.Reason() == ExtendedExecutionRevokedReason::Resumed] {
				if (mine != m_extension) return;
				Release();
				if (resumed && m_visible && m_users) Extend(); // for the next time
			});
		});
		bool const allowed = co_await session.RequestExtensionAsync() == ExtendedExecutionResult::Allowed;
		crashlog::Write(allowed ? L"location: may go on in the background" : L"location: only on the screen");
		if (!allowed || !m_users) session.Close();
		else m_session = session;
	}
	catch (hresult_error const&) {} // already in the log
	m_extending = false;
}

void Location::Release()
{
	if (!m_session) return;
	m_session.Close();
	m_session = nullptr;
	Adapt();
}

// The map does without one.
void Location::StartCompass()
{
	try
	{
		m_compass = Compass::GetDefault();
		if (!m_compass) { crashlog::Write(L"location: no compass"); return; }
		m_compass.ReportInterval(std::max(200u, m_compass.MinimumReportInterval()));
		m_turned = m_compass.ReadingChanged([this](auto&&, CompassReadingChangedEventArgs const& e) {
			auto const north = e.Reading().HeadingTrueNorth();
			m_dispatcher.RunAsync(CoreDispatcherPriority::Low, [this, heading = north ? north.Value() : e.Reading().HeadingMagneticNorth()] {
				if (!m_compass) return;
				if (m_heading == 999) crashlog::Write(L"location: the compass answers");
				double const now = heading + ScreenTurn();
				if (std::abs(std::remainder(now - m_heading, 360)) < 4 && m_heading < 999) return; // every change draws the map once
				m_heading = now;
				turned(now);
			});
		});
	}
	catch (hresult_error const&) { m_compass = nullptr; } // already in the log
}

void Location::StopCompass()
{
	if (!m_compass) return;
	try
	{
		m_compass.ReadingChanged(m_turned);
		m_compass.ReportInterval(0); // lets the sensor sleep
	}
	catch (hresult_error const&) {}
	m_compass = nullptr;
	m_heading = 999;
}

void Location::Halt()
{
	StopCompass();
	if (m_locator)
	{
		m_locator.PositionChanged(m_moved);
		m_locator.StatusChanged(m_status);
		m_locator = nullptr;
		crashlog::Write(L"location: off");
	}
}

void Location::Refuse()
{
	m_allowed = false;
	Stop();
	refused();
}
