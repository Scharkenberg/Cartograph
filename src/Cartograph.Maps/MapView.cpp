#include "MapView.h"
#include "Guidance.h"
#include "Log.h"
#include <algorithm>
#include <atomic>
#include <cstdlib>
#include <cstdarg>
#include <winrt/Windows.ApplicationModel.h>
#include <winrt/Windows.Networking.Connectivity.h>
#include <winrt/Windows.Storage.h>
#include <winrt/Windows.UI.h>
#include <winrt/Windows.UI.Xaml.h>
#include <winrt/Windows.UI.Xaml.Media.h>

using namespace winrt::Windows::UI::Xaml;
using winrt::Windows::Networking::Connectivity::NetworkInformation;

namespace
{
	winrt::Cartograph::Maps::Spot ToSpot(carto::Point at, std::string const& name, std::string const& kind)
	{
		return { winrt::to_hstring(name), winrt::to_hstring(kind), std::atan(std::sinh(carto::Pi * (1 - 2 * at.y))) * 180 / carto::Pi, (at.x - 0.5) * 360 };
	}

	// A platform has the details of its stop.
	std::string NameOf(winrt::Cartograph::Maps::Spot const& s)
	{
		auto const name = winrt::to_string(s.Name);
		return carto::IsStop(winrt::to_string(s.Kind)) ? carto::StopOf(name) : name;
	}

	// A stop is the same everywhere: in a search, along a route and on the map. Only once in a list.
	void Add(std::vector<winrt::Cartograph::Maps::Spot>& list, carto::Transport& transport, carto::Found const& f)
	{
		auto const stop = transport.Find(f.at, f.name, f.kind);
		auto spot = stop ? ToSpot(stop->at, stop->name, stop->kind) : ToSpot(f.at, f.name, f.kind);
		spot.Town = winrt::to_hstring(f.town);
		spot.HasAddresses = f.numbered;
		if (!stop || std::none_of(list.begin(), list.end(), [&](auto const& s) { return s.Latitude == spot.Latitude && s.Longitude == spot.Longitude && s.Kind == spot.Kind; })) list.push_back(spot);
	}

	winrt::Windows::Foundation::DateTime ToTime(int64_t minute) { return winrt::clock::from_time_t(time_t(minute * 60)); }
	int64_t ToMinute(winrt::Windows::Foundation::DateTime time) { return winrt::clock::to_time_t(time) / 60; }

	winrt::Cartograph::Maps::ConnectionStop ToStop(carto::Halt const& c)
	{
		auto const at = ToSpot(c.at, {}, {});
		return { winrt::to_hstring(c.stop), winrt::to_hstring(c.shortName), winrt::to_hstring(c.platform), at.Latitude, at.Longitude, ToTime(c.arrives), ToTime(c.plannedArrives), ToTime(c.leaves), ToTime(c.plannedLeaves), c.moved };
	}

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

		m_regions = std::make_shared<carto::Regions>(std::wstring(Windows::Storage::ApplicationData::Current().LocalFolder().Path()) + L"\\regions");
		m_transport = std::make_shared<carto::Transport>(std::wstring(Windows::Storage::ApplicationData::Current().LocalFolder().Path()) + L"\\regions", m_regions);
		m_regions->changed = [weak = get_weak(), dispatcher = Dispatcher()] {
			try
			{
				dispatcher.RunAsync(Windows::UI::Core::CoreDispatcherPriority::Low, [weak] {
					auto const self = weak.get();
					if (!self) return;
					self->Credit();
					self->m_transport->Renew();
					self->m_regionsChanged(*self, nullptr);
				});
			}
			catch (hresult_error const&) {} // the window is closing
		};

