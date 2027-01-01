#pragma once
#include "Engine.h"
#include "MapView.g.h"

namespace winrt::Cartograph::Maps::implementation
{
	struct MapView : MapViewT<MapView>
	{
		MapView();
		~MapView();

		hstring CartoKey() const { return m_settings.key; }
		void CartoKey(hstring const& value);
		bool IsDark() const { return m_settings.dark; }
		void IsDark(bool value);
		bool UseBasicGraphics() const { return m_settings.basic; }
		void UseBasicGraphics(bool value) { m_settings.basic = value; }

		static event_token Logged(Windows::Foundation::EventHandler<hstring> const& handler);
		static void Logged(event_token const& token) noexcept;

		void SetView(double latitude, double longitude, double zoom, double bearing, double pitch);
		void MoveTo(double latitude, double longitude, double zoom, double bearing, double pitch);
		double Latitude() const;
		double Longitude() const { return (View().center.x - 0.5) * 360; }
		double Zoom() const { return View().zoom; }
		double Bearing() const { return View().bearing * 180 / carto::Pi; }
		double Pitch() const { return View().pitch * 180 / carto::Pi; }
		event_token ViewChanged(Windows::Foundation::EventHandler<Windows::Foundation::IInspectable> const& handler) { return m_viewChanged.add(handler); }
		void ViewChanged(event_token const& token) noexcept { m_viewChanged.remove(token); }
		hstring Place() const { return m_engine ? m_engine->Place().first : hstring(); }
		hstring Region() const { return m_engine ? m_engine->Place().second : hstring(); }
		Windows::UI::Xaml::Thickness CreditMargin() const { return m_creditBack.Margin(); }
		void CreditMargin(Windows::UI::Xaml::Thickness const& value) { m_creditBack.Margin(value); }
		hstring Diagnostics() const { return m_engine ? hstring(m_engine->Diagnostics()) : hstring(); }

	private:
		carto::Camera View() const { return m_engine ? m_engine->View() : m_camera; }
		static carto::Camera Target(double latitude, double longitude, double zoom, double bearing, double pitch);
		void Show();
		void Hide();
		void Resize();
		void Credit(bool carto);

		Windows::UI::Xaml::Controls::SwapChainPanel m_panel;
		Windows::UI::Xaml::Controls::TextBlock m_credit;
		Windows::UI::Xaml::Controls::Border m_creditBack;
		event<Windows::Foundation::EventHandler<Windows::Foundation::IInspectable>> m_viewChanged;
		carto::Settings m_settings;
		carto::Camera m_camera;
		std::shared_ptr<carto::Engine> m_engine;
		event_token m_network{}, m_suspending{};
	};
}

namespace winrt::Cartograph::Maps::factory_implementation
{
	struct MapView : MapViewT<MapView, implementation::MapView> {};
}
