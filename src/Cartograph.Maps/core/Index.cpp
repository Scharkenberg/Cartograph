#include "Index.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <unordered_set>

namespace carto
{
	namespace
	{
		struct Entry { int16_t x, y; uint8_t weight, nameSize, kindSize, unused; }; // then the name and the kind

		// How much more a town counts than a shop, in doublings of the distance.
		uint8_t Weight(Text kind)
		{
			switch (kind)
			{
			case Text::Country: case Text::State: return 8;
			case Text::City: return 7;
			case Text::Town: return 5;
			case Text::Village: case Text::Suburb: return 3;
			default: return 1;
			}
		}

		void Put(std::vector<uint8_t>& out, Entry const& e, std::string_view name, std::string_view kind)
		{
			size_t const at = out.size();
			out.resize(at + sizeof e + name.size() + kind.size());
			std::memcpy(&out[at], &e, sizeof e);
			std::memcpy(&out[at + sizeof e], name.data(), name.size());
			if (!kind.empty()) std::memcpy(&out[at + sizeof e + name.size()], kind.data(), kind.size());
		}
	}

	std::vector<uint8_t> MakeBlock(TileId id, uint32_t day, TileMesh const& mesh)
	{
		std::vector<uint8_t> out(sizeof(BlockHead));
		bool const near = id.z >= 14;
		std::unordered_set<std::string_view> roads;
		for (auto const& n : mesh.names)
		{
			if (n.line.empty() || n.text.size() > 200 || n.kind == Text::RoadNumber) continue;
			bool const road = n.kind == Text::Road || n.kind == Text::MajorRoad;
			if (road && (!near || !roads.insert(n.text).second)) continue;
			auto const& p = n.line[n.line.size() / 2];
			auto const unit = [](float v) { return int16_t(std::clamp(v, 0.f, float(TileExtent - 1))); };
			auto const kind = KindName(n.kind);
			Put(out, { unit(p.x), unit(p.y), Weight(n.kind), uint8_t(n.text.size()), uint8_t(kind.size()), 0 }, n.text, kind);
		}
		if (near) for (auto const& p : mesh.pois)
			if (p.nameSize) Put(out, { p.x, p.y, 0, p.nameSize, p.kindSize, 0 }, mesh.NameOf(p), mesh.KindOf(p));
		BlockHead const head{ BlockHead::Mark, uint32_t(out.size() - sizeof(BlockHead)), day, id.z, id.x, id.y };
		std::memcpy(out.data(), &head, sizeof head);
		return out;
	}

	void Fold(std::string_view text, std::string& out)
	{
		// The plain letter for each of U+00C0 to U+017F; a space stands for two letters, a dot for none.
		static constexpr char plain[] =
			"aaaaaa ceeeeiiiidnooooo.ouuuuy  aaaaaa ceeeeiiiidnooooo.ouuuuy y"
			"aaaaaaccccccccddddeeeeeeeeeegggggggghhhhiiiiiiiiii  jjkkkllllllllllnnnnnnnnnoooooo  rrrrrrssssssssttttttuuuuuuuuuuuuwwyyyzzzzzzs";
		static_assert(sizeof plain == 0xC0 + 1);
		out.clear();
		for (size_t i = 0; i < text.size();)
		{
			uint8_t const c = uint8_t(text[i]);
			if (c < 0x80)
			{
				out.push_back(c >= 'A' && c <= 'Z' ? char(c + 32) : c == '-' || c == '_' ? ' ' : char(c));
				++i;
				continue;
			}
			if (c >= 0xC0 && c < 0xE0 && i + 1 < text.size())
			{
				uint32_t u = (c & 31u) << 6 | (uint8_t(text[i + 1]) & 63u);
				i += 2;
				if (u >= 0xC0 && u <= 0x17F)
				{
					char const p = plain[u - 0xC0];
					if (p != ' ') { if (p != '.') out.push_back(p); }
					else out += u == 0xDF ? "ss" : u == 0xC6 || u == 0xE6 ? "ae" : u == 0xDE || u == 0xFE ? "th" : u == 0x152 || u == 0x153 ? "oe" : "ij";
					continue;
				}
				if ((u >= 0x391 && u <= 0x3A9) || (u >= 0x410 && u <= 0x42F)) u += 32; // Greek, Cyrillic
				else if (u >= 0x400 && u <= 0x40F) u += 80;
				out.push_back(char(0xC0 | u >> 6));
				out.push_back(char(0x80 | (u & 63)));
				continue;
			}
			out.push_back(char(c));
			++i;
		}
	}

