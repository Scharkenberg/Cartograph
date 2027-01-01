#include "MapView.h"
#include "Log.h"
#include <atomic>
#include <cstdarg>
#include <winrt/Windows.ApplicationModel.h>
#include <winrt/Windows.Networking.Connectivity.h>
#include <winrt/Windows.UI.h>
#include <winrt/Windows.UI.Xaml.h>
#include <winrt/Windows.UI.Xaml.Media.h>

using namespace winrt::Windows::UI::Xaml;
using winrt::Windows::Networking::Connectivity::NetworkInformation;

namespace
{
	winrt::event<winrt::Windows::Foundation::EventHandler<winrt::hstring>> g_logged;

	// Every error that C++/WinRT raises in this library, also those that are caught later.
	void __stdcall Thrown(uint32_t line, char const* file, char const*, void* address, winrt::hresult const result) noexcept
	{
		carto::Log(L"error 0x%08X raised at %p %hs:%u", static_cast<uint32_t>(result), address, file ? file : "", line);
	}
}

namespace carto
{
	void Log(wchar_t const* format, ...) noexcept
	try
	{
		if (!g_logged) return;
		wchar_t line[600];
		va_list arguments;
		va_start(arguments, format);
		_vsnwprintf_s(line, _TRUNCATE, format, arguments);
		va_end(arguments);
		g_logged(nullptr, line);
	}
	catch (...) {}
}

namespace winrt::Cartograph::Maps::implementation
{
	event_token MapView::Logged(Windows::Foundation::EventHandler<hstring> const& handler)
	{
		winrt_throw_hresult_handler = Thrown;
		return g_logged.add(handler);
	}

	void MapView::Logged(event_token const& token) noexcept { g_logged.remove(token); }

	MapView::MapView()
	{
		carto::Log(L"control: making");
		m_credit.FontSize(10);
		m_creditBack.Child(m_credit);
		m_creditBack.Padding({ 4, 1, 4, 2 });
		m_creditBack.HorizontalAlignment(HorizontalAlignment::Right);
		m_creditBack.VerticalAlignment(VerticalAlignment::Bottom);
		m_creditBack.IsHitTestVisible(false);
		Children().Append(m_panel);
		Children().Append(m_creditBack);
		IsDark(true);

		m_panel.SizeChanged([this](auto&&, auto&&) { Resize(); });
		m_panel.CompositionScaleChanged([this](auto&&, auto&&) { Resize(); });
		Loaded([this](auto&&, auto&&) { Show(); });
		Unloaded([this](auto&&, auto&&) { Hide(); });
	}

	MapView::~MapView() { Hide(); }

	void MapView::Show()
	{
		if (m_engine) return;
		carto::Log(L"control: shown");
		m_engine = std::make_shared<carto::Engine>(m_panel, m_settings, m_camera);
		m_engine->sourceChanged = [weak = get_weak(), dispatcher = Dispatcher()](bool carto) {
			dispatcher.RunAsync(Windows::UI::Core::CoreDispatcherPriority::Normal, [weak, carto] {
				if (auto const self = weak.get()) self->Credit(carto);
			});
		};
		// At most one is on its way, so that a slow thread never falls behind. It reads the view only when it arrives.
		m_engine->viewChanged = [weak = get_weak(), dispatcher = Dispatcher(), waiting = std::make_shared<std::atomic<bool>>()] {
			if (waiting->exchange(true)) return;
			try
			{
				dispatcher.RunAsync(Windows::UI::Core::CoreDispatcherPriority::Low, [weak, waiting] {
					*waiting = false;
					if (auto const self = weak.get()) self->m_viewChanged(*self, nullptr);
				});
			}
			catch (hresult_error const&) {} // the window is closing
		};
		std::weak_ptr<carto::Engine> const engine = m_engine;
		m_network = NetworkInformation::NetworkStatusChanged([engine](auto&&) { if (auto const e = engine.lock()) e->Retry(); });
		m_suspending = Application::Current().Suspending([engine](auto&&, auto&&) { if (auto const e = engine.lock()) e->Trim(); });
		Resize();
		m_engine->Start();
	}

	void MapView::Hide()
	{
		if (!m_engine) return;
		carto::Log(L"control: hidden");
		NetworkInformation::NetworkStatusChanged(m_network);
		Application::Current().Suspending(m_suspending);
		m_camera = m_engine->View();
		m_engine->Stop();
		m_engine = nullptr;
	}

	void MapView::Resize()
	{
		if (m_engine) m_engine->Resize(m_panel.ActualWidth(), m_panel.ActualHeight(), m_panel.CompositionScaleX(), m_panel.CompositionScaleY());
	}

	void MapView::CartoKey(hstring const& value)
	{
		m_settings.key = value;
		if (m_engine) m_engine->SetKey(value);
	}

	void MapView::IsDark(bool value)
	{
		m_settings.dark = value;
		auto const ink = value ? Windows::UI::ColorHelper::FromArgb(255, 163, 169, 177) : Windows::UI::ColorHelper::FromArgb(255, 70, 76, 83);
		auto const back = value ? Windows::UI::ColorHelper::FromArgb(160, 11, 13, 16) : Windows::UI::ColorHelper::FromArgb(180, 255, 255, 255);
		m_credit.Foreground(Media::SolidColorBrush(ink));
		m_creditBack.Background(Media::SolidColorBrush(back));
		if (m_engine) m_engine->SetDark(value);
	}

	void MapView::Credit(bool carto)
	{
		m_credit.Text(carto ? L"\u00A9 OpenStreetMap contributors \u00A9 CARTO" : L"OpenFreeMap \u00A9 OpenMapTiles, data from OpenStreetMap");
	}

	carto::Camera MapView::Target(double latitude, double longitude, double zoom, double bearing, double pitch)
	{
		carto::Camera target;
		target.center = carto::FromLatLon(latitude, longitude);
		target.zoom = zoom;
		target.bearing = bearing * carto::Pi / 180;
		target.pitch = pitch * carto::Pi / 180;
		target.Clamp();
		return target;
	}

	void MapView::SetView(double latitude, double longitude, double zoom, double bearing, double pitch)
	{
		m_camera = Target(latitude, longitude, zoom, bearing, pitch);
		if (m_engine) m_engine->SetView(m_camera.center, m_camera.zoom, m_camera.bearing, m_camera.pitch);
	}

	void MapView::MoveTo(double latitude, double longitude, double zoom, double bearing, double pitch)
	{
		m_camera = Target(latitude, longitude, zoom, bearing, pitch);
		if (m_engine) m_engine->MoveTo(m_camera.center, m_camera.zoom, m_camera.bearing, m_camera.pitch);
	}

	double MapView::Latitude() const
	{
		return std::atan(std::sinh(carto::Pi * (1 - 2 * View().center.y))) * 180 / carto::Pi;
	}
}
