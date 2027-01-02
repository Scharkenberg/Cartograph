#include "Engine.h"
#include "Log.h"
#include <d3d11.h>
#include <windows.ui.xaml.media.dxinterop.h>
#include <winrt/Windows.Devices.Input.h>
#include <winrt/Windows.Storage.h>
#include <winrt/Windows.System.h>
#include <winrt/Windows.System.Power.h>
#include <winrt/Windows.System.Threading.h>

using namespace winrt;
using namespace Windows::UI::Core;
using namespace Windows::UI::Input;
using namespace std::chrono_literals;

namespace carto
{
	namespace
	{
		double Seconds(std::chrono::steady_clock::duration d) { return std::chrono::duration<double>(d).count(); }
		constexpr auto DoubleTap = 300ms;
		double Length(Point p) { return std::hypot(p.x, p.y); }
	}

	void Engine::Start()
	{
		using namespace Windows::System::Threading;
		m_store = std::make_shared<NameStore>(std::wstring(Windows::Storage::ApplicationData::Current().LocalCacheFolder().Path()) + L"\\names.bin");
		ThreadPool::RunAsync([self = shared_from_this()](auto&&) { self->Run(); }, WorkItemPriority::High, WorkItemOptions::TimeSliced);
	}

	void Engine::Post(std::function<void()> work)
	{
		std::lock_guard const lock(m_queueLock);
		m_queue.push_back(std::move(work));
		if (m_wake) m_wake.RunAsync(CoreDispatcherPriority::Normal, [] {}); // ends the wait in Run
	}

	void Engine::RunQueue()
	{
		for (;;)
		{
			std::function<void()> work;
			{
				std::lock_guard const lock(m_queueLock);
				if (m_queue.empty()) return;
				work = std::move(m_queue.front());
				m_queue.pop_front();
			}
			work();
		}
	}

	void Engine::Run()
	{
		try
		{
			Log(L"map thread: started; input next");
			using Types = CoreInputDeviceTypes;
			m_input = m_panel.CreateCoreIndependentInputSource(Types::Touch | Types::Mouse | Types::Pen);
			m_input.PointerPressed([this](auto&&, PointerEventArgs const& e) { Pressed(e.CurrentPoint()); });
			m_input.PointerMoved([this](auto&&, PointerEventArgs const& e) { Moved(e.CurrentPoint()); });
			m_input.PointerReleased([this](auto&&, PointerEventArgs const& e) { Released(e.CurrentPoint().PointerId(), L"up"); });
			m_input.PointerCaptureLost([this](auto&&, PointerEventArgs const& e) { Released(e.CurrentPoint().PointerId(), L"taken away"); });
			m_input.PointerWheelChanged([this](auto&&, PointerEventArgs const& e) { Wheel(e.CurrentPoint()); });
			auto const dispatcher = m_input.Dispatcher();
			{
				std::lock_guard const lock(m_queueLock);
				m_wake = dispatcher;
			}
			Log(L"map thread: input ready; web client next");
			m_source = std::make_shared<Source>(m_settings.avoidsCarto ? hstring() : m_settings.key);
			m_regions->HideCarto(m_settings.avoidsCarto);
			m_regions->Open();
			Log(L"map thread: fonts next");
			m_glyphs = std::make_shared<Glyphs>();
			MakeRenderer();
			if (sourceChanged) sourceChanged(m_source->IsCarto());

			Log(L"map thread: running");
			auto last = Clock::now();
			bool resting = true, unreported = false;
			while (!m_stop) try
			{
				RunQueue();
				if (m_stop) break;
				if (!(m_dirty || Moving()) || !m_resizeWidth)
				{
					// With a finger down the map only waits for its next move.
					if (unreported && m_fingers.empty())
					{
						unreported = false;
						wchar_t rate[32]{}; // of a few frames it says nothing
						if (m_counted >= 10 && m_busy > 0) swprintf_s(rate, L" at %.0f per second", (m_counted - 1) / m_busy);
						Log(L"rest: frame %llu, %d frames%ls, work %.1f ms, worst %.1f ms, zoom %.2f, turned %.0f, tilted %.0f, %zu tiles, %zu KB", static_cast<unsigned long long>(m_frame), m_counted, rate, m_work / std::max(1, m_counted), m_worst, m_camera.zoom, m_camera.bearing * 180 / Pi, m_camera.pitch * 180 / Pi, m_tiles.size(), m_bytes >> 10);
					}
					resting = true;
					TellView(true);
					dispatcher.ProcessEvents(CoreProcessEventsOption::ProcessOneAndAllPending);
					continue;
				}
				dispatcher.ProcessEvents(CoreProcessEventsOption::ProcessAllIfPresent);
				auto const now = Clock::now();
				double const since = Seconds(now - last);
				double const step = resting ? 1 / 60.0 : std::min(0.1, since);
				bool const begins = resting && since > 0.25; // a new movement, not a pause within one
				last = now;
				if (begins) { m_work = m_worst = m_busy = 0; m_counted = 0; }
				Frame(step);
				if (!begins) m_busy += since;
				resting = false;
				unreported = true;
			}
			catch (...) { Recover(); }
		}
		catch (...)
		{
			std::lock_guard const lock(m_sharedLock);
			m_shared.error = to_message().c_str();
			Log(L"map thread: STOPPED by an error: %ls", m_shared.error.c_str());
		}
		{
			std::lock_guard const lock(m_queueLock);
			m_wake = nullptr;
			m_queue.clear();
		}
		++m_generation;
		m_input = nullptr;
		m_renderer = nullptr;
		m_tiles.clear();
	}

