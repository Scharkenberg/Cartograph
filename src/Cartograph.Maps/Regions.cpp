#include "Regions.h"
#include "Log.h"
#include <algorithm>
#include <winrt/Windows.Data.Json.h>
#include <winrt/Windows.Networking.Connectivity.h>
#include <winrt/Windows.System.Threading.h>
#include <winrt/Windows.Web.Http.Filters.h>

using namespace winrt;

namespace carto
{
	namespace
	{
		constexpr wchar_t Published[] = L"https://github.com/Scharkenberg/Cartograph/releases/download/regions/";

		Guide::Read ReaderOf(std::wstring const& path)
		{
			auto const file = std::make_shared<file_handle>(CreateFile2(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, OPEN_EXISTING, nullptr));
			if (!*file) throw std::runtime_error("the file of places cannot be opened");
			return [file](uint64_t at, uint32_t size) {
				if (size > 32u << 20) throw std::runtime_error("damaged region data");
				std::vector<uint8_t> data(size);
				OVERLAPPED place{};
				place.Offset = DWORD(at);
				place.OffsetHigh = DWORD(at >> 32);
				DWORD done = 0;
				if (size && (!ReadFile(file->get(), data.data(), size, &done, &place) || done != size)) throw std::runtime_error("damaged region data");
				return data;
			};
		}

		std::shared_ptr<Guide> OpenGuide(std::wstring const& path) { return std::make_shared<Guide>(ReaderOf(path)); }

		void CopyText(std::string const& text, std::span<char> to)
		{
			size_t length = std::min(text.size(), to.size() - 1);
			while (length < text.size() && length && (text[length] & 0xC0) == 0x80) --length; // not through the middle of a letter
			std::copy_n(text.data(), length, to.data());
		}

		constexpr DWORD ShareAll = FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE;

		OVERLAPPED Place(uint64_t at)
		{
			OVERLAPPED place{};
			place.Offset = DWORD(at);
			place.OffsetHigh = DWORD(at >> 32);
			return place;
		}
	}

	Windows::Foundation::IAsyncOperation<Windows::Storage::Streams::IBuffer> GetPublished(hstring file)
	{
		Windows::Web::Http::Filters::HttpBaseProtocolFilter filter;
		filter.CacheControl().ReadBehavior(Windows::Web::Http::Filters::HttpCacheReadBehavior::MostRecent);
		filter.CacheControl().WriteBehavior(Windows::Web::Http::Filters::HttpCacheWriteBehavior::NoCache);
		co_return co_await Windows::Web::Http::HttpClient(filter).GetBufferAsync(Windows::Foundation::Uri(Published + file));
	}

	Cost CostNow()
	{
		using namespace Windows::Networking::Connectivity;
		try
		{
			auto const profile = NetworkInformation::GetInternetConnectionProfile();
			auto const cost = profile ? profile.GetConnectionCost().NetworkCostType() : NetworkCostType::Unknown;
			if (cost != NetworkCostType::Unrestricted) Log(L"regions: %ls", !profile ? L"Windows knows of no connection" : cost == NetworkCostType::Unknown ? L"the connection's cost is not known" : L"the connection is metered");
			return !profile ? Cost::None : cost == NetworkCostType::Unrestricted || cost == NetworkCostType::Unknown ? Cost::Free : Cost::Metered;
		}
		catch (hresult_error const&) { return Cost::None; }
	}

	bool Regions::Region::Read(uint64_t at, void* to, size_t size) const
	{
		auto place = Place(at);
		DWORD done = 0;
		return !size || (ReadFile(file.get(), to, DWORD(size), &done, &place) && done == size);
	}

	bool Regions::Region::Write(uint64_t at, void const* from, size_t size) const
	{
		auto place = Place(at);
		DWORD done = 0;
		return !size || (WriteFile(file.get(), from, DWORD(size), &done, &place) && done == size);
	}

