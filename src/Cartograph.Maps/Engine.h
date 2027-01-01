// The map's own thread: takes the touches, moves the view, asks for tiles and draws. It sleeps while nothing changes.
#pragma once
#include "Glyphs.h"
#include "NameStore.h"
#include "Regions.h"
#include "Renderer.h"
#include "Source.h"
#include "core/Places.h"
#include <chrono>
#include <deque>
#include <mutex>
#include <optional>
#include <winrt/Windows.UI.Core.h>
#include <winrt/Windows.UI.Input.h>
#include <winrt/Windows.UI.Xaml.Controls.h>

namespace carto
{
	struct Settings { winrt::hstring key; bool dark = true; bool basic = false; Category highlight{}; };

	struct Engine : std::enable_shared_from_this<Engine>
	{
		using Panel = winrt::Windows::UI::Xaml::Controls::SwapChainPanel;

		Engine(Panel panel, Settings settings, Camera camera, std::shared_ptr<Regions> regions) : m_panel(std::move(panel)), m_settings(std::move(settings)), m_camera(camera), m_regions(std::move(regions)), m_shared{ camera } {}

		void Start(); // these four from the UI thread
		void Stop() { Post([this] { m_stop = true; }); }
		void Resize(double width, double height, float scaleX, float scaleY);
		std::function<void(bool carto)> sourceChanged; // called on the map's thread
		std::function<void()> viewChanged;            // the same
		std::function<void(Spot spot, bool held)> touched; // the same; a spot without name and kind is a bare place

		// What the user marks. Positions never go into the log.
		void SetHighlight(Category c) { Post([this, c] { m_settings.highlight = c; m_dirty = m_namesStale = true; }); }
		void SetPin(std::optional<Point> at);
		Address PinAddress() const { std::lock_guard const lock(m_sharedLock); return m_shared.address; }
		void SetLine(std::vector<Point> line) { Post([this, line = std::move(line)]() mutable { m_marks.line = std::move(line); m_dirty = true; }); }
		void SetRoute(std::vector<Point> route, std::vector<Point> stops) { Post([this, route = std::move(route), stops = std::move(stops)]() mutable { m_marks.route = std::move(route); m_marks.stops = std::move(stops); m_dirty = true; }); }
		void SetDots(std::vector<Spot> dots) { Post([this, dots = std::move(dots)]() mutable { m_dots = std::move(dots); m_marks.dots.clear(); for (auto const& d : m_dots) m_marks.dots.push_back(d.at); m_dirty = true; }); }
		void SetHere(std::optional<Point> at, double accuracy);
		void SetHeading(double radians);
		void Follow(bool follow);
		bool Follows() const { std::lock_guard const lock(m_sharedLock); return m_shared.follows; }
		std::vector<Found> Search(std::string const& query); // from a background thread

		void SetKey(winrt::hstring key);
		void SetDark(bool dark) { Post([this, dark] { m_settings.dark = dark; m_dirty = true; }); }
		void SetView(Point center, double zoom, double bearing, double pitch);
		void MoveTo(Point center, double zoom, double bearing, double pitch); // smoothly
		void Retry(); // the network is back
		void Trim();

		Camera View() const { std::lock_guard const lock(m_sharedLock); return m_shared.camera; }
		std::pair<winrt::hstring, winrt::hstring> Place() const { std::lock_guard const lock(m_sharedLock); return { m_shared.place, m_shared.region }; }
		std::wstring Diagnostics() const;

	private:
		using Clock = std::chrono::steady_clock;
		using Core = winrt::Windows::UI::Core::CoreIndependentInputSource;

		struct Entry { GpuTile tile; bool ready{}, waiting{}; int attempts{}; uint64_t used{}; };
		struct Finger { Point at; };
		// Zooms around a point that stays in its place on the screen, or travels to another center.
		struct Motion { bool on{}, travels{}; double t{}, length{}, zoom0{}, zoom1{}, bearing0{}, bearing1{}, pitch0{}, pitch1{}; Point world, screen, from, to; };