	// Called while an error is handled: the graphics driver began anew, or memory ran out. All is made again, unless that doesn't help.
	void Engine::Recover()
	{
		auto const now = Clock::now();
		if (now - m_failedAt > 60s) m_failures = 0;
		m_failedAt = now;
		if (++m_failures > 4) throw;
		Log(L"map thread: %ls; makes the graphics again", to_message().c_str());
		m_renderer = nullptr;
		ClearTiles();
		for (int i = 0;; ++i)
		{
			try { MakeRenderer(); return; }
			catch (...) { if (i == 3) throw; }
			Sleep(500); // a driver takes a moment
		}
	}

	void Engine::MakeRenderer()
	{
		m_renderer = std::make_unique<Renderer>(m_settings.basic);
		m_newAtlas = m_namesStale = m_dirty = true;
		if (m_resizeWidth) m_renderer->Resize(m_resizeWidth, m_resizeHeight, m_scaleX, m_scaleY);
		com_ptr<IDXGISwapChain1> chain;
		chain.copy_from(m_renderer->Chain());
		m_panel.Dispatcher().RunAsync(CoreDispatcherPriority::Normal, [panel = m_panel, chain] {
			HRESULT const hr = panel.as<ISwapChainPanelNative>()->SetSwapChain(chain.get());
			Log(L"graphics: panel takes the swap chain, 0x%08X", static_cast<uint32_t>(hr));
		});
		std::lock_guard const lock(m_sharedLock);
		m_shared.adapter = m_renderer->Adapter();
	}

	void Engine::Resize(double width, double height, float scaleX, float scaleY)
	{
		Post([=, this] {
			m_scaleX = scaleX;
			m_scaleY = scaleY;
			m_resizeWidth = uint32_t(std::lround(width * scaleX));
			m_resizeHeight = uint32_t(std::lround(height * scaleY));
			if (!m_resizeWidth || !m_resizeHeight) { m_resizeWidth = 0; return; }
			m_camera.width = m_resizeWidth;
			m_camera.height = m_resizeHeight;
			m_camera.dpi = scaleX;
			if (m_renderer) m_renderer->Resize(m_resizeWidth, m_resizeHeight, scaleX, scaleY);
			m_dirty = m_namesStale = true;
		});
	}

	void Engine::SetKey(hstring key)
	{
		Post([this, key = std::move(key)] {
			if (key == m_settings.key) return;
			m_settings.key = key;
			if (!m_settings.avoidsCarto) ChangeSource();
		});
	}

	void Engine::AvoidCarto(bool avoid)
	{
		Post([=, this] {
			if (avoid == m_settings.avoidsCarto) return;
			m_settings.avoidsCarto = avoid;
			m_regions->HideCarto(avoid);
			auto const list = m_regions->List();
			if (m_source->IsCarto() || !m_settings.key.empty() || std::any_of(list.begin(), list.end(), [](RegionInfo const& r) { return r.fromCarto; })) ChangeSource();
		});
	}

	void Engine::ChangeSource()
	{
		m_source = std::make_shared<Source>(m_settings.avoidsCarto ? hstring() : m_settings.key);
		ClearTiles();
		if (sourceChanged) sourceChanged(m_source->IsCarto());
	}

	void Engine::SetView(Point center, double zoom, double bearing, double pitch)
	{
		Post([=, this] {
			m_motion.on = false;
			m_speed = {};
			m_camera.center = center;
			m_camera.zoom = zoom;
			m_camera.bearing = bearing;
			m_camera.pitch = pitch;
			m_camera.Clamp();
			m_dirty = m_namesStale = true;
		});
	}

	void Engine::MoveTo(Point center, double zoom, double bearing, double pitch)
	{
		Post([=, this] { Travel(center, zoom, bearing, pitch); });
	}

	void Engine::Travel(Point center, double zoom, double bearing, double pitch)
	{
		if (!m_fingers.empty()) return;
		m_speed = {};
		Motion m{ .on = true, .travels = true, .length = 0.4, .zoom0 = m_camera.zoom, .zoom1 = zoom, .bearing0 = m_camera.bearing, .bearing1 = bearing,
			.pitch0 = m_camera.pitch, .pitch1 = pitch, .from = m_camera.center, .to = center };
		double const away = std::hypot(center.x - m.from.x, center.y - m.from.y) * TileDips * m_camera.dpi * std::exp2(std::min(zoom, m.zoom0));
		if (away > 2 * std::max(m_camera.width, m_camera.height) || std::abs(zoom - m.zoom0) > 4)
		{
			// Too far: starts right above the target.
			m.from = center;
			m.zoom0 = std::max(Camera::MinZoom, zoom - 0.5);
			m.bearing0 = bearing;
			m.pitch0 = pitch;
		}
		m.bearing1 = m.bearing0 + std::remainder(m.bearing1 - m.bearing0, 2 * Pi); // the short way
		m_motion = m;
		m_dirty = true;
	}

	// ---- marks ----

	void Engine::SetHere(std::optional<Point> at, double accuracy)
	{
		Post([=, this] {
			bool const first = at && !m_marks.here;
			m_marks.here = at;
			m_marks.accuracy = accuracy;
			m_dirty = true;
			if (at && m_follows) Travel(*at, first ? std::max(m_camera.zoom, 15.5) : m_motion.on ? m_motion.zoom1 : m_camera.zoom, m_motion.on ? m_motion.bearing1 : m_camera.bearing, m_motion.on ? m_motion.pitch1 : m_camera.pitch);
		});
	}

	void Engine::SetHeading(double radians)
	{
		Post([=, this] {
			m_marks.heading = radians;
			if (!m_marks.here) return;
			Point const p = m_camera.ToScreen(*m_marks.here);
			m_dirty = m_dirty || (p.x > 0 && p.y > 0 && p.x < m_camera.width && p.y < m_camera.height);
		});
	}