	std::shared_ptr<Regions::Region> Regions::Load(uint32_t id, bool& useless) const
	try
	{
		auto region = std::make_shared<Region>();
		auto& r = *region;
		r.file.attach(CreateFile2(Path(id).c_str(), GENERIC_READ | GENERIC_WRITE, ShareAll, OPEN_EXISTING, nullptr));
		LARGE_INTEGER size{};
		if (!r.file || !GetFileSizeEx(r.file.get(), &size)) return nullptr;
		if (size.QuadPart < int64_t(sizeof r.head)) { useless = true; return nullptr; }
		if (!r.Read(0, &r.head, sizeof r.head)) return nullptr;
		if (r.head.mark != RegionHead::Mark)
		{
			useless = ((r.head.mark ^ RegionHead::Mark) & 0xFFFFFF) != 0; // another version's is good for that version
			return nullptr;
		}
		if (r.head.maxZoom > 16) { useless = true; return nullptr; }
		r.head.name[sizeof r.head.name - 1] = r.head.source[sizeof r.head.source - 1] = 0;
		r.plan = RegionPlan(r.head.area, int(r.head.maxZoom));
		r.tiles.resize(r.plan.count);
		if (size.QuadPart < int64_t(sizeof r.head + r.tiles.size() * sizeof(Stored))) { useless = true; return nullptr; }
		if (!r.Read(sizeof r.head, r.tiles.data(), r.tiles.size() * sizeof(Stored))) return nullptr;
		r.end = sizeof r.head + r.tiles.size() * sizeof(Stored);
		r.wanted = r.plan.count;
		for (auto& t : r.tiles)
		{
			if (t.value == Stored::Outside) --r.wanted;
			if (!t.IsHere()) continue;
			if (t.At() + t.Size() > uint64_t(size.QuadPart)) { t = {}; continue; } // the phone went off in between
			r.end = std::max(r.end, t.At() + t.Size());
			++r.ready;
		}
		WIN32_FILE_ATTRIBUTE_DATA about;
		r.hasGuide = GetFileAttributesExW(GuidePath(id).c_str(), GetFileExInfoStandard, &about);
		r.state = r.ready == r.wanted ? RegionState::Ready : RegionState::Paused;
		return region;
	}
	catch (std::exception const&) { return nullptr; }

	void Regions::Open()
	{
		std::lock_guard const lock(m_lock);
		if (m_open) return;
		m_open = true;
		CreateDirectoryW(m_folder.c_str(), nullptr);
		std::vector<std::wstring> others;
		WIN32_FIND_DATAW found;
		HANDLE const search = FindFirstFileExW((m_folder + L"\\*").c_str(), FindExInfoBasic, &found, FindExSearchNameMatch, nullptr, 0);
		if (search != INVALID_HANDLE_VALUE)
		{
			do
			{
				std::wstring const name = found.cFileName;
				auto const id = uint32_t(wcstoul(name.c_str(), nullptr, 10));
				if (!id || name != std::to_wstring(id) + L".region") { others.push_back(name); continue; }
				m_lastId = std::max(m_lastId, id);
				bool useless = false;
				auto region = Load(id, useless);
				Log(L"region %u: %ls, %u of %u tiles, %llu KB", id, region ? L"here" : useless ? L"damaged, deleted" : L"cannot be read", region ? region->ready : 0, region ? region->wanted : 0, static_cast<unsigned long long>(region ? region->end >> 10 : 0));
				if (region) m_regions[id] = std::move(region);
				else if (useless) DeleteFileW(Path(id).c_str());
			} while (FindNextFileW(search, &found));
			FindClose(search);
		}
		// What an interrupted download or removal left behind: a file of places that never got its name, and places without their map.
		for (auto const& name : others)
		{
			auto const id = uint32_t(wcstoul(name.c_str(), nullptr, 10));
			WIN32_FILE_ATTRIBUTE_DATA about;
			bool const lost = id && name == std::to_wstring(id) + L".guide" && !GetFileAttributesExW(Path(id).c_str(), GetFileExInfoStandard, &about) && GetLastError() == ERROR_FILE_NOT_FOUND;
			if ((lost || name.ends_with(L".new")) && DeleteFileW((m_folder + L"\\" + name).c_str())) Log(L"regions: %ls was left over, deleted", name.c_str());
		}
		if (m_regions.empty()) return;
		Continue();
		Tell(true);
	}

