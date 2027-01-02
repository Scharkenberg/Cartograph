#pragma once
#include "Engine.h"
#include "Transport.h"
#include "Connection.g.h"
#include "MapView.g.h"
#include "Route.g.h"

namespace winrt::Cartograph::Maps::implementation
{
	struct Route : RouteT<Route>
	{
		explicit Route(carto::Route route);
		double Meters() const { return m_route.meters; }
		double Seconds() const { return m_route.seconds; }
		Windows::Foundation::Collections::IVectorView<RouteStep> Steps() const { return m_steps; }
		double South() const { return m_south; }
		double West() const { return m_west; }
		double North() const { return m_north; }
		double East() const { return m_east; }
		RoadTraits Against() const { return static_cast<RoadTraits>(m_against); }
		bool LacksRoadData() const { return m_route.unknown; }
		bool HasHeights() const { return m_route.hasHeights; }
		Windows::Foundation::Collections::IVectorView<Windows::Foundation::Point> Profile() const { return m_profile; }
		double Climb() const { return m_route.climb; }
		double Descent() const { return m_route.descent; }
		double SteepestClimb() const { return m_route.up; }
		double SteepestDescent() const { return m_route.down; }
		carto::Route const& Get() const { return m_route; }

	private:
		carto::Route m_route;
		Windows::Foundation::Collections::IVectorView<RouteStep> m_steps;
		Windows::Foundation::Collections::IVectorView<Windows::Foundation::Point> m_profile;
		double m_south{}, m_west{}, m_north{}, m_east{};
		uint32_t m_against{};
	};

	struct Connection : ConnectionT<Connection>
	{
		explicit Connection(carto::Connection connection);
		Windows::Foundation::DateTime Leaves() const;
		Windows::Foundation::DateTime Arrives() const;
		uint32_t Changes() const { return static_cast<uint32_t>(m_connection.Changes()); }
		Windows::Foundation::Collections::IVectorView<ConnectionLeg> Legs() const { return m_legs; }
		Windows::Foundation::Collections::IVectorView<ConnectionStop> StopsOf(uint32_t leg) const;
		double South() const { return m_south; }
		double West() const { return m_west; }
		double North() const { return m_north; }
		double East() const { return m_east; }
		carto::Connection const& Get() const { return m_connection; }

	private:
		carto::Connection m_connection;
		Windows::Foundation::Collections::IVectorView<ConnectionLeg> m_legs;
		double m_south{}, m_west{}, m_north{}, m_east{};
	};

	struct MapView : MapViewT<MapView>
	{
		MapView();
		~MapView();