	void Engine::Follow(bool follow)
	{
		{
			std::lock_guard const lock(m_sharedLock);
			m_shared.follows = follow;
		}
		Post([=, this] {
			m_follows = follow;
			if (follow && m_marks.here && !m_marks.guided) Travel(*m_marks.here, std::max(m_camera.zoom, 15.5), m_camera.bearing, m_camera.pitch);
		});
	}

	void Engine::Guide(GuideStep step)
	{
		Post([=, this] {
			Glide g{ .on = true, .from = m_marks.here.value_or(step.at), .heading0 = std::isnan(m_marks.heading) ? step.heading : m_marks.heading,
				.zoom0 = m_camera.zoom, .bearing0 = m_camera.bearing, .pitch0 = m_camera.pitch, .to = step };
			if (Meters(g.from, step.at) > 1000) g.from = step.at;
			m_marks.guided = true;
			m_marks.onRoute = step.onRoute;
			m_marks.passed = step.passed;
			m_marks.here = g.from;
			m_glide = g;
			if (m_follows && m_fingers.empty()) { m_motion.on = false; m_speed = {}; }
			if (GlidePixels() < 0.5) m_glide.t = 1; // at a red light one frame is enough
			m_dirty = true;
		});
	}

	// How far the glide moves the picture in all.
	double Engine::GlidePixels() const
	{
		auto const& g = m_glide;
		double const moved = std::hypot(g.to.at.x - g.from.x, g.to.at.y - g.from.y) * m_camera.Scale() + std::abs(std::remainder(g.to.heading - g.heading0, 2 * Pi)) * 20 * m_camera.dpi;
		if (!m_follows) return moved;
		return moved + (std::abs(std::remainder(g.to.bearing - g.bearing0, 2 * Pi)) + std::abs(g.to.pitch - g.pitch0) + std::abs(g.to.zoom - g.zoom0)) * m_camera.height;
	}

	void Engine::EndGuide()
	{
		Post([this] {
			m_glide.on = m_marks.guided = false;
			m_marks.heading = std::nan("");
			m_dirty = true;
		});
	}

	void Engine::StopFollowing()
	{
		if (!m_follows) return;
		m_follows = false;
		m_untold = true;
		std::lock_guard const lock(m_sharedLock);
		m_shared.follows = false;
	}

	// Regions know more than the tiles that were on the screen, so what both have comes from them.
	std::vector<Found> Engine::Search(std::string const& query)
	{
		auto const center = View().center;
		auto found = m_regions->Find(query, center, 30);
		size_t const known = found.size();
		for (auto& f : m_store->Find(query, center, 30))
			if (std::none_of(found.begin(), found.begin() + std::ptrdiff_t(known), [&](Found const& k) { return k.name == f.name && Meters(k.at, f.at) < (f.wide ? 5000 : 200); })) found.push_back(std::move(f));
		std::stable_sort(found.begin(), found.end(), [](Found const& a, Found const& b) { return a.score < b.score; });
		if (found.size() > 30) found.resize(30);
		return found;
	}

	std::vector<Found> Engine::Near(Wanted category, Point center, double meters, size_t most)
	{
		auto const begin = Clock::now();
		auto found = m_regions->Near(category, center, meters, most);
		size_t const known = found.size();
		for (auto& f : m_store->Near(category, center, meters, most))
			if (std::none_of(found.begin(), found.begin() + std::ptrdiff_t(known), [&](Found const& k) { return Meters(k.at, f.at) < (k.name == f.name ? 200 : k.kind == f.kind && IsStation(CategoryOf(f.kind)) ? 60 : 0); })) found.push_back(std::move(f));
		std::stable_sort(found.begin(), found.end(), [](Found const& a, Found const& b) { return a.score < b.score; });
		if (found.size() > most) found.resize(most);
		Log(L"nearby: %zu found, %zu of them in regions, %.0f ms", found.size(), known, Seconds(Clock::now() - begin) * 1000);
		return found;
	}

	void Engine::Trim()
	{
		m_store->Flush(); // at once: the app is about to be frozen
		Post([this] { if (m_renderer) m_renderer->Trim(); });
	}

	// The nearest thing under a finger, which is not an exact tool.
	Spot Engine::SpotAt(Point screen) const
	{
		double best = 14 * m_camera.dpi;
		Spot const* found = nullptr;
		for (auto const* const list : { &m_dots, &m_spots }) for (auto const& s : *list)
		{
			if (found && list == &m_spots && found >= m_dots.data() && found < m_dots.data() + m_dots.size()) break; // a dot lies above the names
			Point const p = m_camera.ToScreen(s.at);
			double const x = screen.x - p.x, y = screen.y - p.y;
			double const away = std::hypot(std::max({ s.left - x, 0.0, x - s.right }), std::max({ s.top - y, 0.0, y - s.bottom })) + std::hypot(x, y) / 1000;
			if (away < best) { best = away; found = &s; }
		}
		return found ? *found : Spot{ m_camera.ToWorld(screen), 0, 0, 0, 0, {}, {} };
	}

	// The address comes with the next names.
	void Engine::SetPin(std::optional<Point> at, bool platforms)
	{
		auto const forget = [this] { std::lock_guard const lock(m_sharedLock); m_shared.address = {}; };
		forget();
		Post([=, this] {
			forget();
			m_marks.pin = at;
			m_marks.platforms = platforms;
			m_dirty = true;
			if (at) m_namesStale = true;
		});
	}

	void Engine::Retry()
	{
		Post([this] {
			std::erase_if(m_tiles, [](auto const& e) { return !e.second.ready && !e.second.waiting; });
			m_dirty = true;
		});
	}

	// ---- drawing ----