	void Regions::Close()
	{
		std::lock_guard const lock(m_lock);
		m_closed = true;
		++m_run;
		m_source = nullptr;
	}

	void Regions::Continue()
	{
		auto const cost = CostNow();
		for (auto const& [id, r] : m_regions)
		{
			if (cost == Cost::Free)
			{
				r->paid = false;
				if (r->state == RegionState::Paused && !r->head.paused) r->state = RegionState::Loading;
			}
			else if (cost == Cost::Metered && r->state == RegionState::Loading && !r->paid) Stop(*r, RegionState::Paused, L"the connection is metered now");
		}
		Pump();
	}

	void Regions::Wake()
	{
		std::lock_guard const lock(m_lock);
		m_waiting = false;
		Continue();
	}

	void Regions::SetKey(hstring key, bool allowsOffline)
	{
		std::lock_guard const lock(m_lock);
		if (key == m_key && allowsOffline == m_keyAllows) return;
		m_key = std::move(key);
		m_keyAllows = allowsOffline;
		for (auto const& [id, r] : m_regions) if (r->state == RegionState::Failed && r->head.fromCarto && CanUseCarto()) r->state = RegionState::Paused; // the old key was refused
		if (auto const it = m_regions.find(m_active); it != m_regions.end() && it->second->head.fromCarto) m_active = 0; // again, with this key
		if (m_open) Continue();
	}

	Windows::Foundation::IAsyncAction Regions::Add(std::string name, Area area)
	{
		auto const self = shared_from_this();
		co_await resume_background();
		Open();
		bool carto;
		hstring key;
		{
			std::lock_guard const lock(m_lock);
			carto = CanUseCarto();
			if (carto) key = m_key;
		}
		auto const source = std::make_shared<Source>(key, true);
		co_await source->Learn();

		auto region = std::make_shared<Region>();
		auto& r = *region;
		r.plan = RegionPlan(area, source->MaxZoom());
		if (r.plan.count > (carto ? CartoTiles : FreeTiles)) throw hresult_invalid_argument(L"The area is too large for one download.");
		r.head.maxZoom = uint32_t(source->MaxZoom());
		r.tiles.resize(r.plan.count);

		std::lock_guard const lock(m_lock);
		Create(std::move(region), name, area, carto);
		Pump();
		Tell(true);
	}

	// Writes the file with the plan and the tiles that are set already.
	uint32_t Regions::Create(std::shared_ptr<Region> region, std::string const& name, Area const& area, bool carto)
	{
		auto& r = *region;
		r.paid = CostNow() == Cost::Metered;
		r.head.fromCarto = carto;
		r.head.area = area;
		CopyText(name, r.head.name);
		r.wanted = uint32_t(std::count_if(r.tiles.begin(), r.tiles.end(), [](Stored t) { return !t.value; }));
		r.end = sizeof r.head + r.tiles.size() * sizeof(Stored);
		uint32_t const id = ++m_lastId;
		r.file.attach(CreateFile2(Path(id).c_str(), GENERIC_READ | GENERIC_WRITE, ShareAll, CREATE_ALWAYS, nullptr));
		if (!r.file || !r.Write(0, &r.head, sizeof r.head) || !r.Write(sizeof r.head, r.tiles.data(), r.tiles.size() * sizeof(Stored)))
		{
			auto const error = HRESULT_FROM_WIN32(GetLastError()); // the storage is full, most likely
			r.file.close();
			DeleteFileW(Path(id).c_str());
			throw_hresult(error);
		}
		Log(L"region %u: new, %u tiles to zoom %u from %ls", id, r.wanted, r.head.maxZoom, carto ? L"CARTO" : L"OpenFreeMap");
		m_regions[id] = std::move(region);
		return id;
	}