		hstring CartoKey() const { return m_settings.key; }
		void CartoKey(hstring const& value);
		bool KeyAllowsOffline() const { return m_keyAllowsOffline; }
		void KeyAllowsOffline(bool value);
		uint32_t CountTiles(double south, double west, double north, double east) const;
		uint32_t OfflineLimit() const { return m_regions->UsesCarto() ? carto::Regions::CartoTiles : carto::Regions::FreeTiles; }
		Windows::Foundation::IAsyncAction DownloadRegionAsync(hstring name, double south, double west, double north, double east);
		Windows::Foundation::IAsyncOperation<Windows::Foundation::Collections::IVectorView<RegionOffer>> GetRegionOffersAsync();
		Windows::Foundation::IAsyncAction InstallRegionAsync(hstring id) { return m_regions->Install(id); }
		Windows::Foundation::IAsyncOperation<PlaceDetails> GetDetailsAsync(Spot spot);
		Windows::Foundation::IAsyncOperation<Windows::Foundation::Collections::IMapView<hstring, hstring>> GetMoreAsync(Spot spot);
		Windows::Foundation::IAsyncOperation<Windows::Foundation::Collections::IVectorView<Spot>> GetAddressesAsync(Spot street);
		Windows::Foundation::IAsyncOperation<Windows::Foundation::IReference<Spot>> GetClosestAsync(double latitude, double longitude);
		Windows::Foundation::IAsyncOperation<Cartograph::Maps::Route> FindRouteAsync(array_view<double const> places, RouteMode mode) { return FindRouteAsync(places, mode, std::nan(""), {}); }
		Windows::Foundation::IAsyncOperation<Cartograph::Maps::Route> FindRouteAsync(array_view<double const> places, RouteMode mode, double heading, RouteOptions options);
		Windows::Foundation::IAsyncOperation<Windows::Foundation::Collections::IVectorView<Cartograph::Maps::Route>> FindAlternativesAsync(Cartograph::Maps::Route route);
		void CancelRoutes() { m_regions->GiveUp(); m_transport->Cancel(); }
		void ShowRoutes(Windows::Foundation::Collections::IVectorView<Cartograph::Maps::Route> const& routes, uint32_t chosen);
		event_token RouteTapped(Windows::Foundation::EventHandler<uint32_t> const& handler) { return m_routeTapped.add(handler); }
		void RouteTapped(event_token const& token) noexcept { m_routeTapped.remove(token); }
		Windows::Foundation::IAsyncOperation<Windows::Foundation::Collections::IVectorView<AlongSpot>> FindAlongAsync(Cartograph::Maps::Route route, hstring text, Highlight kind, double maxDetourMeters);
		void Guide(GuideView const& view);
		void EndGuide();
		bool AvoidsCarto() const { return m_settings.avoidsCarto; }
		void AvoidsCarto(bool value);
		Windows::Foundation::IAsyncOperation<Windows::Foundation::Collections::IVectorView<Departure>> GetDeparturesAsync(Spot stop, Windows::Foundation::DateTime from, uint32_t most);
		Windows::Foundation::IAsyncOperation<Windows::Foundation::Collections::IVectorView<Departure>> GetTimetableAsync(Spot stop, Windows::Foundation::DateTime from, uint32_t most);
		Windows::Foundation::IAsyncOperation<Windows::Foundation::Collections::IVectorView<StopPlatform>> GetPlatformsAsync(Spot stop);
		Windows::Foundation::IAsyncOperation<Windows::Foundation::Collections::IVectorView<StopLine>> GetLinesAsync(Spot platform);
		Windows::Foundation::IAsyncOperation<Cartograph::Maps::Connection> GetRideAsync(Departure departure);
		Windows::Foundation::IAsyncOperation<Windows::Foundation::Collections::IVectorView<Cartograph::Maps::Connection>> FindConnectionsAsync(double fromLatitude, double fromLongitude, double toLatitude, double toLongitude, Windows::Foundation::DateTime time, bool arrive);
		void ShowConnection(Cartograph::Maps::Connection const& connection);
		bool UsesLiveTransport() const { return m_transport->isLive; }
		void UsesLiveTransport(bool value) { m_transport->isLive = value; }
		void ShowDots(array_view<Spot const> spots);
		void PauseRegion(uint32_t id) { m_regions->Pause(id); }
		void ResumeRegion(uint32_t id) { m_regions->Resume(id); }
		void RemoveRegion(uint32_t id) { m_regions->Remove(id); }
		Windows::Foundation::Collections::IVectorView<OfflineRegion> Regions() const;
		event_token RegionsChanged(Windows::Foundation::EventHandler<Windows::Foundation::IInspectable> const& handler) { return m_regionsChanged.add(handler); }
		void RegionsChanged(event_token const& token) noexcept { m_regionsChanged.remove(token); }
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
		event_token SpotTapped(Windows::Foundation::EventHandler<Spot> const& handler) { return m_spotTapped.add(handler); }
		void SpotTapped(event_token const& token) noexcept { m_spotTapped.remove(token); }
		event_token SpotHeld(Windows::Foundation::EventHandler<Spot> const& handler) { return m_spotHeld.add(handler); }
		void SpotHeld(event_token const& token) noexcept { m_spotHeld.remove(token); }
		Highlight Highlighted() const { return static_cast<Highlight>(m_settings.highlight.category); }
		void Highlighted(Highlight value);
		static Highlight CategoryOf(hstring const& kind) { return static_cast<Highlight>(carto::CategoryOf(to_string(kind))); }
		Energies CarRunsOn() const { return static_cast<Energies>(m_settings.highlight.energies); }
		void CarRunsOn(Energies value);
		void ShowPrices(array_view<Spot const> prices);
		double TextSize() const { return m_settings.textSize; }
		void TextSize(double value);
		MapLayers Layers() const { return static_cast<MapLayers>(m_settings.layers); }
		void Layers(MapLayers value);
		MapOrigin Origin() const { return static_cast<MapOrigin>(m_origin); }
		event_token OriginChanged(Windows::Foundation::EventHandler<Windows::Foundation::IInspectable> const& handler) { return m_originChanged.add(handler); }
		void OriginChanged(event_token const& token) noexcept { m_originChanged.remove(token); }
		void ShowPin(double latitude, double longitude) { SetPin(carto::FromLatLon(latitude, longitude)); }
		void ShowPlatforms(double latitude, double longitude) { SetPin(carto::FromLatLon(latitude, longitude), true); }
		void HidePin() { SetPin({}); }
		void ShowLine(array_view<double const> places);
		void ShowTracks(array_view<double const> places);
		void ShowLocation(double latitude, double longitude, double accuracy);
		void HideLocation();
		double Heading() const { return m_marks.heading * 180 / carto::Pi; }
		void Heading(double value);
		bool IsFollowing() const { return m_engine ? m_engine->Follows() : m_follows; }
		void IsFollowing(bool value);
		Windows::Foundation::IAsyncOperation<Windows::Foundation::Collections::IVectorView<Spot>> SearchAsync(hstring text);
		Windows::Foundation::IAsyncOperation<Windows::Foundation::Collections::IVectorView<Spot>> FindNearbyAsync(Cartograph::Maps::Highlight kind, double latitude, double longitude, double meters);
		event_token ViewChanged(Windows::Foundation::EventHandler<Windows::Foundation::IInspectable> const& handler) { return m_viewChanged.add(handler); }
		void ViewChanged(event_token const& token) noexcept { m_viewChanged.remove(token); }
		hstring Place() const { return m_engine ? m_engine->Place().first : hstring(); }
		Cartograph::Maps::Address PinAddress() const
		{
			auto const a = m_engine ? m_engine->PinAddress() : carto::Address{};
			return { to_hstring(a.street), to_hstring(a.quarter), to_hstring(a.town) };
		}
		hstring Region() const { return m_engine ? m_engine->Place().second : hstring(); }
		Windows::UI::Xaml::Thickness CreditMargin() const { return m_creditBack.Margin(); }
		void CreditMargin(Windows::UI::Xaml::Thickness const& value) { m_creditBack.Margin(value); }
		bool IsCreditVisible() const { return m_creditBack.Visibility() == Windows::UI::Xaml::Visibility::Visible; }
		void IsCreditVisible(bool value) { m_creditBack.Visibility(value ? Windows::UI::Xaml::Visibility::Visible : Windows::UI::Xaml::Visibility::Collapsed); }
		hstring Diagnostics() const { return m_engine ? hstring(m_engine->Diagnostics()) : hstring(); }

