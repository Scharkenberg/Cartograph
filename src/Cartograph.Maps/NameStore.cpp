#include "NameStore.h"
#include "Log.h"
#include <chrono>
#include <cstdio>
#include <cstring>
#include <memory>

namespace carto
{
	namespace
	{
		struct Close { void operator()(FILE* f) const { fclose(f); } };
		using File = std::unique_ptr<FILE, Close>;

		File OpenFile(std::wstring const& path, wchar_t const* mode)
		{
			FILE* f = nullptr;
			return File(_wfopen_s(&f, path.c_str(), mode) ? nullptr : f);
		}

		uint32_t Today() { return uint32_t(std::chrono::duration_cast<std::chrono::hours>(std::chrono::system_clock::now().time_since_epoch()).count() / 24); }

		// Goes through whole blocks; stops at the first that is damaged or cut off.
		template <class F> void EachBlock(FILE* file, F const& use)
		{
			BlockHead head;
			std::vector<uint8_t> data;
			while (fread(&head, sizeof head, 1, file) == 1 && head.mark == BlockHead::Mark && head.size < (4 << 20))
			{
				data.resize(head.size);
				if (head.size && fread(data.data(), head.size, 1, file) != 1) return;
				if (!use(head, data)) return;
			}
		}
	}

	// Learns what the file holds. Old blocks go, and the oldest when there are too many.
	void NameStore::Open()
	{
		if (m_open) return;
		m_open = true;
		uint32_t const today = Today();
		size_t total = 0, valid = 0;
		if (File const file = OpenFile(m_path, L"rb"))
		{
			EachBlock(file.get(), [&](BlockHead const& head, std::vector<uint8_t> const& data) {
				size_t const size = sizeof head + data.size();
				total += size;
				if (today - head.day < Days) { valid += size; m_known[head.Tile().Key()] = head.day; }
				return true;
			});
			fseek(file.get(), 0, SEEK_END);
			if (size_t(ftell(file.get())) == total && valid == total && total <= Limit) { m_size = total; return; }
		}
		else return;

		size_t skip = valid > Limit ? valid - Kept : 0;
		m_known.clear();
		std::vector<uint8_t> kept;
		if (File const file = OpenFile(m_path, L"rb")) EachBlock(file.get(), [&](BlockHead const& head, std::vector<uint8_t> const& data) {
			size_t const size = sizeof head + data.size();
			if (today - head.day >= Days) return true;
			if (skip) { skip -= std::min(skip, size); return true; }
			auto const* const bytes = reinterpret_cast<uint8_t const*>(&head);
			kept.insert(kept.end(), bytes, bytes + sizeof head);
			kept.insert(kept.end(), data.begin(), data.end());
			m_known[head.Tile().Key()] = head.day;
			return true;
		});
		if (File const file = OpenFile(m_path, L"wb"); file && !kept.empty()) fwrite(kept.data(), kept.size(), 1, file.get());
		m_size = kept.size();
		Log(L"search: names tidied, %zu KB kept of %zu", m_size >> 10, total >> 10);
	}

	void NameStore::Add(TileId id, TileMesh const& mesh)
	{
		std::lock_guard const lock(m_lock);
		Open();
		if (!m_known.try_emplace(id.Key(), Today()).second) return;
		auto const block = MakeBlock(id, Today(), mesh);
		m_new.insert(m_new.end(), block.begin(), block.end());
		if (m_new.size() > Batch) Write();
	}

	void NameStore::Flush()
	{
		++m_search; // ends one that runs: the app is about to be frozen
		std::lock_guard const lock(m_lock);
		Write();
	}

	void NameStore::Write()
	{
		if (m_new.empty()) return;
		if (File const file = OpenFile(m_path, L"ab"); !file || fwrite(m_new.data(), m_new.size(), 1, file.get()) != 1) Log(L"search: the names could not be written");
		else m_size += m_new.size();
		m_new.clear();
		if (m_size > Limit) { m_open = false; m_known.clear(); Open(); }
	}

	std::vector<Found> NameStore::Find(std::string const& query, Point center, size_t most) { return Find(Finder(query, center), most); }
	std::vector<Found> NameStore::Near(Wanted category, Point center, double meters, size_t most) { return Find(Finder(category, center, meters), most); }

	std::vector<Found> NameStore::Find(Finder finder, size_t most)
	{
		uint32_t const mine = ++m_search;
		if (finder.Empty()) return {};
		auto const start = std::chrono::steady_clock::now();
		std::lock_guard const lock(m_lock);
		if (mine != m_search) return {};
		Open();
		if (File const file = OpenFile(m_path, L"rb")) EachBlock(file.get(), [&](BlockHead const& head, std::vector<uint8_t> const& data) {
			finder.Scan(head.Tile(), data);
			return mine == m_search;
		});
		if (mine != m_search) return {};
		for (size_t at = 0; at < m_new.size();)
		{
			BlockHead head;
			std::memcpy(&head, &m_new[at], sizeof head);
			finder.Scan(head.Tile(), std::span(m_new).subspan(at + sizeof head, head.size));
			at += sizeof head + head.size;
		}
		auto found = finder.Take(most);
		Log(L"search: %zu found in %zu KB of names, %lld ms", found.size(), (m_size + m_new.size()) >> 10,
			static_cast<long long>(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start).count()));
		return found;
	}
}