	void Engine::Frame(double seconds)
	{
		auto const start = Clock::now();
		m_fresh = m_saving ? 1 : std::min(1.0, m_fresh + seconds / 0.15);
		m_dirty = m_fresh < 1;
		Advance(seconds);

		++m_frame;
		auto const cover = [this](Camera const& camera) {
			return FindCover(camera, m_source->MaxZoom(), [this](TileId t) {
				auto const it = m_tiles.find(t.Key());
				return it != m_tiles.end() && it->second.ready;
			}, [this](TileId t) { return m_regions->Depth(t); });
		};
		auto const [wanted, shown] = cover(m_camera);
		std::vector<std::pair<TileId, GpuTile const*>> tiles;
		uint32_t origin = 0;
		for (auto const t : shown)
		{
			auto& entry = m_tiles[t.Key()];
			entry.used = m_frame;
			tiles.emplace_back(t, &entry.tile);
			origin |= entry.origin;
		}
		if (!origin && std::any_of(wanted.begin(), wanted.end(), [this](TileId t) { auto const it = m_tiles.find(t.Key()); return it != m_tiles.end() && it->second.attempts; })) origin = Origin::Missing;
		if (origin && origin != m_origin)
		{
			m_origin = origin;
			if (originChanged) originChanged(origin);
		}
		if (m_motion.on) // only what is needed where it ends, and that at once
		{
			auto end = m_camera;
			m_motion.Put(end, 1);
			AskForTiles(cover(end).wanted);
		}
		else AskForTiles(wanted);
		DropOldTiles();

		// Names are chosen again on another thread: a few times a second while the map moves, and once when it rests.
		if (m_namesStale && !m_placing && ((!Moving() && m_fingers.empty()) || start - m_placedAt > (m_glide.on ? 1000ms : 250ms)))
		{
			std::vector<NamedTile> named;
			for (auto const& [id, tile] : tiles) named.push_back({ id, tile->mesh });
			PlaceNames(std::move(named));
		}

		bool const first = m_frame <= 3; // the likeliest to fail
		if (first) Log(L"frame %llu: drawing %zu tiles", static_cast<unsigned long long>(m_frame), tiles.size());
		m_markVertices.clear();
		size_t const below = m_marks.Build(m_camera, m_markVertices);
		m_renderer->Draw(m_camera, tiles, GetTheme(m_settings.dark), m_markVertices, below, m_settings.layers, m_renderer->HasWalls() && !m_saving, float(m_fresh));
		double const work = Seconds(Clock::now() - start) * 1000;

		if (start - m_powerChecked > 2s)
		{
			m_powerChecked = start;
			using namespace Windows::System::Power;
			m_saving = PowerManager::EnergySaverStatus() == EnergySaverStatus::On;
			m_onBattery = PowerManager::PowerSupplyStatus() == PowerSupplyStatus::NotPresent;
		}
		if (first) Log(L"frame %llu: presenting", static_cast<unsigned long long>(m_frame));
		bool const glides = m_glide.on && m_fingers.empty() && !m_motion.on;
		UINT every = m_saving || (glides && m_onBattery) ? 2 : 1;
		// Who walks moves the map by a few pixels a second. Frames closer than a pixel look the same.
		if (glides) every = std::clamp(UINT(60 * std::max(0.05, m_glide.to.seconds) / std::max(1.0, GlidePixels())), every, 4u);
		HRESULT const hr = m_renderer->Present(every);
		if (first || FAILED(hr)) Log(L"frame %llu: presented, 0x%08X", static_cast<unsigned long long>(m_frame), static_cast<uint32_t>(hr));
		check_hresult(hr); // see Recover

		m_work += work;
		m_worst = std::max(m_worst, work);
		++m_counted;
		{
			std::lock_guard const lock(m_sharedLock);
			m_shared.camera = m_camera;
		}
		TellView(false);
		std::lock_guard const lock(m_sharedLock);
		m_shared.workMs = m_work / m_counted;
		m_shared.worstMs = m_worst;
		if (m_busy > 0.2) m_shared.fps = (m_counted - 1) / m_busy;
		m_shared.drawCalls = m_renderer->DrawCalls();
		m_shared.tiles = tiles.size();
		m_shared.bytes = m_bytes;
		m_shared.names = m_nameCount;
		m_shared.frames = m_frame;
	}

	// Tells the app about a new view: at once when it turned or tilted, else now and then, and at last when it rests.
	void Engine::TellView(bool rests)
	{
		auto const now = Clock::now();
		bool const turned = m_camera.bearing != m_told.bearing || m_camera.pitch != m_told.pitch;
		bool const moved = turned || m_camera.zoom != m_told.zoom || m_camera.center.x != m_told.center.x || m_camera.center.y != m_told.center.y;
		m_untold = m_untold || moved;
		if (!(rests ? m_untold : (turned && !m_glide.on) || (moved && now - m_toldAt > 200ms))) return;
		if (rests) m_untold = false;
		m_told = m_camera;
		m_toldAt = now;
		if (viewChanged) viewChanged();
	}

	void Engine::Motion::Put(Camera& camera, double k) const
	{
		camera.zoom = zoom0 + (zoom1 - zoom0) * k;
		camera.bearing = bearing0 + (bearing1 - bearing0) * k;
		camera.pitch = pitch0 + (pitch1 - pitch0) * k;
		if (travels) camera.center = { from.x + (to.x - from.x) * k, from.y + (to.y - from.y) * k };
		camera.Clamp();
		if (!travels) camera.Hold(world, screen);
	}

