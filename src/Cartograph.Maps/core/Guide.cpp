#include "Guide.h"
#include "Cursor.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <map>
#include <stdexcept>

namespace carto
{
	namespace
	{
		bool Starts(std::string_view text, std::string_view with) { return text.substr(0, with.size()) == with; }
		bool IsNumber(std::string_view word) { return word[0] >= '0' && word[0] <= '9'; }
	}

	struct Guide::Item
	{
		uint32_t kind{}, town{};
		Point at;
		std::string name;
		Details details; // without the town
		std::vector<std::pair<std::string, Point>> numbers; // of a road
	};

	std::vector<std::string> Words(std::string_view folded)
	{
		std::vector<std::string> words;
		std::string word;
		for (size_t i = 0; i <= folded.size(); ++i)
		{
			char const c = i < folded.size() ? folded[i] : ' ';
			if (uint8_t(c) >= 0x80 || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')) word.push_back(c);
			else if (c != '\'' && !word.empty()) { words.push_back(std::move(word)); word.clear(); }
		}
		return words;
	}

	Guide::Guide(Read read) : m_read(std::move(read))
	{
		auto const first = m_read(0, sizeof(GuideHead));
		GuideHead head;
		if (first.size() != sizeof head) throw std::runtime_error("not a region");
		std::memcpy(&head, first.data(), sizeof head);
		if (head.mark != GuideHead::Mark) throw std::runtime_error("not a region, or of another version");
		m_day = head.day;
		auto const data = Block(head.at, head.size);
		Cursor c{ data };
		m_name = c.Text();
		std::string folded;
		for (uint32_t n = c.Count(); n; --n)
		{
			auto& polygon = m_outline.emplace_back();
			for (uint32_t rings = c.Count(); rings; --rings)
			{
				auto& ring = polygon.emplace_back();
				int64_t x = 0, y = 0;
				for (uint32_t points = c.Count(); points; --points) { x += c.Signed(); y += c.Signed(); ring.push_back({ double(x) / Steps, double(y) / Steps }); }
			}
		}
		for (uint32_t n = c.Count(); n; --n) m_kinds.emplace_back(c.Text());
		for (uint32_t n = c.Count(); n; --n)
		{
			auto& town = m_towns.emplace_back();
			town.name = c.Text();
			Fold(town.name, folded);
			town.words = Words(folded);
			double const x = double(c.Number()) / Steps;
			town.at = { x, double(c.Number()) / Steps };
		}
		uint64_t at = sizeof head;
		for (uint32_t n = c.Count(); n; --n)
		{
			ItemBlock b{ at, c.Small(), 0, 0, 0, 0 };
			for (auto const v : { &b.x, &b.y, &b.width, &b.height }) *v = c.Small();
			at += b.size;
			m_items.push_back(b);
		}
		for (uint32_t n = c.Count(); n; --n)
		{
			uint32_t const size = c.Small();
			m_words.push_back({ at, size, std::string(c.Text()) });
			at += size;
		}
		if (at != head.at) throw std::runtime_error("damaged region data");
		if (c.Ends()) return; // made before there were sections
		for (uint32_t n = c.Count(); n; --n)
		{
			std::string name(c.Text());
			uint64_t const from = head.at + head.size + c.Number();
			m_sections.push_back({ std::move(name), { from, c.Small() } });
		}
		OpenPlaces();
	}

	void Guide::OpenPlaces()
	{
		auto const section = SectionOf("places");
		if (!section) return;
		auto const size = m_read(section->at, 4);
		uint32_t head = 0;
		if (size.size() != sizeof head) throw std::runtime_error("damaged region data");
		std::memcpy(&head, size.data(), sizeof head);
		auto const data = Block(section->at + sizeof head, head);
		Cursor c{ data };
		for (uint32_t n = c.Count(); n; --n) m_keys.emplace_back(c.Text());
		uint32_t item = 0;
		for (uint32_t n = c.Count(); n; --n) { item += c.Small(); m_sells.push_back({ item, uint16_t(c.Small()) }); }
		uint64_t at = section->at + sizeof head + head;
		for (uint32_t n = c.Count(); n; --n) { m_more.push_back({ at, c.Small() }); at += m_more.back().second; }
	}

	uint16_t Guide::Sells(size_t item, Category own) const
	{
		if (!IsStation(own)) return 0;
		auto const it = std::lower_bound(m_sells.begin(), m_sells.end(), uint32_t(item), [](auto const& a, uint32_t b) { return a.first < b; });
		return it != m_sells.end() && it->first == item ? it->second : EnergiesOf(own);
	}

	std::optional<Guide::Section> Guide::SectionOf(std::string_view name) const
	{
		for (auto const& [own, section] : m_sections) if (own == name) return section;
		return {};
	}

	std::vector<uint8_t> Guide::Block(uint64_t at, uint32_t size) const { return Unzip(m_read(at, size)); }

	std::vector<Guide::Item> Guide::Items(size_t index, bool numbers) const
	{
		auto const& block = m_items.at(index);
		auto const data = Block(block.at, block.size);
		std::vector<Item> items;
		for (Cursor c{ data }; !c.Ends();)
		{
			auto& item = items.emplace_back();
			int64_t x = int64_t(block.x) + c.Small(), y = int64_t(block.y) + c.Small();
			item.at = { double(x) / Steps, double(y) / Steps };
			item.kind = c.Small();
			item.name = c.Text();
			item.town = c.Small();
			if (item.kind >= m_kinds.size() || item.town > m_towns.size()) throw std::runtime_error("damaged region data");
			if (!item.kind)
			{
				item.details.postcode = c.Text();
				for (uint32_t n = c.Count(); n; --n)
				{
					auto const number = c.Text();
					x += c.Signed();
					y += c.Signed();
					if (numbers) item.numbers.push_back({ std::string(number), { double(x) / Steps, double(y) / Steps } });
				}
				continue;
			}
			uint32_t const has = c.Small();
			if (has & 1) { item.details.street = c.Text(); item.details.number = c.Text(); item.details.postcode = c.Text(); }
			if (has & 2) item.details.hours = c.Text();
			if (has & 4) item.details.phone = c.Text();
			if (has & 8) item.details.website = c.Text();
		}
		return items;
	}

	std::vector<Guide::Hit> Guide::Having(std::string const& word) const
	{
		static constexpr size_t Most = 60'000;
		std::vector<Hit> hits;
		auto block = std::upper_bound(m_words.begin(), m_words.end(), word, [](std::string const& w, WordBlock const& b) { return w < b.first; });
		if (block != m_words.begin()) --block;
		for (bool on = true; on && block != m_words.end() && hits.size() < Most; ++block)
		{
			auto const data = Block(block->at, block->size);
			std::string now;
			for (Cursor c{ data }; !c.Ends() && hits.size() < Most;)
			{
				now.resize(std::min<size_t>(c.Small(), now.size()));
				now += c.Text();
				uint32_t count = c.Small();
				size_t const size = c.Count(), end = c.at + size;
				if (now < word) { c.at = end; continue; }
				if (!Starts(now, word)) { on = false; break; }
				float const cut = now.size() == word.size() ? 0.f : word.size() < 3 ? 2.f : 0.8f;
				for (uint32_t item = 0; count; --count)
				{
					uint64_t const v = c.Number();
					item += uint32_t(v >> 4);
					hits.push_back({ item, cut + (v & 8 ? 0.f : 1.5f) - float(int(v & 7)) }); // not from 64 bits: the 32-bit library has no function for that
				}
				if (c.at != end) throw std::runtime_error("damaged region data");
			}
		}
		std::sort(hits.begin(), hits.end(), [](Hit const& a, Hit const& b) { return a.item != b.item ? a.item < b.item : a.score < b.score; });
		hits.erase(std::unique(hits.begin(), hits.end(), [](Hit const& a, Hit const& b) { return a.item == b.item; }), hits.end());
		return hits;
	}

	std::vector<Found> Guide::Find(std::string_view query, Point center, size_t most) const
	{
		std::string folded;
		Fold(query, folded);
		std::vector<std::string> names, numbers;
		std::string whole;
		for (auto& w : Words(folded))
		{
			whole += (whole.empty() ? "" : " ") + w;
			(IsNumber(w) ? numbers : names).push_back(std::move(w));
		}
		if (names.empty()) names.swap(numbers);
		if (names.empty() || names.size() + numbers.size() > 12) return {};

		// The words as they are, with the numbers ("Straße des 17. Juni") and without, and without the words that name a town,
		// near that town.
		struct Way { uint32_t words; uint32_t town; Point center; }; // town + 1, as in the items
		uint32_t const all = (1u << names.size()) - 1;
		std::vector<Way> ways;
		for (uint32_t t = 0; names.size() > 1 && t < m_towns.size(); ++t)
		{
			uint32_t left = all;
			size_t matched = 0;
			for (size_t i = 0; i < names.size(); ++i)
				for (auto const& w : m_towns[t].words)
					if (names[i].size() > 2 && Starts(w, names[i])) { left &= ~(1u << i); matched = std::max(matched, names[i].size() * 8 / w.size()); break; }
			if (left && left != all && matched > 3) ways.push_back({ left, t + 1, m_towns[t].at });
		}
		std::sort(ways.begin(), ways.end(), [&](Way const& a, Way const& b) { return Meters(a.center, center) < Meters(b.center, center); });
		if (ways.size() > 6) ways.resize(6);
		ways.push_back({ all, 0, center });
		uint32_t const every = (1u << (names.size() + numbers.size())) - 1;
		if (every != all) ways.push_back({ every, 0, center });
		auto words = names;
		words.insert(words.end(), numbers.begin(), numbers.end());

		std::map<size_t, std::vector<Hit>> having;
		struct Candidate { uint32_t item; double score; Way const* way; };
		std::vector<Candidate> best;
		for (auto const& way : ways)
		{
			std::vector<Hit> hits;
			bool first = true;
			for (size_t i = 0; i < words.size(); ++i)
			{
				if (!(way.words >> i & 1)) continue;
				auto const [it, fresh] = having.try_emplace(i);
				if (fresh) it->second = Having(words[i]);
				if (first) { hits = it->second; first = false; continue; }
				size_t n = 0;
				for (auto other = it->second.begin(); auto const& h : hits)
				{
					while (other != it->second.end() && other->item < h.item) ++other;
					if (other == it->second.end()) break;
					if (other->item == h.item) hits[n++] = { h.item, std::max(h.score, other->score) };
				}
				hits.resize(n);
			}
			std::vector<Candidate> here;
			for (auto const& h : hits)
			{
				if (h.item / PerBlock >= m_items.size()) throw std::runtime_error("damaged region data");
				auto const& b = m_items[h.item / PerBlock];
				Point const at{ (b.x + b.width / 2.0) / Steps, (b.y + b.height / 2.0) / Steps };
				here.push_back({ h.item, h.score + std::log2(1 + Meters(at, way.center) / 1000), &way });
			}
			size_t const keep = std::min<size_t>(here.size(), 40);
			std::partial_sort(here.begin(), here.begin() + std::ptrdiff_t(keep), here.end(), [](Candidate const& a, Candidate const& b) { return a.score < b.score; });
			best.insert(best.end(), here.begin(), here.begin() + std::ptrdiff_t(keep));
		}

		std::sort(best.begin(), best.end(), [](Candidate const& a, Candidate const& b) { return a.item < b.item; });
		std::vector<Found> found;
		std::vector<Item> items;
		size_t loaded = SIZE_MAX;
		for (auto const& c : best)
		{
			if (size_t const block = c.item / PerBlock; block != loaded) { items = Items(block); loaded = block; }
			auto const& item = items.at(c.item % PerBlock);
			if (c.way->town && item.town != c.way->town) continue;
			Found f{ item.at, item.name, m_kinds[item.kind], c.score, true, {} };
			if (item.town) f.town = m_towns[item.town - 1].name;
			f.numbered = !item.numbers.empty();
			Fold(item.name, folded);
			if (folded == whole) f.score -= 2;
			if (c.way->town) f.score -= 2;
			if (!numbers.empty() && c.way->words != every)
			{
				f.score += 6;
				for (auto const& [number, at] : item.numbers)
				{
					std::string plain;
					Fold(number, plain);
					std::erase(plain, ' ');
					if (plain != numbers[0] && !(numbers.size() > 1 && plain == numbers[0] + numbers[1])) continue;
					f.name += " " + number;
					f.at = at;
					f.numbered = false;
					f.score -= 9;
					break;
				}
			}
			found.push_back(std::move(f));
		}
		std::sort(found.begin(), found.end(), [](Found const& a, Found const& b) { return a.score < b.score; });
		std::vector<Found> kept;
		for (auto& f : found)
		{
			if (kept.size() >= most) break;
			if (std::none_of(kept.begin(), kept.end(), [&](Found const& k) { return k.name == f.name && k.kind == f.kind && Meters(k.at, f.at) < 60; })) kept.push_back(std::move(f));
		}
		return kept;
	}

	std::shared_ptr<std::vector<Guide::Place> const> Guide::PlacesOf(Category category, size_t block) const
	{
		if (std::lock_guard const lock(m_lock); category != Category::Other)
		{
			if (category != m_keptOf || m_kept.empty()) { m_keptOf = category; m_kept.assign(m_items.size(), nullptr); }
			if (m_kept[block]) return m_kept[block];
		}
		auto places = std::make_shared<std::vector<Place>>();
		size_t index = block * PerBlock;
		for (auto& item : Items(block, false))
		{
			size_t const place = index++;
			if (!item.kind) continue;
			auto const own = CategoryOf(StationKind(m_kinds[item.kind], item.name));
			auto const energies = Sells(place, own);
			if (own == Category::Other || (category != Category::Other && !Wanted(category).Has(own, energies))) continue; // the map names towns and their parts itself
			places->push_back({ item.at, item.kind, item.town, own, energies, std::move(item.name) });
		}
		if (std::lock_guard const lock(m_lock); category != Category::Other && category == m_keptOf) m_kept[block] = places;
		return places;
	}

	void Guide::AddPlaces(TileId tile, TileMesh& to, Wanted only) const
	{
		to.fromRegion = true;
		double const side = std::exp2(-tile.z), x = tile.x * side, y = tile.y * side;
		for (size_t i = 0; i < m_items.size(); ++i)
		{
			auto const& b = m_items[i];
			if ((x + side) * Steps < b.x || (y + side) * Steps < b.y || x * Steps > double(b.x) + b.width || y * Steps > double(b.y) + b.height) continue;
			for (auto const places = PlacesOf(only.category, i); auto const& p : *places)
			{
				if (only.category != Category::Other && !only.Has(p.category, p.energies)) continue;
				double const px = (p.at.x - x) / side * TileExtent, py = (p.at.y - y) / side * TileExtent;
				if (px < 0 || py < 0 || px >= TileExtent || py >= TileExtent) continue;
				auto const kind = StationKind(m_kinds[p.kind], p.name);
				size_t name = std::min<size_t>(p.name.size(), 120);
				while (name < p.name.size() && name && (p.name[name] & 0xC0) == 0x80) --name; // not through the middle of a letter
				size_t const word = std::min<size_t>(kind.size(), 60);
				to.pois.push_back({ int16_t(px), int16_t(py), uint32_t(to.poiText.size()), p.category, 20, uint8_t(name), uint8_t(word), p.energies });
				to.poiText.append(p.name, 0, name).append(kind, 0, word);
			}
		}
	}

	std::vector<Found> Guide::Along(Corridor const& corridor, Wanted wanted, std::string_view query) const
	{
		std::string folded;
		Fold(query, folded);
		auto const asked = Words(folded);
		auto const named = KindsNamed(folded);
		std::vector<Found> found;
		bool const any = wanted.category == Category::Other;
		if (any && asked.empty()) return found;
		for (size_t i = 0; i < m_items.size(); ++i)
		{
			auto const& b = m_items[i];
			if (!corridor.Touches(b.x / Steps, b.y / Steps, (double(b.x) + b.width) / Steps, (double(b.y) + b.height) / Steps)) continue;
			size_t index = i * PerBlock;
			for (auto& item : Items(i, false))
			{
				size_t const place = index++;
				if (!item.kind) continue;
				std::string const kind(StationKind(m_kinds[item.kind], item.name));
				auto const own = CategoryOf(kind);
				if (!any && !wanted.Has(own, Sells(place, own))) continue;
				if (!asked.empty() && std::find(named.begin(), named.end(), kind) == named.end())
				{
					Fold(item.name + " " + kind, folded);
					auto const words = Words(folded);
					if (!std::all_of(asked.begin(), asked.end(), [&](std::string const& w) { return std::any_of(words.begin(), words.end(), [&](std::string const& x) { return Starts(x, w); }); })) continue;
				}
				if (auto const near = corridor.Find(item.at)) found.push_back({ item.at, std::move(item.name), kind, near->meters, true, item.town ? m_towns[item.town - 1].name : std::string() });
			}
		}
		return found;
	}

	std::vector<Found> Guide::Near(Point center, double meters, std::vector<std::string_view> const& kinds, Wanted category, size_t most) const
	{
		if (kinds.empty() && category.category == Category::Other) return {};
		std::vector<std::shared_ptr<std::vector<Place> const>> blocks;
		std::vector<std::pair<double, Place const*>> hits;
		double const margin = meters / 40'075'017 / std::max(0.05, 1 / std::cosh(Pi * (1 - 2 * center.y))) * Steps;
		for (size_t i = 0; i < m_items.size(); ++i)
		{
			auto const& b = m_items[i];
			double const x = center.x * Steps - b.x, y = center.y * Steps - b.y;
			if (x < -margin || y < -margin || x > b.width + margin || y > b.height + margin) continue;
			for (auto const& p : *blocks.emplace_back(PlacesOf(kinds.empty() ? category.category : Category::Other, i)))
			{
				if (kinds.empty() ? !category.Has(p.category, p.energies) : std::find(kinds.begin(), kinds.end(), m_kinds[p.kind]) == kinds.end()) continue;
				if (double const away = Meters(p.at, center); away <= meters) hits.push_back({ away, &p });
			}
		}
		std::sort(hits.begin(), hits.end(), [](auto const& a, auto const& b) { return a.first < b.first; });
		if (hits.size() > most) hits.resize(most);
		std::vector<Found> found;
		for (auto const& [away, p] : hits) found.push_back({ p->at, p->name, std::string(StationKind(m_kinds[p->kind], p->name)), away, true, p->town ? m_towns[p->town - 1].name : std::string() });
		return found;
	}

	std::optional<Details> Guide::Lookup(Point at, std::string_view name, std::string_view kind) const
	{
		if (name.empty() && kind.empty()) return {};
		constexpr double Near = 200; // meters: the map may put a large place elsewhere
		double const margin = Near / 40'075'017 / std::max(0.05, 1 / std::cosh(Pi * (1 - 2 * at.y))) * Steps;
		std::string wanted, folded;
		Fold(name, wanted);
		bool const stop = IsStop(kind);
		auto const key = StopKey(name);
		std::optional<Details> best;
		double nearest = Near;
		size_t which = 0;
		for (size_t i = 0; i < m_items.size(); ++i)
		{
			auto const& b = m_items[i];
			double const x = at.x * Steps - b.x, y = at.y * Steps - b.y;
			if (x < -margin || y < -margin || x > b.width + margin || y > b.height + margin) continue;
			size_t index = i * PerBlock;
			for (auto& item : Items(i, false))
			{
				size_t const own = index++;
				if (!item.kind) continue;
				double const away = Meters(item.at, at) + (m_kinds[item.kind] == kind ? 0 : 30); // a filling station and its shop have one name
				if (away >= nearest) continue;
				Fold(item.name, folded);
				// A stop has the name that its timetable gives it.
				if (!(stop && IsStop(m_kinds[item.kind]) && MatchStop(StopKey(item.name), key, key)) && (folded != wanted || (wanted.empty() && m_kinds[item.kind] != kind))) continue;
				nearest = away;
				best = std::move(item.details);
				if (item.town) best->town = m_towns[item.town - 1].name;
				best->energies = Sells(own, CategoryOf(m_kinds[item.kind]));
				which = own;
			}
		}
		if (!best || which / PerBlock >= m_more.size() || !m_more[which / PerBlock].second) return best;
		auto const& [from, size] = m_more[which / PerBlock];
		auto const data = Block(from, size);
		size_t item = 0;
		for (Cursor c{ data }; !c.Ends();)
		{
			item += c.Small();
			for (uint32_t n = c.Count(); n; --n)
			{
				uint32_t const key = c.Small();
				auto const value = c.Text();
				if (item == which % PerBlock) best->more.push_back({ m_keys.at(key), std::string(value) });
			}
		}
		return best;
	}

	std::vector<std::pair<std::string, Point>> Guide::NumbersOf(Point at, std::string_view street, std::string_view town) const
	{
		constexpr double Near = 3000; // meters
		double const margin = Near / 40'075'017 / std::max(0.05, 1 / std::cosh(Pi * (1 - 2 * at.y))) * Steps, x = at.x * Steps, y = at.y * Steps;
		for (size_t i = 0; i < m_items.size(); ++i)
		{
			auto const& b = m_items[i];
			if (x < b.x - margin || y < b.y - margin || x > double(b.x) + b.width + margin || y > double(b.y) + b.height + margin) continue;
			for (auto& item : Items(i))
				if (!item.kind && item.name == street && (item.town ? std::string_view(m_towns[item.town - 1].name) : std::string_view()) == town && Meters(item.at, at) < Near) return std::move(item.numbers);
		}
		return {};
	}

	std::vector<std::pair<std::string, Point>> Guide::Numbers(Point from, Point to) const
	{
		// A block's box holds where its roads are, not their numbers.
		double const margin = 1500 / 40'075'017. / std::max(0.05, 1 / std::cosh(Pi * (1 - 2 * from.y))) * Steps;
		std::vector<std::pair<std::string, Point>> found;
		for (size_t i = 0; i < m_items.size(); ++i)
		{
			auto const& b = m_items[i];
			if (to.x * Steps + margin < b.x || to.y * Steps + margin < b.y || from.x * Steps - margin > double(b.x) + b.width || from.y * Steps - margin > double(b.y) + b.height) continue;
			for (auto& item : Items(i)) for (auto& n : item.numbers)
				if (n.second.x >= from.x && n.second.x <= to.x && n.second.y >= from.y && n.second.y <= to.y) found.push_back(std::move(n));
		}
		return found;
	}

	std::optional<Guide::Close> Guide::Closest(Point at) const
	{
		double const margin = 1500 / 40'075'017. / std::max(0.05, 1 / std::cosh(Pi * (1 - 2 * at.y))) * Steps, x = at.x * Steps, y = at.y * Steps;
		std::optional<Close> best;
		auto const Try = [&](Point p, bool address, auto const& name, Item const& item) {
			double const meters = Meters(p, at);
			if (meters > 40 || (best && (best->address != address ? best->address : best->meters <= meters))) return;
			best = { name(), item.town ? m_towns[item.town - 1].name : std::string(), meters, address };
		};
		for (size_t i = 0; i < m_items.size(); ++i)
		{
			auto const& b = m_items[i];
			if (x < b.x - margin || y < b.y - margin || x > double(b.x) + b.width + margin || y > double(b.y) + b.height + margin) continue;
			for (auto const& item : Items(i))
			{
				if (item.kind) { if (!item.name.empty()) Try(item.at, false, [&] { return item.name; }, item); }
				else for (auto const& [number, p] : item.numbers) Try(p, true, [&] { return item.name + " " + number; }, item);
			}
		}
		return best;
	}
}
