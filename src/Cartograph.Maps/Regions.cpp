#include "Regions.h"
#include "Log.h"
#include <algorithm>
#include <winrt/Windows.Networking.Connectivity.h>
#include <winrt/Windows.System.Threading.h>

using namespace winrt;

namespace carto
{
	namespace
	{
		constexpr DWORD ShareAll = FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE;

		OVERLAPPED Place(uint64_t at)
		{
			OVERLAPPED place{};
			place.Offset = DWORD(at);
			place.OffsetHigh = DWORD(at >> 32);
			return place;
		}

		bool IsFreeOfCharge()
		{
			using namespace Windows::Networking::Connectivity;
			try
			{
				auto const profile = NetworkInformation::GetInternetConnectionProfile();
				return profile && profile.GetConnectionCost().NetworkCostType() == NetworkCostType::Unrestricted;
			}
			catch (hresult_error const&) { return false; }
		}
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

	std::shared_ptr<Regions::Region> Regions::Load(std::wstring const& path) const
	try
	{
		auto region = std::make_shared<Region>();
		auto& r = *region;
		r.file.attach(CreateFile2(path.c_str(), GENERIC_READ | GENERIC_WRITE, ShareAll, OPEN_EXISTING, nullptr));
		LARGE_INTEGER size{};
		if (!r.file || !GetFileSizeEx(r.file.get(), &size) || !r.Read(0, &r.head, sizeof r.head) || r.head.mark != RegionHead::Mark || r.head.maxZoom > 16) return nullptr;
		r.head.name[sizeof r.head.name - 1] = 0;
		r.plan = RegionPlan(r.head.area, int(r.head.maxZoom));
		r.tiles.resize(r.plan.count);
		if (!r.Read(sizeof r.head, r.tiles.data(), r.tiles.size() * sizeof(Stored))) return nullptr;
		r.end = sizeof r.head + r.tiles.size() * sizeof(Stored);
		for (auto& t : r.tiles)
		{
			if (!t.value) continue;
			if (t.At() + t.Size() > uint64_t(size.QuadPart)) { t = {}; continue; } // the phone went off in between
			r.end = std::max(r.end, t.At() + t.Size());
			++r.ready;
		}
		r.state = r.ready == r.plan.count ? RegionState::Ready : RegionState::Paused;
		return region;
	}
	catch (std::exception const&) { return nullptr; }

	void Regions::Open()
	{
		std::lock_guard const lock(m_lock);
		if (m_open) return;
		m_open = true;
		CreateDirectoryW(m_folder.c_str(), nullptr);
		WIN32_FIND_DATAW found;
		HANDLE const search = FindFirstFileExW((m_folder + L"\\*.region").c_str(), FindExInfoBasic, &found, FindExSearchNameMatch, nullptr, 0);
		if (search != INVALID_HANDLE_VALUE)
		{
			do
			{
				auto const id = uint32_t(wcstoul(found.cFileName, nullptr, 10));
				auto region = id ? Load(Path(id)) : nullptr;
				Log(L"region %u: %ls, %u of %u tiles, %llu KB", id, region ? L"here" : L"cannot be read", region ? region->ready : 0, region ? region->plan.count : 0, static_cast<unsigned long long>(region ? region->end >> 10 : 0));
				if (region) m_regions[id] = std::move(region);
			} while (FindNextFileW(search, &found));
			FindClose(search);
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
		if (IsFreeOfCharge())
			for (auto const& [id, r] : m_regions)
				if (r->state == RegionState::Paused && !r->head.paused) r->state = RegionState::Loading;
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
		r.head.maxZoom = uint32_t(source->MaxZoom());
		r.head.fromCarto = carto;
		r.head.area = area;
		size_t length = std::min(name.size(), sizeof r.head.name - 1);
		while (length < name.size() && length && (name[length] & 0xC0) == 0x80) --length; // not through the middle of a letter
		std::copy_n(name.data(), length, r.head.name);
		r.plan = RegionPlan(area, source->MaxZoom());
		if (r.plan.count > (carto ? CartoTiles : FreeTiles)) throw hresult_invalid_argument(L"The area is too large for one download.");
		r.tiles.resize(r.plan.count);
		r.end = sizeof r.head + r.tiles.size() * sizeof(Stored);

		std::lock_guard const lock(m_lock);
		uint32_t const id = m_regions.empty() ? 1 : m_regions.rbegin()->first + 1;
		r.file.attach(CreateFile2(Path(id).c_str(), GENERIC_READ | GENERIC_WRITE, ShareAll, CREATE_ALWAYS, nullptr));
		if (!r.file || !r.Write(0, &r.head, sizeof r.head) || !r.Write(sizeof r.head, r.tiles.data(), r.tiles.size() * sizeof(Stored))) throw_last_error();
		Log(L"region %u: new, %u tiles to zoom %u from %ls", id, r.plan.count, r.head.maxZoom, carto ? L"CARTO" : L"OpenFreeMap");
		m_regions[id] = region;
		Pump();
		Tell(true);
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
		Pump();
		Tell(true);
	}

	void Regions::Remove(uint32_t id)
	{
		std::lock_guard const lock(m_lock);
		if (!m_regions.erase(id)) return;
		DeleteFileW(Path(id).c_str()); // goes when the last reader has closed it
		Log(L"region %u: removed", id);
		Pump();
		Tell(true);
	}

	std::vector<RegionInfo> Regions::List() const
	{
		std::lock_guard const lock(m_lock);
		std::vector<RegionInfo> list;
		for (auto const& [id, r] : m_regions) list.push_back({ id, r->plan.count, r->ready, r->end, r->state, r->head.fromCarto != 0, r->head.area, r->head.name });
		return list;
	}

	int Regions::Depth(TileId t) const
	{
		std::lock_guard const lock(m_lock);
		int depth = 0;
		for (auto const& [id, r] : m_regions)
			if (auto const i = r->plan.Find(t); i && r->tiles[*i].value) depth = std::max(depth, int(r->head.maxZoom));
		return depth;
	}

	std::optional<std::vector<uint8_t>> Regions::Read(TileId t) const
	{
		std::shared_ptr<Region> from;
		Stored stored;
		{
			std::lock_guard const lock(m_lock);
			for (auto const& [id, r] : m_regions)
				if (auto const i = r->plan.Find(t); i && r->tiles[*i].value && (!from || r->head.maxZoom > from->head.maxZoom)) { from = r; stored = r->tiles[*i]; }
		}
		if (!from) return {};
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
				if (r.ready % 1000 == 0) Log(L"region %u: %u of %u tiles, %llu KB", m_active, r.ready, r.plan.count, static_cast<unsigned long long>(r.end >> 10));
				if (!r.head.fromCarto && r.end > FreeBytes && r.ready < r.plan.count) Stop(r, RegionState::Failed, L"more than OpenFreeMap allows in one download");
			}
		}
		Pump();
		Tell(false);
	}

	void Regions::Stop(Region& region, RegionState state, wchar_t const* why)
	{
		region.state = state;
		for (auto const& [id, r] : m_regions)
			if (r.get() == &region) Log(L"region %u: %ls, %u of %u tiles, %llu KB", id, why, r->ready, r->plan.count, static_cast<unsigned long long>(r->end >> 10));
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