	void Engine::Advance(double seconds)
	{
		if (m_glide.on)
		{
			auto& g = m_glide;
			g.t = std::min(1.0, g.t + seconds / std::max(0.05, g.to.seconds));
			auto const between = [&](double a, double b) { return a + (b - a) * g.t; };
			auto const turn = [&](double a, double b) { return a + std::remainder(b - a, 2 * Pi) * g.t; };
			m_marks.here = Point{ between(g.from.x, g.to.at.x), between(g.from.y, g.to.at.y) };
			m_marks.heading = turn(g.heading0, g.to.heading);
			if (m_follows && m_fingers.empty())
			{
				m_camera.zoom = between(g.zoom0, g.to.zoom);
				m_camera.bearing = turn(g.bearing0, g.to.bearing);
				m_camera.pitch = between(g.pitch0, g.to.pitch);
				m_camera.Clamp();
				m_camera.Hold(*m_marks.here, { m_camera.width * g.to.x, m_camera.height * g.to.y });
				m_namesStale = true;
			}
			if (g.t >= 1) g.on = false;
			m_dirty = true;
		}
		if (m_motion.on)
		{
			m_motion.t = std::min(1.0, m_motion.t + seconds / m_motion.length);
			m_motion.Put(m_camera, 1 - std::pow(1 - m_motion.t, 3));
			m_namesStale = true;
			if (m_motion.t >= 1) m_motion.on = false;
			m_dirty = true;
		}
		else if (Length(m_speed) > 0)
		{
			Point const world = m_camera.ToWorld(m_speedAt);
			m_camera.Hold(world, { m_speedAt.x + m_speed.x * seconds, m_speedAt.y + m_speed.y * seconds });
			double const keep = std::exp(-seconds * 4);
			m_speed = { m_speed.x * keep, m_speed.y * keep };
			if (Length(m_speed) < 12 * m_camera.dpi) m_speed = {};
			m_namesStale = m_dirty = true;
		}
	}

	void Engine::PlaceNames(std::vector<NamedTile> tiles)
	{
		m_placing = true;
		m_namesStale = false;
		m_placedAt = Clock::now();
		bool const whole = std::exchange(m_newAtlas, false);
		Windows::System::Threading::ThreadPool::RunAsync([self = shared_from_this(), glyphs = m_glyphs, places = m_places, camera = m_camera, pin = m_marks.pin, tiles = std::move(tiles), highlight = m_settings.highlight, layers = m_settings.layers, textSize = m_settings.textSize, regions = m_regions, transport = m_transport, nearby = m_nearby, notes = m_notes, before = m_shownNames, whole](auto&&) mutable {
			auto const begin = Clock::now();
			LabelSet set;
			std::vector<uint8_t> rows;
			std::pair<int, int> changed{};
			Whereabouts where;
			std::optional<Address> address;
			std::vector<uint64_t> shown;
			try
			{
				where = places->Find(camera, tiles);
				if (pin) address = places->AddressOf(*pin, tiles);
				glyphs->MakeRoom();
				// Tiles have house numbers only at their highest zoom, and not all sources do. What regions know is always there.
				bool const more = (layers & Layers::HouseNumbers) && camera.zoom >= GetTextStyle(Text::Number).minZoom;
				if (more)
				{
					double const reach = std::hypot(camera.width, camera.height) / 2 / camera.Scale();
					Point const c = camera.center;
					uint32_t const changes = regions->GuideChanges();
					if (changes != nearby->changes || c.x - reach < nearby->from.x || c.y - reach < nearby->from.y || c.x + reach > nearby->to.x || c.y + reach > nearby->to.y)
					{
						nearby->changes = changes;
						nearby->from = { c.x - reach * 2, c.y - reach * 2 };
						nearby->to = { c.x + reach * 2, c.y + reach * 2 };
						nearby->numbers = regions->Numbers(nearby->from, nearby->to);
					}
				}
				// A region knows more places than any tile, and more about its stations. What was chosen is shown from far out, too.
				bool const chosen = highlight.category != Category::Other;
				if (chosen ? camera.zoom >= 8 : (layers & Layers::Places) && camera.zoom >= LandmarkZoom)
				{
					// Names don't wait for the timetables. The stops come with them.
					bool const hasStops = transport->IsOpen([self] { self->Post([self = self.get()] { self->m_namesStale = self->m_dirty = true; }); });
					uint32_t const changes = (regions->GuideChanges() + transport->Changes()) * 2 + hasStops;
					if (nearby->placeChanges != changes) nearby->replaced.clear();
					if (nearby->placeChanges != changes || nearby->places.size() > 24 || nearby->wanted.category != highlight.category || nearby->wanted.energies != highlight.energies) nearby->places.clear();
					nearby->wanted = highlight;
					nearby->placeChanges = changes;
					for (size_t i = 0, count = tiles.size(); i < count; ++i)
					{
						auto const id = tiles[i].id;
						bool const distant = chosen && id.z < 14; // such a tile covers a lot
						auto& known = nearby->places[id.Key()];
						if (!known)
						{
							auto const all = std::make_shared<TileMesh>(*regions->Places(id, distant ? highlight : Wanted()));
							if (!hasStops) std::erase_if(all->pois, [](Poi const& p) { return p.category == Category::Stops; });
							else if (!distant || highlight.category == Category::Stops) transport->ReplaceStops(id, *all);
							known = all;
						}
						if (!known->pois.empty()) tiles.push_back({ id, known });
					}
				}
				static Numbers const none;
				auto const replaced = [&](NamedTile const& tile, Poi const& p) {
					if (!(nearby->placeChanges & 1)) return true;
					auto const [it, isNew] = nearby->replaced.try_emplace(tile.id.Key() * 1000003 ^ p.text);
					double const side = std::exp2(-tile.id.z);
					if (isNew) it->second = transport->Find({ (tile.id.x + p.x / double(TileExtent)) * side, (tile.id.y + p.y / double(TileExtent)) * side }, std::string(tile.mesh->NameOf(p)), std::string(tile.mesh->KindOf(p))).has_value();
					// The map's tiles also name rail yards, as just "railway". A region knows which places are stations.
					if (isNew && !it->second && tile.mesh->KindOf(p) == "railway")
					{
						auto const& known = nearby->places[tile.id.Key()];
						it->second = known && std::any_of(known->pois.begin(), known->pois.end(), [](Poi const& o) { return o.category != Category::Stops; });
					}
					return it->second;
				};
				set = PlaceLabels(camera, tiles, *glyphs, highlight, layers, more ? nearby->numbers : none, notes ? *notes : std::vector<Note>(), replaced, pin, textSize);
				shown = MarkFresh(set, *before);
				changed = glyphs->TakeChanged();
				if (whole) changed = { 0, Glyphs::AtlasSize };
				auto const at = glyphs->Pixels().begin();
				rows.assign(at + ptrdiff_t(changed.first) * Glyphs::AtlasSize, at + ptrdiff_t(changed.second) * Glyphs::AtlasSize);
			}
			catch (...) { Log(L"names: %ls", to_message().c_str()); } // a map without names is better than none
			Log(L"names: %zu placed, %zu to tap, in %.0f ms", set.names, set.spots.size(), Seconds(Clock::now() - begin) * 1000);
			self->Post([self = self.get(), set = std::move(set), rows = std::move(rows), shown = std::move(shown), changed, pin, address, place = to_hstring(where.place), region = to_hstring(where.region)]() mutable {
				self->m_placing = false;
				self->m_dirty = true;
				{
					std::lock_guard const lock(self->m_sharedLock);
					self->m_untold = self->m_untold || place != self->m_shared.place || region != self->m_shared.region;
					self->m_shared.place = std::move(place);
					self->m_shared.region = std::move(region);
					auto const& now = self->m_marks.pin;
					if (address && now && now->x == pin->x && now->y == pin->y)
					{
						self->m_untold = self->m_untold || *address != self->m_shared.address;
						self->m_shared.address = *address;
					}
				}
				if (!self->m_renderer) return;
				if (!rows.empty()) self->m_renderer->SetAtlas(rows, changed.first, changed.second);
				self->m_nameCount = set.names;
				if (std::any_of(set.vertices.begin(), set.vertices.end(), [](LabelVertex const& v) { return v.fresh; })) self->m_fresh = 0;
				self->m_shownNames = std::make_shared<std::vector<uint64_t> const>(std::move(shown));
				self->m_spots = std::move(set.spots);
				self->m_renderer->SetLabels(std::move(set));
			});
		});
	}