	Windows::Foundation::IAsyncAction Regions::Offers(std::shared_ptr<std::vector<Offer>> offers)
	{
		auto const self = shared_from_this();
		co_await resume_background();
		Open();
		auto const data = co_await GetPublished(L"regions.json");
		auto const list = Windows::Data::Json::JsonArray::Parse(to_hstring(std::string_view(reinterpret_cast<char const*>(data.data()), data.Length())));
		for (auto const& value : list)
		{
			auto const o = value.GetObject();
			// Not straight to 64 bits: the 32-bit library has no function for that.
			Offer offer{ o.GetNamedString(L"id"), o.GetNamedString(L"name"), o.GetNamedString(L"group"), uint32_t(o.GetNamedNumber(L"day")), uint32_t(o.GetNamedNumber(L"bytes")) };
			std::shared_ptr<Guide> guide;
			WIN32_FILE_ATTRIBUTE_DATA file{};
			{
				std::lock_guard const lock(m_lock);
				for (auto const& [id, r] : m_regions)
					if (r->head.source == to_string(offer.id))
					{
						offer.installed = true;
						Guides();
						guide = r->guide;
						GetFileAttributesExW(GuidePath(id).c_str(), GetFileExInfoStandard, &file);
					}
			}
			offer.newer = offer.installed && (!guide || guide->Day() < offer.day || (guide->Day() == offer.day && file.nFileSizeLow != DWORD(offer.bytes))); // the same data, in a better file
			offers->push_back(std::move(offer));
		}
	}

	Windows::Foundation::IAsyncAction Regions::Install(hstring id)
	{
		auto const self = shared_from_this();
		co_await resume_background();
		Open();
		auto const source = to_string(id);
		auto const data = co_await GetPublished(id + L".guide");
		std::wstring const fresh{ m_folder + L"\\" + id + L".new" };
		struct Leftover { std::wstring path; ~Leftover() { if (!path.empty()) DeleteFileW(path.c_str()); } } leftover; // when it fails
		{
			file_handle const file{ CreateFile2(fresh.c_str(), GENERIC_WRITE, 0, CREATE_ALWAYS, nullptr) };
			DWORD done = 0;
			if (!file) throw_last_error();
			leftover.path = fresh;
			if (!WriteFile(file.get(), data.data(), data.Length(), &done, nullptr) || done != data.Length()) throw_last_error();
		}
		auto guide = OpenGuide(fresh); // throws when it is damaged
		auto const take = [&](uint32_t to, Region& r) { // with the lock held
			guide = nullptr;
			r.guide = nullptr;
			auto const path = GuidePath(to), old = path + L".new"; // which Open deletes if that doesn't happen here
			if (!MoveFileExW(fresh.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING))
			{
				// A search still reads the old one. It can be renamed, but not replaced.
				if (!MoveFileExW(path.c_str(), old.c_str(), MOVEFILE_REPLACE_EXISTING)) throw_last_error();
				if (!MoveFileExW(fresh.c_str(), path.c_str(), 0))
				{
					auto const error = HRESULT_FROM_WIN32(GetLastError());
					MoveFileExW(old.c_str(), path.c_str(), 0);
					throw_hresult(error);
				}
				DeleteFileW(old.c_str());
			}
			r.hasGuide = true;
			++m_guideChanges;
			Log(L"region %u: places are here, %u KB", to, data.Length() >> 10);
		};
		bool carto;
		hstring key;
		{
			std::lock_guard const lock(m_lock);
			for (auto const& [number, r] : m_regions)
				if (r->head.source == source) { take(number, *r); Tell(true); co_return; }
			carto = CanUseCarto();
			if (carto) key = m_key;
		}
		auto const server = std::make_shared<Source>(key, true);
		co_await server->Learn();

		auto const name = guide->Name();
		auto const area = AreaOf(guide->Shape());
		auto region = std::make_shared<Region>();
		auto& r = *region;
		// OpenFreeMap's limit leaves out the last zooms of a large region; they come from the network when they are looked at.
		for (int zoom = server->MaxZoom();; --zoom)
		{
			r.plan = RegionPlan(area, zoom);
			auto const touched = r.plan.Touching(guide->Shape());
			if (std::count(touched.begin(), touched.end(), true) > std::ptrdiff_t(carto ? CartoTiles : FreeTiles)) continue;
			r.head.maxZoom = uint32_t(zoom);
			r.tiles.resize(r.plan.count);
			for (uint32_t i = 0; i < r.plan.count; ++i) if (!touched[i]) r.tiles[i].value = Stored::Outside;
			break;
		}
		CopyText(source, r.head.source);

		std::lock_guard const lock(m_lock);
		for (auto const& [number, old] : m_regions)
			if (old->head.source == source) { take(number, *old); Tell(true); co_return; } // asked for twice at the same time
		take(Create(region, name, area, carto), r);
		Pump();
		Tell(true);
	}