	double Meters(Point a, Point b)
	{
		auto const lat = [](Point p) { return std::atan(std::sinh(Pi * (1 - 2 * p.y))); };
		double const s = std::sin((lat(b) - lat(a)) / 2), t = std::sin((b.x - a.x) * Pi);
		return 2 * 6371008.8 * std::asin(std::min(1.0, std::sqrt(s * s + std::cos(lat(a)) * std::cos(lat(b)) * t * t)));
	}

	Finder::Finder(std::string_view query, Point center) : m_center(center)
	{
		std::string folded;
		Fold(query, folded);
		for (size_t i = 0; i < folded.size();)
		{
			size_t const from = folded.find_first_not_of(" \t,", i);
			if (from == folded.npos) break;
			i = std::min(folded.find_first_of(" \t,", from), folded.size());
			m_words.push_back(folded.substr(from, i - from));
		}
	}

	void Finder::Scan(TileId id, std::span<uint8_t const> names)
	{
		double const side = std::exp2(-id.z);
		bool const nearby = m_wanted.category != Category::Other;
		if (nearby)
		{
			// Most tiles are too far away as a whole.
			Point const closest{ std::clamp(m_center.x, id.x * side, (id.x + 1) * side), std::clamp(m_center.y, id.y * side, (id.y + 1) * side) };
			if (Meters(closest, m_center) > m_reach * 1.1) return;
		}
		for (size_t at = 0; at + sizeof(Entry) <= names.size();)
		{
			Entry e;
			std::memcpy(&e, &names[at], sizeof e);
			at += sizeof e;
			if (at + e.nameSize + e.kindSize > names.size()) return;
			std::string_view const text(reinterpret_cast<char const*>(names.data()) + at, size_t(e.nameSize) + e.kindSize);
			at += text.size();
			auto const name = text.substr(0, e.nameSize), kind = text.substr(e.nameSize);
			if (nearby)
			{
				if (e.weight) continue;
				auto const is = StationKind(kind, name);
				auto const own = CategoryOf(is);
				if (!m_wanted.Has(own, EnergiesOf(own))) continue;
				Point const p{ (id.x + double(e.x) / TileExtent) * side, (id.y + double(e.y) / TileExtent) * side };
				if (double const away = Meters(p, m_center); away <= m_reach) m_found.push_back({ p, std::string(name), std::string(is), away, false, {} });
				if (m_found.size() > 2000) Tidy(500);
				continue;
			}
			Fold(name, m_name);
			m_kind.clear();
			// Every word has to be somewhere: best at the start, then at the start of a word, then in what the place is.
			double worst = -1;
			bool all = true;
			for (auto const& word : m_words)
			{
				double k = 9;
				for (size_t p = m_name.find(word); p != m_name.npos && k > 1; p = m_name.find(word, p + 1))
				{
					bool const starts = p == 0 || std::strchr(" /(.'\"", m_name[p - 1]);
					k = std::min(k, p == 0 ? (m_name.size() == word.size() ? -1.0 : 0.0) : starts ? 1.0 : word.size() > 2 ? 4.0 : 9.0);
				}
				if (k == 9 && word.size() > 2)
				{
					if (m_kind.empty()) Fold(kind, m_kind);
					if (m_kind.find(word) != m_kind.npos) k = 2;
				}
				if (k == 9) { all = false; break; }
				worst = std::max(worst, k);
			}
			if (!all || m_words.empty()) continue;
			if (m_words.size() > 1) worst = std::max(worst, 0.0);
			Point const p{ (id.x + double(e.x) / TileExtent) * side, (id.y + double(e.y) / TileExtent) * side };
			m_found.push_back({ p, std::string(name), std::string(kind), worst * 2 + std::log2(1 + Meters(p, m_center) / 1000) - e.weight, e.weight > 0 , {} });
			if (m_found.size() > 2000) Tidy(500);
		}
	}

	void Finder::Tidy(size_t most)
	{
		std::sort(m_found.begin(), m_found.end(), [](Found const& a, Found const& b) { return a.score < b.score; });
		std::vector<Found> kept;
		for (auto& f : m_found)
		{
			if (kept.size() >= most) break;
			// A road or a town is in several tiles; two shops of one name are two places, unless they are at the same spot.
			bool const known = std::any_of(kept.begin(), kept.end(), [&](Found const& k) { return k.name == f.name && k.kind == f.kind && Meters(k.at, f.at) < (f.wide ? 5000 : 60); });
			if (!known) kept.push_back(std::move(f));
		}
		m_found = std::move(kept);
	}

	std::vector<Found> Finder::Take(size_t most)
	{
		Tidy(most);
		return std::move(m_found);
	}
}