	// ---- tiles ----

	void Engine::AskForTiles(std::vector<TileId> const& wanted)
	{
		auto const now = Clock::now();
		for (auto const t : wanted)
		{
			if (m_loading >= 8) return;
			// One that failed gets another chance when it is still looked at after a while.
			if (auto const it = m_tiles.find(t.Key()); it != m_tiles.end() && (it->second.ready || it->second.waiting || now - it->second.failed < 60s)) continue;
			// A slow network doesn't hold up what is on the device.
			if ((m_loading >= 4 || (m_loading && !m_source->KnowsServer())) && !m_regions->Has(t)) continue;
			m_tiles[t.Key()] = {};
			m_tiles[t.Key()].waiting = true;
			++m_loading;
			Load(t);
		}
	}

	void Engine::Load(TileId id)
	{
		auto const origin = std::make_shared<uint32_t>(); // set when a region has the tile
		Source::Done done = [self = shared_from_this(), id, origin, generation = m_generation, walls = id.z >= 13 && m_renderer && m_renderer->HasWalls()](Source::Result result, std::span<uint8_t const> data) {
			auto mesh = std::make_shared<TileMesh>();
			if (result == Source::Result::Ready)
			{
				auto const begin = Clock::now();
				try
				{
					*mesh = BuildTile(data, walls);
					Log(L"tile %d/%d/%d: %zu vertices, %zu names, %zu places, %zu house numbers, built in %.0f ms", id.z, id.x, id.y, mesh->vertices.size(), mesh->names.size(), mesh->pois.size(), mesh->numbers.size(), Seconds(Clock::now() - begin) * 1000);
					self->m_store->Add(id, *mesh);
				}
				catch (std::exception const& e)
				{
					Log(L"tile %d/%d/%d: %hs", id.z, id.x, id.y, e.what());
					result = Source::Result::None;
				}
			}
			self->Post([self = self.get(), id, generation, result, mesh, origin] {
				std::optional<GpuTile> tile;
				if (self->m_renderer && generation == self->m_generation && (result == Source::Result::Ready || result == Source::Result::None))
					tile = self->m_renderer->Upload(std::move(*mesh));
				self->Arrived(generation, id, result, std::move(tile), *origin);
			});
		};
		if (m_regions->Has(id)) LoadStored(id, origin, std::move(done));
		else Source::Fetch(m_source, id, std::move(done));
	}

	fire_and_forget Engine::LoadStored(TileId id, std::shared_ptr<uint32_t> origin, Source::Done done)
	{
		auto const regions = m_regions;
		auto const source = m_source;
		co_await resume_background();
		bool carto = false;
		if (auto const data = regions->Read(id, carto))
		{
			*origin = carto ? Origin::OfflineCarto : Origin::OfflineFree;
			done(data->empty() ? Source::Result::None : Source::Result::Ready, *data);
		}
		else Source::Fetch(source, id, std::move(done));
	}