	std::vector<std::shared_ptr<Guide>> Regions::Guides()
	{
		std::vector<std::shared_ptr<Guide>> guides;
		for (auto const& [id, r] : m_regions)
		{
			if (r->hasGuide && !r->guide)
			{
				try { r->guide = OpenGuide(GuidePath(id)); }
				catch (std::exception const& e) { r->hasGuide = false; Log(L"region %u: %hs", id, e.what()); }
			}
			if (r->guide) guides.push_back(r->guide);
		}
		return guides;
	}

	std::vector<Found> Regions::Find(std::string const& query, Point center, size_t most)
	{
		uint32_t const mine = ++m_finds;
		std::lock_guard const one(m_finding);
		if (mine != m_finds) return {}; // the user has typed on
		std::vector<std::shared_ptr<Guide>> guides;
		{
			std::lock_guard const lock(m_lock);
			guides = Guides();
		}
		auto const start = std::chrono::steady_clock::now();
		std::vector<Found> all;
		// "bakery" finds what is one, too, and not only what is called so.
		std::string folded;
		Fold(query, folded);
		auto kinds = KindsNamed(folded);
		while (!folded.empty() && folded.back() == ' ') folded.pop_back();
		std::replace(folded.begin(), folded.end(), ' ', '_');
		if (auto const own = KnownCategory(folded); own && *own != Category::Other) kinds.push_back(folded);
		for (auto const& g : guides)
		{
			try
			{
				if (!kinds.empty()) for (auto& f : g->Near(center, 15'000, kinds, {}, most)) { f.score = std::log2(1 + f.score / 1000) - 4; all.push_back(std::move(f)); }
				for (auto& f : g->Find(query, center, most))
					if (std::none_of(all.begin(), all.end(), [&](Found const& o) { return o.at.x == f.at.x && o.at.y == f.at.y && o.name == f.name; })) all.push_back(std::move(f));
			}
			catch (std::exception const& e) { Log(L"search: %hs", e.what()); }
		}
		if (!guides.empty()) Log(L"search: %zu found in %zu regions, %lld ms", all.size(), guides.size(), static_cast<long long>(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start).count()));
		return all;
	}

	std::vector<Found> Regions::Near(Wanted category, Point center, double meters, size_t most)
	{
		std::vector<std::shared_ptr<Guide>> guides;
		{
			std::lock_guard const lock(m_lock);
			guides = Guides();
		}
		std::vector<Found> all;
		for (auto const& g : guides)
		{
			try { for (auto& f : g->Near(center, meters, {}, category, most)) all.push_back(std::move(f)); }
			catch (std::exception const& e) { Log(L"nearby: %hs", e.what()); }
		}
		return all;
	}

	std::optional<Details> Regions::Lookup(Point at, std::string const& name, std::string const& kind)
	{
		std::vector<std::shared_ptr<Guide>> guides;
		{
			std::lock_guard const lock(m_lock);
			guides = Guides();
		}
		for (auto const& g : guides)
		{
			try { if (auto found = g->Lookup(at, name, kind)) return found; }
			catch (std::exception const& e) { Log(L"place: %hs", e.what()); }
		}
		return {};
	}

	std::vector<std::pair<std::string, Point>> Regions::NumbersOf(Point at, std::string const& street, std::string const& town)
	{
		std::vector<std::shared_ptr<Guide>> guides;
		{
			std::lock_guard const lock(m_lock);
			guides = Guides();
		}
		std::vector<std::pair<std::string, Point>> all;
		for (auto const& g : guides)
		{
			try { for (auto& n : g->NumbersOf(at, street, town)) all.push_back(std::move(n)); }
			catch (std::exception const& e) { Log(L"house numbers: %hs", e.what()); }
		}
		return all;
	}

	std::optional<Guide::Close> Regions::Closest(Point at)
	{
		std::vector<std::shared_ptr<Guide>> guides;
		{
			std::lock_guard const lock(m_lock);
			guides = Guides();
		}
		std::optional<Guide::Close> best;
		for (auto const& g : guides)
		{
			try { if (auto c = g->Closest(at); c && (!best || (c->address != best->address ? c->address : c->meters < best->meters))) best = std::move(c); }
			catch (std::exception const& e) { Log(L"closest address: %hs", e.what()); }
		}
		return best;
	}

	std::vector<std::shared_ptr<Roads>> Regions::OpenRoads()
	{
		std::vector<std::wstring> paths;
		{
			std::lock_guard const lock(m_lock);
			for (auto const& [id, r] : m_regions) if (r->hasGuide) paths.push_back(GuidePath(id));
		}
		std::vector<std::shared_ptr<Roads>> roads;
		for (auto const& path : paths) if (auto r = Roads::Open(ReaderOf(path))) roads.push_back(std::move(r));
		return roads;
	}

	std::shared_ptr<TileMesh const> Regions::Places(TileId tile, Wanted only)
	{
		std::vector<std::shared_ptr<Guide>> guides;
		{
			std::lock_guard const lock(m_lock);
			guides = Guides();
		}
		if (guides.empty()) return std::make_shared<TileMesh>();
		auto const start = std::chrono::steady_clock::now();
		auto all = std::make_shared<TileMesh>();
		for (auto const& g : guides)
		{
			try { g->AddPlaces(tile, *all, only); }
			catch (std::exception const& e) { Log(L"places: %hs", e.what()); }
		}
		Log(L"places: %zu read for tile %d/%d/%d, %lld ms", all->pois.size(), tile.z, tile.x, tile.y, static_cast<long long>(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start).count()));
		return all;
	}