	private:
		carto::Camera View() const { return m_engine ? m_engine->View() : m_camera; }
		static carto::Camera Target(double latitude, double longitude, double zoom, double bearing, double pitch);
		void SetPin(std::optional<carto::Point> at, bool platforms = false);
		void Show();
		void Hide();
		void Resize();
		void Credit();

		Windows::UI::Xaml::Controls::SwapChainPanel m_panel;
		Windows::UI::Xaml::Controls::TextBlock m_credit;
		Windows::UI::Xaml::Controls::Border m_creditBack;
		event<Windows::Foundation::EventHandler<Windows::Foundation::IInspectable>> m_viewChanged, m_regionsChanged, m_originChanged;
		event<Windows::Foundation::EventHandler<uint32_t>> m_routeTapped;
		event<Windows::Foundation::EventHandler<Spot>> m_spotTapped, m_spotHeld;
		carto::Settings m_settings;
		carto::Marks m_marks; // to show them again with a new engine
		std::vector<carto::Spot> m_dots;
		std::vector<carto::Note> m_notes;
		bool m_follows{};
		carto::Camera m_camera;
		std::shared_ptr<carto::Engine> m_engine;
		std::shared_ptr<carto::Regions> m_regions;
		std::shared_ptr<carto::Transport> m_transport;
		bool m_keyAllowsOffline{}, m_fromCarto{};
		uint32_t m_origin{};
		event_token m_network{}, m_suspending{}, m_resuming{};
	};
}

namespace winrt::Cartograph::Maps::factory_implementation
{
	struct MapView : MapViewT<MapView, implementation::MapView> {};
}