	void Engine::Arrived(uint32_t generation, TileId id, Source::Result result, std::optional<GpuTile> tile, uint32_t origin)
	{
		if (generation != m_generation) return;
		--m_loading;
		m_dirty = true;
		if (result == Source::Result::Changed)
		{
			ClearTiles();
			if (sourceChanged) sourceChanged(m_source->IsCarto());
			return;
		}
		auto& entry = m_tiles[id.Key()];
		entry.waiting = false;
		if (tile)
		{
			entry.tile = std::move(*tile);
			entry.ready = true;
			entry.origin = origin ? origin : m_source->IsCarto() ? uint32_t(Origin::OnlineCarto) : uint32_t(Origin::OnlineFree);
			entry.used = m_frame;
			m_bytes += entry.tile.bytes;
			m_namesStale = true;
			return;
		}
		// Asks again after 2, 4 and 8 seconds, then waits for the network to change, or for AskForTiles.
		if (++entry.attempts > 3) { entry.failed = Clock::now(); return; }
		entry.waiting = true;
		using namespace Windows::System::Threading;
		ThreadPoolTimer::CreateTimer([self = shared_from_this(), generation, id](auto&&) {
			self->Post([self = self.get(), generation, id] {
				if (generation != self->m_generation) return;
				++self->m_loading;
				self->Load(id);
			});
		}, std::chrono::seconds(1 << entry.attempts));
	}

	void Engine::DropOldTiles()
	{
		static auto const limit = size_t(std::clamp<uint64_t>(Windows::System::MemoryManager::AppMemoryUsageLimit() / 8, 12 << 20, 64 << 20));
		while (m_bytes > limit)
		{
			auto oldest = m_tiles.end();
			for (auto it = m_tiles.begin(); it != m_tiles.end(); ++it)
				if (it->second.ready && it->second.used + 2 < m_frame && (oldest == m_tiles.end() || it->second.used < oldest->second.used)) oldest = it;
			if (oldest == m_tiles.end()) return;
			m_bytes -= oldest->second.tile.bytes;
			m_tiles.erase(oldest);
		}
	}

	void Engine::ClearTiles()
	{
		++m_generation;
		m_loading = 0;
		m_bytes = 0;
		m_tiles.clear();
		m_dirty = m_namesStale = true;
	}

	// ---- touch ----

	void Engine::Pressed(PointerPoint const& p)
	{
		auto const now = Clock::now();
		Point const at{ p.Position().X * m_scaleX, p.Position().Y * m_scaleY };
		// A primary pointer is the first on the screen. A finger that is still known here was lost by the system, and would
		// turn every later touch into one of several fingers.
		if (p.Properties().IsPrimary() && !m_fingers.empty())
		{
			Log(L"touch: %zu fingers were never reported up", m_fingers.size());
			m_fingers.clear();
		}
		Log(L"touch: %zu down at %.0f %.0f, id %u", m_fingers.size() + 1, at.x, at.y, p.PointerId());
		m_input.SetPointerCapture();
		m_motion.on = false;
		m_speed = m_speedAt = {};
		m_fingers[p.PointerId()] = { at };
		m_gesture = m_fingers.size() == 1 ? Gesture::Pan : Gesture::None;
		m_wasTap = m_fingers.size() == 1;
		m_pressedAt = m_movedAt = now;
		m_pressedPoint = at;
		m_turning = false;
		m_turned = m_spread = m_slid = 0;
		++m_presses;
		if (!m_wasTap) return;
		// A finger that stays, or the right button, marks the place under it.
		auto const hold = [this, at] {
			m_wasTap = false;
			Log(L"touch: held");
			if (touched) touched({ m_camera.ToWorld(at), 0, 0, 0, 0, {}, {} }, true);
		};
		if (p.Properties().IsRightButtonPressed()) { hold(); return; }
		Windows::System::Threading::ThreadPoolTimer::CreateTimer([self = shared_from_this(), press = m_presses, hold](auto&&) {
			self->Post([self = self.get(), press, hold] { if (self->m_presses == press && self->m_wasTap && self->m_fingers.size() == 1) hold(); });
		}, 500ms);
	}

	void Engine::Moved(PointerPoint const& p)
	{
		auto const it = m_fingers.find(p.PointerId());
		if (it == m_fingers.end()) return;
		auto const now = Clock::now();
		Point const at{ p.Position().X * m_scaleX, p.Position().Y * m_scaleY }, was = it->second.at;
		double const slack = 8 * m_camera.dpi;
		if (at.x == was.x && at.y == was.y) return;

		if (m_fingers.size() == 1)
		{
			if (m_wasTap && std::hypot(at.x - m_pressedPoint.x, at.y - m_pressedPoint.y) < slack) return; // not yet a movement
			m_wasTap = false;
			StopFollowing();
			it->second.at = at;
			m_camera.Hold(m_camera.ToWorld(was), at);
			double const dt = std::max(0.001, Seconds(now - m_movedAt)), k = std::min(1.0, dt / 0.04);
			m_speedAt = { (at.x - was.x) / dt * k + m_speedAt.x * (1 - k), (at.y - was.y) / dt * k + m_speedAt.y * (1 - k) };
			m_movedAt = now;
		}
		else if (m_fingers.size() == 2)
		{
			m_wasTap = false;
			if (m_marks.guided) StopFollowing(); // who zooms wants to look at something
			Point const other = (it == m_fingers.begin() ? std::next(it) : m_fingers.begin())->second.at;
			it->second.at = at;
			Point const from{ was.x - other.x, was.y - other.y }, to{ at.x - other.x, at.y - other.y };
			double const spread = std::log2(std::max(1.0, Length(to)) / std::max(1.0, Length(from)));
			double const turn = std::remainder(std::atan2(to.y, to.x) - std::atan2(from.y, from.x), 2 * Pi);
			m_spread += Length(to) - Length(from);
			m_turned += turn;
			m_slid += at.y - was.y;
			if (m_gesture == Gesture::None)
			{
				// Two fingers side by side that slide up or down together tilt the map; anything else zooms and turns it.
				bool const level = std::abs(to.y) < std::abs(to.x);
				if (std::abs(m_spread) > slack || std::abs(m_turned) > 0.12) m_gesture = Gesture::Pinch;
				else if (std::abs(m_slid) > slack * 2) m_gesture = level ? Gesture::Tilt : Gesture::Pinch;
				else return;
			}
			if (m_gesture == Gesture::Tilt) m_camera.pitch -= (at.y - was.y) / 2 / m_camera.dpi * 0.006;
			else
			{
				Point const before{ (was.x + other.x) / 2, (was.y + other.y) / 2 }, middle{ (at.x + other.x) / 2, (at.y + other.y) / 2 };
				Point const world = m_camera.ToWorld(before);
				m_camera.zoom += spread;
				m_turning = m_turning || std::abs(m_turned) > 0.15;
				if (m_turning) m_camera.bearing -= turn;
				m_camera.Clamp();
				m_camera.Hold(world, middle);
			}
			m_camera.Clamp();
		}
		else
		{
			it->second.at = at; // three or more do nothing, but the two that stay go on from where they are then
			if (now - m_movedAt > 100ms)
			{
				Log(L"touch: %zu fingers, id %u at %.0f %.0f", m_fingers.size(), p.PointerId(), at.x, at.y);
				m_movedAt = now;
			}
			return;
		}
		m_dirty = m_namesStale = true;
	}