	std::vector<std::pair<std::string, Point>> Regions::Numbers(Point from, Point to)
	{
		std::vector<std::shared_ptr<Guide>> guides;
		{
			std::lock_guard const lock(m_lock);
			guides = Guides();
		}
		if (guides.empty()) return {};
		auto const start = std::chrono::steady_clock::now();
		std::vector<std::pair<std::string, Point>> all;
		for (auto const& g : guides)
		{
			try { for (auto& n : g->Numbers(from, to)) all.push_back(std::move(n)); }
			catch (std::exception const& e) { Log(L"house numbers: %hs", e.what()); }
		}
		Log(L"house numbers: %zu read, %lld ms", all.size(), static_cast<long long>(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start).count()));
		return all;
	}

	std::vector<Detour> Regions::Along(Route const& route, Wanted wanted, std::string const& query, double most)
	{
		uint32_t const now = ++m_alongs;
		std::vector<std::shared_ptr<Guide>> guides;
		{
			std::lock_guard const lock(m_lock);
			guides = Guides();
		}
		auto const start = std::chrono::steady_clock::now();
		std::vector<Detour> found;
		try { found = FindAlong(OpenRoads(), guides, route.through, route.by, wanted, query, most, [&] { return now != m_alongs; }, route.avoid); }
		catch (std::exception const& e) { Log(L"along the route: %hs", e.what()); }
		Log(L"along the route: %ls%zu found within %.1f km, %lld ms", now != m_alongs ? L"given up, " : L"", found.size(), most / 1000,
			static_cast<long long>(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start).count()));
		return found;
	}

	std::optional<Route> Regions::Way(std::vector<Point> const& through, Travel by, double heading, Avoid avoid)
	{
		uint32_t const now = ++m_ways;
		auto const start = std::chrono::steady_clock::now();
		std::optional<Route> route;
		size_t count = 0;
		try
		{
			auto const roads = OpenRoads();
			count = roads.size();
			if (count) route = FindRoute(roads, through, by, [&] { return now != m_ways; }, heading, avoid);
		}
		catch (std::exception const& e) { Log(L"route: %hs", e.what()); }
		Log(L"route: %ls in %zu regions, %.0f km, %lld ms", route ? L"found" : now != m_ways ? L"given up" : L"none", count, route ? route->meters / 1000 : 0,
			static_cast<long long>(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start).count()));
		return route;
	}

	std::vector<Route> Regions::OtherWays(Route const& route)
	{
		uint32_t const now = m_ways;
		auto const start = std::chrono::steady_clock::now();
		std::vector<Route> found;
		try { found = FindAlternatives(OpenRoads(), route, [&] { return now != m_ways; }); }
		catch (std::exception const& e) { Log(L"route: %hs", e.what()); }
		if (now != m_ways) found.clear();
		Log(L"route: %zu others, %lld ms", found.size(), static_cast<long long>(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start).count()));
		return found;
	}

	void Regions::Pause(uint32_t id)
	{
		std::lock_guard const lock(m_lock);
		auto const it = m_regions.find(id);
		if (it == m_regions.end() || it->second->state == RegionState::Ready) return;
		auto& r = *it->second;
		r.head.paused = 1;
		r.Write(0, &r.head, sizeof r.head);
		Stop(r, RegionState::Paused, L"paused");
		Pump();
	}

	void Regions::Resume(uint32_t id)
	{
		std::lock_guard const lock(m_lock);
		auto const it = m_regions.find(id);
		if (it == m_regions.end() || it->second->state == RegionState::Ready || it->second->state == RegionState::Loading) return;
		auto& r = *it->second;
		r.head.paused = 0;
		r.Write(0, &r.head, sizeof r.head);
		r.state = RegionState::Loading;
		r.paid = CostNow() == Cost::Metered;
		Pump();
		Tell(true);
	}

	void Regions::Remove(uint32_t id)
	{
		std::lock_guard const lock(m_lock);
		if (!m_regions.erase(id)) return;
		DeleteFileW(Path(id).c_str()); // goes when the last reader has closed it
		DeleteFileW(GuidePath(id).c_str());
		Log(L"region %u: removed", id);
		Pump();
		Tell(true);
	}

	std::vector<RegionInfo> Regions::List() const
	{
		std::lock_guard const lock(m_lock);
		std::vector<RegionInfo> list;
		for (auto const& [id, r] : m_regions)
		{
			WIN32_FILE_ATTRIBUTE_DATA guide{};
			if (r->hasGuide) GetFileAttributesExW(GuidePath(id).c_str(), GetFileExInfoStandard, &guide);
			list.push_back({ id, r->wanted, r->ready, r->end + guide.nFileSizeLow, r->state, r->head.fromCarto != 0, r->head.area, r->head.name, r->hasGuide, guide.nFileSizeLow, r->head.source });
		}
		return list;
	}

	int Regions::Depth(TileId t) const
	{
		std::lock_guard const lock(m_lock);
		int depth = 0;
		for (auto const& [id, r] : m_regions)
			if (auto const i = r->plan.Find(t); i && r->tiles[*i].IsHere() && !(m_hidesCarto && r->head.fromCarto)) depth = std::max(depth, int(r->head.maxZoom));
		return depth;
	}

	std::optional<std::vector<uint8_t>> Regions::Read(TileId t, bool& fromCarto) const
	{
		std::shared_ptr<Region> from;
		Stored stored;
		{
			std::lock_guard const lock(m_lock);
			for (auto const& [id, r] : m_regions)
				if (auto const i = r->plan.Find(t); i && r->tiles[*i].IsHere() && !(m_hidesCarto && r->head.fromCarto) && (!from || r->head.maxZoom > from->head.maxZoom)) { from = r; stored = r->tiles[*i]; }
		}
		if (!from) return {};
		fromCarto = from->head.fromCarto != 0;
		std::vector<uint8_t> data(stored.Size());
		try
		{
			if (from->Read(stored.At(), data.data(), data.size())) return Unzip(data);
		}
		catch (std::exception const& e) { Log(L"tile %d/%d/%d: stored, but %hs", t.z, t.x, t.y, e.what()); }
		return {};
	}

	// ---- loading ----

	void Regions::Pump()
	{
		if (m_closed) return;
		auto const active = std::find_if(m_regions.begin(), m_regions.end(), [this](auto const& e) {
			if (e.second->state == RegionState::Loading && e.second->head.fromCarto && !CanUseCarto()) e.second->state = RegionState::Paused; // until there is a key
			return e.second->state == RegionState::Loading;
		});
		if (active == m_regions.end())
		{
			m_active = 0;
			++m_run;
			m_source = nullptr;
			return;
		}
		auto& r = *active->second;
		if (m_active != active->first)
		{
			m_active = active->first;
			++m_run;
			m_next = m_flying = m_errors = 0;
			m_waiting = false;
			m_again.clear();
			m_source = std::make_shared<Source>(r.head.fromCarto ? m_key : hstring(), true);
		}
		if (m_waiting) return;
		while (m_flying < (m_source->KnowsServer() ? 4u : 1u))
		{
			uint32_t index;
			if (!m_again.empty())
			{
				index = m_again.back();
				m_again.pop_back();
			}
			else
			{
				while (m_next < r.plan.count && r.tiles[m_next].value) ++m_next;
				if (m_next == r.plan.count) break;
				index = m_next++;
			}
			++m_flying;
			Source::Fetch(m_source, r.plan.At(index), [self = shared_from_this(), run = m_run, index](Source::Result result, std::span<uint8_t const> data) {
				std::lock_guard const lock(self->m_lock);
				self->Arrived(run, index, result, data);
			});
		}
		if (!m_flying)
		{
			Stop(r, RegionState::Ready, L"complete");
			Pump(); // the next one
		}
	}

	void Regions::Arrived(uint32_t run, uint32_t index, Source::Result result, std::span<uint8_t const> data)
	{
		if (run != m_run || m_closed) return;
		auto& r = *m_regions.at(m_active);
		--m_flying;
		if (result == Source::Result::Changed) Stop(r, RegionState::Failed, L"CARTO refuses the key");
		else if (result == Source::Result::Retry)
		{
			m_again.push_back(index);
			if (m_waiting) return;
			if (++m_errors > 12) Stop(r, RegionState::Paused, L"the server cannot be reached");
			else
			{
				m_waiting = true;
				Windows::System::Threading::ThreadPoolTimer::CreateTimer([self = shared_from_this(), run](auto&&) {
					std::lock_guard const lock(self->m_lock);
					if (run != self->m_run) return;
					self->m_waiting = false;
					self->Pump();
				}, std::chrono::seconds(std::min(60u, 1u << m_errors)));
				return;
			}
		}
		else
		{
			// First the tile, then its number: what is cut off in between is loaded again.
			auto const stored = Stored::Make(r.end, data.size());
			if (data.size() > 0xFFFFFF || !r.Write(r.end, data.data(), data.size()) || !r.Write(sizeof r.head + index * sizeof(Stored), &stored, sizeof stored)) Stop(r, RegionState::Failed, L"it cannot be written");
			else
			{
				r.tiles[index] = stored;
				r.end += data.size();
				++r.ready;
				m_errors = 0;
				if (r.ready % 1000 == 0) Log(L"region %u: %u of %u tiles, %llu KB", m_active, r.ready, r.wanted, static_cast<unsigned long long>(r.end >> 10));
				if (!r.head.fromCarto && r.end > FreeBytes && r.ready < r.wanted) Stop(r, RegionState::Failed, L"more than OpenFreeMap allows in one download");
			}
		}
		Pump();
		Tell(false);
	}

	void Regions::Stop(Region& region, RegionState state, wchar_t const* why)
	{
		region.state = state;
		for (auto const& [id, r] : m_regions)
			if (r.get() == &region) Log(L"region %u: %ls, %u of %u tiles, %llu KB", id, why, r->ready, r->wanted, static_cast<unsigned long long>(r->end >> 10));
		Tell(true);
	}

	void Regions::Tell(bool now)
	{
		auto const time = std::chrono::steady_clock::now();
		if (!changed || m_closed || (!now && time - m_told < std::chrono::milliseconds(500))) return;
		m_told = time;
		changed();
	}
}