		m_panel.SizeChanged([this](auto&&, auto&&) { Resize(); });
		m_panel.CompositionScaleChanged([this](auto&&, auto&&) { Resize(); });
		Loaded([this](auto&&, auto&&) { Show(); });
		Unloaded([this](auto&&, auto&&) { Hide(); });
	}

	MapView::~MapView()
	{
		Hide();
		m_regions->Close();
	}

	void MapView::Show()
	{
		if (m_engine) return;
		carto::Log(L"control: shown");
		m_engine = std::make_shared<carto::Engine>(m_panel, m_settings, m_camera, m_regions, m_transport);
		m_engine->sourceChanged = [weak = get_weak(), dispatcher = Dispatcher()](bool carto) {
			dispatcher.RunAsync(Windows::UI::Core::CoreDispatcherPriority::Normal, [weak, carto] {
				auto const self = weak.get();
				if (!self) return;
				self->m_fromCarto = carto;
				self->Credit();
			});
		};
		m_engine->originChanged = [weak = get_weak(), dispatcher = Dispatcher()](uint32_t origin) {
			try
			{
				dispatcher.RunAsync(Windows::UI::Core::CoreDispatcherPriority::Normal, [weak, origin] {
					auto const self = weak.get();
					if (!self || self->m_origin == origin) return;
					self->m_origin = origin;
					self->m_originChanged(*self, nullptr);
				});
			}
			catch (hresult_error const&) {} // the window is closing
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
		m_engine->touched = [weak = get_weak(), dispatcher = Dispatcher()](carto::Spot spot, bool held) {
			try
			{
				dispatcher.RunAsync(Windows::UI::Core::CoreDispatcherPriority::Normal, [weak, held, spot = ToSpot(spot.at, spot.name, spot.kind)] {
					if (auto const self = weak.get()) (held ? self->m_spotHeld : self->m_spotTapped)(*self, spot);
				});
			}
			catch (hresult_error const&) {} // the window is closing
		};
		m_engine->routeTouched = [weak = get_weak(), dispatcher = Dispatcher()](uint32_t index) {
			try
			{
				dispatcher.RunAsync(Windows::UI::Core::CoreDispatcherPriority::Normal, [weak, index] {
					if (auto const self = weak.get()) self->m_routeTapped(*self, index);
				});
			}
			catch (hresult_error const&) {} // the window is closing
		};
		m_engine->SetPin(m_marks.pin, m_marks.platforms);
		m_engine->SetLine(m_marks.line);
		m_engine->SetTracks(m_marks.tracks);
		m_engine->SetRoute(m_marks.route, m_marks.stops, m_marks.others);
		m_engine->SetDots(m_dots);
		if (!m_notes.empty()) m_engine->SetNotes(m_notes);
		m_engine->SetHere(m_marks.here, m_marks.accuracy);
		m_engine->SetHeading(m_marks.heading);
		m_engine->SetRides(m_marks.rides);
		m_engine->Follow(m_follows);
		std::weak_ptr<carto::Engine> const engine = m_engine;
		m_network = NetworkInformation::NetworkStatusChanged([engine, regions = m_regions, transport = m_transport](auto&&) {
			regions->Wake();
			transport->Renew();
			if (auto const e = engine.lock()) e->Retry();
		});
		// What failed meanwhile, or was never told.
		m_resuming = Application::Current().Resuming([engine, regions = m_regions](auto&&, auto&&) {
			regions->Wake();
			if (auto const e = engine.lock()) e->Retry();
		});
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
		Application::Current().Resuming(m_resuming);
		m_camera = m_engine->View();
		m_follows = m_engine->Follows();
		m_engine->Trim();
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
		m_regions->SetKey(value, m_keyAllowsOffline);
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

	void MapView::KeyAllowsOffline(bool value)
	{
		m_keyAllowsOffline = value;
		m_regions->SetKey(m_settings.key, value);
	}

	uint32_t MapView::CountTiles(double south, double west, double north, double east) const
	try { return carto::RegionPlan({ south, west, north, east }, carto::Source::LastMaxZoom(m_regions->UsesCarto())).count; }
	catch (std::exception const&) { return UINT32_MAX; }

	Windows::Foundation::IAsyncAction MapView::DownloadRegionAsync(hstring name, double south, double west, double north, double east)
	{
		return m_regions->Add(to_string(name), { south, west, north, east });
	}

	Windows::Foundation::Collections::IVectorView<OfflineRegion> MapView::Regions() const
	{
		std::vector<OfflineRegion> list;
		for (auto const& r : m_regions->List())
			list.push_back({ r.id, to_hstring(r.name), r.area.south, r.area.west, r.area.north, r.area.east, r.tiles, r.ready, r.bytes, static_cast<RegionState>(r.state), r.fromCarto, r.hasGuide, r.guideBytes, to_hstring(r.source) });
		return single_threaded_vector(std::move(list)).GetView();
	}

	// Everyone whose tiles can be on the screen, from the network or from a region.
	void MapView::Credit()
	{
		bool carto = m_fromCarto, free = !m_fromCarto;
		for (auto const& r : m_regions->List()) (r.fromCarto ? carto : free) = true;
		m_credit.Text(carto && free ? L"\u00A9 OpenStreetMap contributors \u00A9 CARTO, OpenFreeMap \u00A9 OpenMapTiles"
			: carto ? L"\u00A9 OpenStreetMap contributors \u00A9 CARTO" : L"OpenFreeMap \u00A9 OpenMapTiles, data from OpenStreetMap");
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

	void MapView::Highlighted(Cartograph::Maps::Highlight value)
	{
		m_settings.highlight.category = static_cast<carto::Category>(value);
		if (m_engine) m_engine->SetHighlight(m_settings.highlight);
	}

	void MapView::CarRunsOn(Energies value)
	{
		m_settings.highlight.energies = static_cast<uint16_t>(value);
		if (m_engine) m_engine->SetHighlight(m_settings.highlight);
	}

	void MapView::ShowPrices(array_view<Spot const> prices)
	{
		m_notes.clear();
		for (auto const& p : prices) m_notes.push_back({ carto::FromLatLon(p.Latitude, p.Longitude), to_string(p.Name) });
		if (m_engine) m_engine->SetNotes(m_notes);
	}

	void MapView::TextSize(double value)
	{
		m_settings.textSize = std::clamp(value, 0.7, 1.5);
		if (m_engine) m_engine->SetTextSize(m_settings.textSize);
	}

	void MapView::Layers(MapLayers value)
	{
		m_settings.layers = static_cast<uint32_t>(value);
		if (m_engine) m_engine->SetLayers(m_settings.layers);
	}

	void MapView::SetPin(std::optional<carto::Point> at, bool platforms)
	{
		m_marks.pin = at;
		m_marks.platforms = platforms;
		if (m_engine) m_engine->SetPin(at, platforms);
	}

	void MapView::ShowLine(array_view<double const> places)
	{
		m_marks.line.clear();
		for (uint32_t i = 0; i + 1 < places.size(); i += 2) m_marks.line.push_back(carto::FromLatLon(places[i], places[i + 1]));
		if (m_engine) m_engine->SetLine(m_marks.line);
	}

	void MapView::ShowTracks(array_view<double const> places)
	{
		m_marks.tracks.clear();
		bool begins = true;
		for (uint32_t i = 0; i + 1 < places.size(); i += 2)
		{
			if (std::isnan(places[i])) { begins = true; continue; }
			if (std::exchange(begins, false)) m_marks.tracks.emplace_back();
			m_marks.tracks.back().push_back(carto::FromLatLon(places[i], places[i + 1]));
		}
		if (m_engine) m_engine->SetTracks(m_marks.tracks);
	}

	void MapView::ShowLocation(double latitude, double longitude, double accuracy)
	{
		m_marks.here = carto::FromLatLon(latitude, longitude);
		m_marks.accuracy = accuracy;
		if (m_engine) m_engine->SetHere(m_marks.here, accuracy);
	}

	void MapView::HideLocation()
	{
		m_marks.here = {};
		if (m_engine) m_engine->SetHere({}, 0);
	}

	void MapView::Heading(double value)
	{
		m_marks.heading = value * carto::Pi / 180;
		if (m_engine) m_engine->SetHeading(m_marks.heading);
	}

	void MapView::IsFollowing(bool value)
	{
		m_follows = value;
		if (m_engine) m_engine->Follow(value);
	}

	Windows::Foundation::IAsyncOperation<Windows::Foundation::Collections::IVectorView<Spot>> MapView::SearchAsync(hstring text)
	{
		auto const engine = m_engine;
		auto const transport = m_transport;
		co_await resume_background();
		std::vector<Spot> found;
		if (engine) for (auto const& f : engine->Search(to_string(text))) Add(found, *transport, f);
		// Who types "Hauptbahnhof" means the station, not the road of that name.
		for (size_t i = 1; i < found.size(); ++i)
			if (found[i].Kind == L"station")
				for (size_t at = i; at && found[at - 1].Kind == L"road" && found[at - 1].Name == found[at].Name; --at) std::swap(found[at - 1], found[at]);
		co_return single_threaded_vector(std::move(found)).GetView();
	}

	Windows::Foundation::IAsyncOperation<Windows::Foundation::Collections::IVectorView<Spot>> MapView::FindNearbyAsync(Cartograph::Maps::Highlight kind, double latitude, double longitude, double meters)
	{
		auto const engine = m_engine;
		auto const transport = m_transport;
		carto::Wanted const wanted(static_cast<carto::Category>(kind), m_settings.highlight.energies);
		co_await resume_background();
		std::vector<Spot> found;
		if (engine && kind != Cartograph::Maps::Highlight::None) for (auto const& f : engine->Near(wanted, carto::FromLatLon(latitude, longitude), meters, 200)) Add(found, *transport, f);
		co_return single_threaded_vector(std::move(found)).GetView();
	}

	Windows::Foundation::IAsyncOperation<Windows::Foundation::Collections::IVectorView<RegionOffer>> MapView::GetRegionOffersAsync()
	{
		auto const offers = std::make_shared<std::vector<carto::Offer>>();
		co_await m_regions->Offers(offers);
		std::vector<RegionOffer> list;
		for (auto const& o : *offers) list.push_back({ o.id, o.name, o.group, o.bytes, clock::from_time_t(time_t(o.day) * 86400), o.installed, o.newer });
		co_return single_threaded_vector(std::move(list)).GetView();
	}

	Windows::Foundation::IAsyncOperation<PlaceDetails> MapView::GetDetailsAsync(Spot spot)
	{
		auto const regions = m_regions;
		co_await resume_background();
		auto const d = regions->Lookup(carto::FromLatLon(spot.Latitude, spot.Longitude), NameOf(spot), to_string(spot.Kind)).value_or(carto::Details{});
		co_return PlaceDetails{ to_hstring(d.street), to_hstring(d.number), to_hstring(d.postcode), to_hstring(d.town), to_hstring(d.hours), to_hstring(d.phone), to_hstring(d.website), static_cast<Energies>(d.energies) };
	}

	Windows::Foundation::IAsyncOperation<Windows::Foundation::Collections::IMapView<hstring, hstring>> MapView::GetMoreAsync(Spot spot)
	{
		auto const regions = m_regions;
		co_await resume_background();
		std::map<hstring, hstring> more;
		if (auto const d = regions->Lookup(carto::FromLatLon(spot.Latitude, spot.Longitude), NameOf(spot), to_string(spot.Kind)))
			for (auto const& [key, value] : d->more) more.emplace(to_hstring(key), to_hstring(value));
		co_return single_threaded_map(std::move(more)).GetView();
	}

	Windows::Foundation::IAsyncOperation<Windows::Foundation::IReference<Spot>> MapView::GetClosestAsync(double latitude, double longitude)
	{
		auto const regions = m_regions;
		co_await resume_background();
		auto const at = carto::FromLatLon(latitude, longitude);
		auto const closest = regions->Closest(at);
		if (!closest) co_return nullptr;
		auto spot = ToSpot(at, closest->name, "");
		spot.Town = to_hstring(closest->town);
		co_return spot;
	}

	Windows::Foundation::IAsyncOperation<Windows::Foundation::Collections::IVectorView<Spot>> MapView::GetAddressesAsync(Spot street)
	{
		auto const regions = m_regions;
		co_await resume_background();
		auto const name = to_string(street.Name);
		auto numbers = regions->NumbersOf(carto::FromLatLon(street.Latitude, street.Longitude), name, to_string(street.Town));
		std::sort(numbers.begin(), numbers.end(), [](auto const& a, auto const& b) {
			int const x = std::atoi(a.first.c_str()), y = std::atoi(b.first.c_str());
			return x != y ? x < y : a.first < b.first;
		});
		numbers.erase(std::unique(numbers.begin(), numbers.end(), [](auto const& a, auto const& b) { return a.first == b.first; }), numbers.end());
		std::vector<Spot> found;
		for (auto const& [number, at] : numbers)
		{
			found.push_back(ToSpot(at, name + " " + number, "road"));
			found.back().Town = street.Town;
		}
		co_return single_threaded_vector(std::move(found)).GetView();
	}

	Route::Route(carto::Route route) : m_route(std::move(route))
	{
		auto const Latitude = [](double y) { return std::atan(std::sinh(carto::Pi * (1 - 2 * y))) * 180 / carto::Pi; };
		double left = 1, right = 0, top = 1, bottom = 0;
		for (auto const& p : m_route.line) { left = std::min(left, p.x); right = std::max(right, p.x); top = std::min(top, p.y); bottom = std::max(bottom, p.y); }
		m_south = Latitude(bottom); m_north = Latitude(top);
		m_west = (left - 0.5) * 360; m_east = (right - 0.5) * 360;
		std::vector<RouteStep> steps;
		auto const WayOf = [](carto::RoadKind kind) {
			switch (kind)
			{
			case carto::RoadKind::Service: return WayKind::Service;
			case carto::RoadKind::Track: return WayKind::Track;
			case carto::RoadKind::Path: return WayKind::Path;
			case carto::RoadKind::Steps: return WayKind::Steps;
			case carto::RoadKind::Ferry: return WayKind::Ferry;
			default: return WayKind::Road;
			}
		};
		for (auto const& s : m_route.steps)
		{
			auto const at = m_route.line.at(s.point);
			// Some meters on, as the first bit of a line is often drawn crooked.
			size_t on = s.point;
			double const away = 15 / 40'075'017. * std::cosh(carto::Pi * (1 - 2 * at.y));
			while (on + 1 < m_route.line.size() && std::hypot(m_route.line[on].x - at.x, m_route.line[on].y - at.y) < away) ++on;
			double const heading = std::atan2(m_route.line[on].x - at.x, at.y - m_route.line[on].y) * 180 / carto::Pi;
			steps.push_back({ static_cast<RouteTurn>(s.turn), s.exit, to_hstring(s.name), to_hstring(s.ref), to_hstring(s.toward), s.meters, s.seconds, Latitude(at.y), (at.x - 0.5) * 360, WayOf(s.kind), heading, s.bend });
		}
		m_steps = single_threaded_vector(std::move(steps)).GetView();
		std::vector<Windows::Foundation::Point> profile; // no finer than a phone can show
		if (m_route.hasHeights) for (auto const& [meters, height] : m_route.profile)
			if (profile.empty() || meters - profile.back().X > m_route.meters / 200) profile.push_back({ float(meters), float(height) });
		m_profile = single_threaded_vector(std::move(profile)).GetView();
		// A few meters of a path at its end are not worth a word, those of a ferry are.
		for (uint32_t bit = 0; bit < m_route.against.size(); ++bit)
			if (m_route.against[bit] > ((1u << bit) & (carto::Avoid::Tolls | carto::Avoid::Motorways | carto::Avoid::Ferries) ? 0 : 20)) m_against |= 1u << bit;
	}

	Windows::Foundation::IAsyncOperation<Cartograph::Maps::Route> MapView::FindRouteAsync(array_view<double const> places, RouteMode mode, double heading, RouteOptions options)
	{
		std::vector<carto::Point> through;
		for (uint32_t i = 0; i + 1 < places.size(); i += 2) through.push_back(carto::FromLatLon(places[i], places[i + 1]));
		carto::Avoid const avoid{ static_cast<uint8_t>(static_cast<uint32_t>(options.Avoid) & 127), static_cast<uint8_t>(std::clamp(options.MaxClimb, 0., 99.)), static_cast<uint8_t>(std::clamp(options.MaxDescent, 0., 99.)) };
		auto const regions = m_regions;
		co_await resume_background();
		auto route = through.size() > 1 ? regions->Way(through, static_cast<carto::Travel>(mode), heading * carto::Pi / 180, avoid) : std::nullopt;
		if (!route) co_return nullptr;
		co_return make<implementation::Route>(std::move(*route));
	}

	Windows::Foundation::IAsyncOperation<Windows::Foundation::Collections::IVectorView<Cartograph::Maps::Route>> MapView::FindAlternativesAsync(Cartograph::Maps::Route route)
	{
		auto const regions = m_regions;
		co_await resume_background();
		std::vector<Cartograph::Maps::Route> found;
		if (route) for (auto& r : regions->OtherWays(get_self<implementation::Route>(route)->Get())) found.push_back(make<implementation::Route>(std::move(r)));
		co_return single_threaded_vector(std::move(found)).GetView();
	}

	void MapView::ShowRoutes(Windows::Foundation::Collections::IVectorView<Cartograph::Maps::Route> const& routes, uint32_t chosen)
	{
		m_marks.route.clear();
		m_marks.stops.clear();
		m_marks.others.clear();
		for (uint32_t i = 0; routes && i < routes.Size(); ++i)
		{
			auto const& r = get_self<implementation::Route>(routes.GetAt(i))->Get();
			if (i != chosen) { m_marks.others.push_back({ i, r.line }); continue; }
			m_marks.route = r.line;
			for (auto const& s : r.steps) if (s.turn == carto::Turn::Start || s.turn == carto::Turn::Stop) m_marks.stops.push_back(r.line.at(s.point));
		}
		if (m_engine) m_engine->SetRoute(m_marks.route, m_marks.stops, m_marks.others);
	}

	Connection::Connection(carto::Connection connection) : m_connection(std::move(connection))
	{
		double left = 1, right = 0, top = 1, bottom = 0;
		std::vector<ConnectionLeg> legs;
		for (auto const& l : m_connection.legs)
		{
			for (auto const& p : l.way) { left = std::min(left, p.x); right = std::max(right, p.x); top = std::min(top, p.y); bottom = std::max(bottom, p.y); }
			legs.push_back({ static_cast<Vehicle>(l.by), to_hstring(l.line), to_hstring(l.toward), to_hstring(l.agency), ToStop(l.calls.front()), ToStop(l.calls.back()),
				static_cast<uint32_t>(l.calls.size() - 1), l.meters, l.live, l.cancelled });
		}
		// The start and the destination have no name of their own.
		if (!legs.empty() && legs.front().By == Vehicle::Walk) legs.front().From.Name = {};
		if (!legs.empty() && legs.back().By == Vehicle::Walk) legs.back().To.Name = {};
		m_legs = single_threaded_vector(std::move(legs)).GetView();
		auto const first = ToSpot({ left, top }, {}, {}), last = ToSpot({ right, bottom }, {}, {});
		m_north = first.Latitude; m_west = first.Longitude;
		m_south = last.Latitude; m_east = last.Longitude;
	}

	Windows::Foundation::DateTime Connection::Leaves() const { return ToTime(m_connection.Leaves()); }
	Windows::Foundation::DateTime Connection::Arrives() const { return ToTime(m_connection.Arrives()); }

	Windows::Foundation::Collections::IVectorView<ConnectionStop> Connection::StopsOf(uint32_t leg) const
	{
		std::vector<ConnectionStop> stops;
		auto const& calls = m_connection.legs.at(leg).calls;
		for (size_t i = 1; i + 1 < calls.size(); ++i) stops.push_back(ToStop(calls[i]));
		return single_threaded_vector(std::move(stops)).GetView();
	}

	static Windows::Foundation::IAsyncOperation<Windows::Foundation::Collections::IVectorView<Departure>> Leaving(std::shared_ptr<carto::Transport> transport, Spot stop, Windows::Foundation::DateTime from, size_t most, bool live)
	{
		co_await resume_background();
		std::vector<Departure> all;
		for (auto const& d : transport->Departures(carto::FromLatLon(stop.Latitude, stop.Longitude), to_string(stop.Name), to_string(stop.Kind), ToMinute(from), most, live))
			// The id of a trip in a timetable is where it stands there.
			all.push_back({ static_cast<Vehicle>(d.by), to_hstring(d.line), to_hstring(d.toward), to_hstring(d.platform), ToTime(d.planned), ToTime(d.at), d.live, d.cancelled,
				d.id.empty() ? L":" + to_hstring(d.trip) + L":" + to_hstring(d.stop) + L":" + to_hstring(d.day) : to_hstring(d.id), d.moved });
		co_return single_threaded_vector(std::move(all)).GetView();
	}

	Windows::Foundation::IAsyncOperation<Windows::Foundation::Collections::IVectorView<Departure>> MapView::GetDeparturesAsync(Spot stop, Windows::Foundation::DateTime from, uint32_t most)
	{
		return Leaving(m_transport, stop, from, std::clamp(most, 1u, 60u), true);
	}

	Windows::Foundation::IAsyncOperation<Windows::Foundation::Collections::IVectorView<Departure>> MapView::GetTimetableAsync(Spot stop, Windows::Foundation::DateTime from, uint32_t most)
	{
		return Leaving(m_transport, stop, from, most, false);
	}

	Windows::Foundation::IAsyncOperation<Windows::Foundation::Collections::IVectorView<StopPlatform>> MapView::GetPlatformsAsync(Spot stop)
	{
		auto const transport = m_transport;
		co_await resume_background();
		auto const [all, platforms] = transport->Platforms(carto::FromLatLon(stop.Latitude, stop.Longitude), to_string(stop.Name), to_string(stop.Kind));
		std::vector<StopPlatform> list;
		auto const add = [&](carto::Point at, std::string const& name, std::string const& kind, std::string const& code, carto::Vehicle by) {
			auto spot = ToSpot(at, name, kind);
			spot.Town = stop.Town;
			list.push_back({ spot, to_hstring(code), static_cast<Vehicle>(by) });
		};
		add(all.at, all.name, all.kind, {}, carto::Vehicle::Walk);
		if (platforms.size() > 1) for (auto const& p : platforms) add(p.at, carto::NameOf(all.name, p), std::string(carto::Transit::KindOf(p.by)), p.code, p.by);
		co_return single_threaded_vector(std::move(list)).GetView();
	}

	Windows::Foundation::IAsyncOperation<Windows::Foundation::Collections::IVectorView<StopLine>> MapView::GetLinesAsync(Spot platform)
	{
		auto const transport = m_transport;
		co_await resume_background();
		auto const name = to_string(platform.Name);
		auto const platforms = transport->Platforms(carto::FromLatLon(platform.Latitude, platform.Longitude), name, to_string(platform.Kind)).second;
		std::vector<StopLine> lines;
		auto const at = carto::FromLatLon(platform.Latitude, platform.Longitude);
		auto const it = std::min_element(platforms.begin(), platforms.end(), [&](auto const& a, auto const& b) { return carto::Meters(a.at, at) < carto::Meters(b.at, at); });
		if (it != platforms.end() && (platforms.size() == 1 || (carto::StopOf(name) != name && carto::Meters(it->at, at) < 10))) for (auto const& l : it->lines)
		{
			std::string goals;
			for (auto const& goal : l.goals) goals += (goals.empty() ? "" : ", ") + goal;
			lines.push_back({ static_cast<Vehicle>(l.by), to_hstring(l.name), to_hstring(goals) });
		}
		co_return single_threaded_vector(std::move(lines)).GetView();
	}

	Windows::Foundation::IAsyncOperation<Cartograph::Maps::Connection> MapView::GetRideAsync(Departure departure)
	{
		auto const transport = m_transport;
		co_await resume_background();
		carto::Departure d;
		d.line = to_string(departure.Line);
		d.toward = to_string(departure.Toward);
		d.planned = ToMinute(departure.Planned);
		if (swscanf_s(departure.Id.c_str(), L":%u:%u:%d", &d.trip, &d.stop, &d.day) != 3) d.id = to_string(departure.Id);
		auto ride = transport->Ride(d);
		if (!ride) co_return nullptr;
		co_return make<implementation::Connection>(std::move(*ride));
	}

	Windows::Foundation::IAsyncOperation<Windows::Foundation::Collections::IVectorView<Cartograph::Maps::Connection>> MapView::FindConnectionsAsync(double fromLatitude, double fromLongitude, double toLatitude, double toLongitude, Windows::Foundation::DateTime time, bool arrive)
	{
		auto const transport = m_transport;
		co_await resume_background();
		std::vector<Cartograph::Maps::Connection> all;
		for (auto& c : transport->Connect(carto::FromLatLon(fromLatitude, fromLongitude), carto::FromLatLon(toLatitude, toLongitude), ToMinute(time), arrive)) all.push_back(make<implementation::Connection>(std::move(c)));
		co_return single_threaded_vector(std::move(all)).GetView();
	}

	void MapView::ShowConnection(Cartograph::Maps::Connection const& connection)
	{
		m_marks.rides.clear();
		if (connection) for (auto const& l : get_self<implementation::Connection>(connection)->Get().legs)
		{
			carto::Marks::Ride ride{ l.way, {}, static_cast<uint8_t>(l.by) };
			if (l.by != carto::Vehicle::Walk) for (auto const& c : l.calls) ride.stops.push_back(c.at);
			m_marks.rides.push_back(std::move(ride));
		}
		if (m_engine) m_engine->SetRides(m_marks.rides);
	}

	Windows::Foundation::IAsyncOperation<Windows::Foundation::Collections::IVectorView<AlongSpot>> MapView::FindAlongAsync(Cartograph::Maps::Route route, hstring text, Highlight kind, double maxDetourMeters)
	{
		auto const regions = m_regions;
		auto const transport = m_transport;
		auto const energies = m_settings.highlight.energies;
		co_await resume_background();
		std::vector<AlongSpot> found;
		if (route) for (auto const& d : regions->Along(get_self<implementation::Route>(route)->Get(), carto::Wanted{ static_cast<carto::Category>(kind), energies }, to_string(text), std::clamp(maxDetourMeters, 0., 50'000.)))
		{
			auto const stop = transport->Find(d.place.at, d.place.name, d.place.kind);
			auto spot = stop ? ToSpot(d.place.at, stop->name, stop->kind) : ToSpot(d.place.at, d.place.name, d.place.kind);
			spot.Town = to_hstring(d.place.town);
			found.push_back({ spot, d.meters, d.seconds, d.from, static_cast<uint32_t>(d.stop) });
		}
		co_return single_threaded_vector(std::move(found)).GetView();
	}

	GuidanceState Guidance::Update(double latitude, double longitude, double accuracy, double heading, double speed)
	{
		auto const p = m_guidance.Update(carto::FromLatLon(latitude, longitude), accuracy, heading * carto::Pi / 180, speed);
		auto const at = ToSpot(p.at, {}, {});
		return { static_cast<uint32_t>(p.step), p.meters, p.left, p.seconds, at.Latitude, at.Longitude, p.bearing * 180 / carto::Pi, p.along, static_cast<uint32_t>(p.point),
			static_cast<uint32_t>(p.stops), static_cast<uint32_t>(p.beacons), static_cast<uint32_t>(p.limit), p.then, p.inside, p.off, p.arrived, static_cast<GuidanceCall>(p.call) };
	}

	GuidancePoint Guidance::At(double meters) const
	{
		auto const [point, bearing] = m_guidance.At(meters);
		auto const at = ToSpot(point, {}, {});
		return { at.Latitude, at.Longitude, bearing * 180 / carto::Pi };
	}

	void MapView::Guide(GuideView const& view)
	{
		constexpr double k = carto::Pi / 180;
		m_marks.here = carto::FromLatLon(view.Latitude, view.Longitude);
		m_marks.heading = view.Heading * k;
		m_marks.accuracy = 0;
		if (m_engine) m_engine->Guide({ *m_marks.here, m_marks.heading, view.Passed, view.IsOnRoute, view.Zoom, view.Bearing * k, view.Pitch * k, view.X, view.Y, view.Seconds });
	}

	void MapView::EndGuide()
	{
		m_marks.heading = std::nan("");
		if (m_engine) m_engine->EndGuide();
	}

	void MapView::AvoidsCarto(bool value)
	{
		m_settings.avoidsCarto = value;
		if (m_engine) m_engine->AvoidCarto(value);
	}

	void MapView::ShowDots(array_view<Spot const> spots)
	{
		m_dots.clear();
		for (auto const& s : spots) m_dots.push_back({ carto::FromLatLon(s.Latitude, s.Longitude), 0, 0, 0, 0, to_string(s.Name), to_string(s.Kind) });
		if (m_dots.size() > 300) m_dots.resize(300);
		if (m_engine) m_engine->SetDots(m_dots);
	}

	double MapView::Latitude() const
	{
		return std::atan(std::sinh(carto::Pi * (1 - 2 * View().center.y))) * 180 / carto::Pi;
	}
}