	void Engine::Released(uint32_t id, wchar_t const* how)
	{
		auto const it = m_fingers.find(id);
		if (it == m_fingers.end()) return;
		Point const at = it->second.at;
		m_fingers.erase(it);
		auto const now = Clock::now();
		Log(L"touch: %ls, gesture %d, %zu left, id %u at %.0f %.0f", how, static_cast<int>(m_gesture), m_fingers.size(), id, at.x, at.y);
		m_dirty = true;
		if (!m_fingers.empty())
		{
			m_speedAt = {};
			m_movedAt = now;
			return;
		}
		Point const speed = std::exchange(m_speedAt, {});
		if (m_wasTap) // not held, which takes half a second
		{
			if (now - m_tappedAt < DoubleTap && std::hypot(at.x - m_tappedPoint.x, at.y - m_tappedPoint.y) < 40 * m_camera.dpi)
			{
				m_tappedAt = {};
				ZoomTo(m_camera.zoom + 1, m_camera.bearing, at);
			}
			else
			{
				m_tappedAt = now;
				m_tappedPoint = at;
				// Only when no second tap follows, which would mean zooming.
				Windows::System::Threading::ThreadPoolTimer::CreateTimer([self = shared_from_this(), press = m_presses, at](auto&&) {
					self->Post([self = self.get(), press, at] {
						if (self->m_presses != press || !self->touched) return;
						auto spot = self->SpotAt(at);
						bool const dot = std::any_of(self->m_dots.begin(), self->m_dots.end(), [&](Spot const& d) { return d.at.x == spot.at.x && d.at.y == spot.at.y; });
						bool const place = !spot.kind.empty() && spot.kind != "road"; // one beside a route is what was meant
						if (auto const other = dot || place ? std::nullopt : self->m_marks.OtherAt(self->m_camera.ToWorld(at), 14 * self->m_camera.dpi / self->m_camera.Scale()); other && self->routeTouched)
						{
							Log(L"touch: a tap on another route");
							self->routeTouched(*other);
							return;
						}
						Log(L"touch: a tap on %ls", spot.kind.empty() ? L"the bare map" : L"a place");
						self->touched(std::move(spot), false);
					});
				}, DoubleTap);
			}
		}
		else if (m_gesture == Gesture::Pan && now - m_movedAt < 60ms && Length(speed) > 80 * m_camera.dpi)
		{
			double const k = std::min(1.0, 4000 * m_camera.dpi / Length(speed));
			m_speed = { speed.x * k, speed.y * k };
			m_speedAt = at;
		}
		else if (m_turning && std::abs(m_camera.bearing) < 0.12) ZoomTo(m_camera.zoom, 0, { m_camera.width / 2, m_camera.height / 2 });
		m_gesture = Gesture::None;
	}

	void Engine::Wheel(PointerPoint const& p)
	{
		double const from = m_motion.on ? m_motion.zoom1 : m_camera.zoom;
		ZoomTo(from + p.Properties().MouseWheelDelta() / 240.0, m_camera.bearing, { p.Position().X * m_scaleX, p.Position().Y * m_scaleY });
	}

	void Engine::ZoomTo(double zoom, double bearing, Point screen)
	{
		if (m_marks.guided) StopFollowing();
		m_speed = {};
		m_motion = { .on = true, .length = 0.3, .zoom0 = m_camera.zoom, .zoom1 = std::clamp(zoom, Camera::MinZoom, Camera::MaxZoom), .bearing0 = m_camera.bearing, .bearing1 = bearing,
			.pitch0 = m_camera.pitch, .pitch1 = m_camera.pitch, .world = m_camera.ToWorld(screen), .screen = screen };
		m_dirty = true;
	}

	std::wstring Engine::Diagnostics() const
	{
		std::lock_guard const lock(m_sharedLock);
		auto const& s = m_shared;
		if (!s.error.empty()) return L"Stopped: " + s.error;
		wchar_t text[400];
		swprintf_s(text, L"%ls\n%.0f fps, %.1f ms work, worst %.1f ms\n%u draws, %zu tiles, %zu names\n%.1f MB shapes, %.0f MB app\nzoom %.2f, frame %llu",
			s.adapter.c_str(), s.fps, s.workMs, s.worstMs, s.drawCalls, s.tiles, s.names, s.bytes / 1048576.0,
			Windows::System::MemoryManager::AppMemoryUsage() / 1048576.0, s.camera.zoom, static_cast<unsigned long long>(s.frames));
		return text;
	}
}