		void Post(std::function<void()> work);
		void Run();
		void RunQueue();
		void MakeRenderer();
		void Frame(double seconds);
		void Advance(double seconds);
		void TellView(bool rests);
		void Travel(Point center, double zoom, double bearing, double pitch);
		void StopFollowing();
		Spot SpotAt(Point screen) const;
		bool Moving() const { return m_motion.on || std::hypot(m_speed.x, m_speed.y) > 0; }

		void AskForTiles(std::vector<TileId> const& wanted);
		void Load(TileId id);
		winrt::fire_and_forget LoadStored(TileId id, Source::Done done);
		void Arrived(uint32_t generation, TileId id, Source::Result result, std::optional<GpuTile> tile);
		void DropOldTiles();
		void ClearTiles();
		void PlaceNames(std::vector<NamedTile> tiles);

		void Pressed(winrt::Windows::UI::Input::PointerPoint const& p);
		void Moved(winrt::Windows::UI::Input::PointerPoint const& p);
		void Released(uint32_t id, wchar_t const* how);
		void Wheel(winrt::Windows::UI::Input::PointerPoint const& p);
		void ZoomTo(double zoom, double bearing, Point screen);

		Panel m_panel;
		Settings m_settings;
		Camera m_camera;
		std::shared_ptr<Regions> m_regions;
		std::unique_ptr<Renderer> m_renderer;
		std::shared_ptr<Source> m_source;
		Core m_input{ nullptr };
		bool m_stop{}, m_dirty{ true };
		uint32_t m_resizeWidth{}, m_resizeHeight{};
		float m_scaleX{ 1 }, m_scaleY{ 1 };

		std::mutex m_queueLock;
		std::deque<std::function<void()>> m_queue;
		winrt::Windows::UI::Core::CoreDispatcher m_wake{ nullptr };

		std::unordered_map<uint64_t, Entry> m_tiles;
		uint32_t m_generation{}, m_loading{};
		uint64_t m_frame{};
		size_t m_bytes{};

		std::shared_ptr<Glyphs> m_glyphs;
		std::shared_ptr<NameStore> m_store;
		std::vector<Spot> m_spots;
		std::vector<Spot> m_dots; // places that were found, with what a tap on them says
		Marks m_marks;
		std::vector<LabelVertex> m_markVertices;
		bool m_follows{};
		std::shared_ptr<Places> m_places = std::make_shared<Places>(); // for the thread that places names
		bool m_placing{}, m_namesStale{ true }, m_newAtlas{ true };
		Clock::time_point m_placedAt{};

		std::map<uint32_t, Finger> m_fingers;
		enum class Gesture { None, Pan, Pinch, Tilt } m_gesture{};
		bool m_turning{};
		double m_turned{}, m_spread{}, m_slid{};
		Point m_speed, m_speedAt;
		Clock::time_point m_movedAt{}, m_tappedAt{}, m_pressedAt{};
		Point m_pressedPoint, m_tappedPoint;
		bool m_wasTap{};
		uint32_t m_presses{}; // to know a late timer from the newest press
		Motion m_motion;
		Camera m_told;              // the view that the app knows
		bool m_untold{ true };      // it has not been told yet that the map rests
		Clock::time_point m_toldAt{};
		Clock::time_point m_powerChecked{};
		bool m_saving{};

		struct Shared { Camera camera; winrt::hstring place, region; Address address; std::wstring adapter; double workMs{}, worstMs{}, fps{}; uint32_t drawCalls{}; size_t tiles{}, bytes{}, names{}; uint64_t frames{}; std::wstring error; bool follows{}; };
		mutable std::mutex m_sharedLock;
		Shared m_shared;
		size_t m_nameCount{};
		double m_work{}, m_worst{}, m_busy{};
		int m_counted{};
	};
}
