#include "Region.h"
#include <algorithm>
#include <array>
#include <cstring>
#include <stdexcept>

namespace carto
{
	Area AreaOf(Outline const& outline)
	{
		double left = 1, top = 1, right = 0, bottom = 0;
		for (auto const& polygon : outline) for (auto const& ring : polygon) for (auto const p : ring)
		{
			left = std::min(left, p.x); right = std::max(right, p.x);
			top = std::min(top, p.y); bottom = std::max(bottom, p.y);
		}
		auto const latitude = [](double y) { return std::atan(std::sinh(Pi * (1 - 2 * y))) * 180 / Pi; };
		return { latitude(bottom), (left - 0.5) * 360, latitude(top), (right - 0.5) * 360 };
	}

	RegionPlan::RegionPlan(Area const& area, int maxZoom)
	{
		Point const a = FromLatLon(area.north, area.west), b = FromLatLon(area.south, area.east);
		for (int z = 0; z <= maxZoom; ++z)
		{
			int const side = 1 << z;
			auto const cell = [&](double v) { return std::clamp(int(std::floor(v * side)), 0, side - 1); };
			Level const l{ cell(a.x), cell(a.y), cell(b.x) - cell(a.x) + 1, cell(b.y) - cell(a.y) + 1, count };
			if (l.width < 1 || l.height < 1) throw std::runtime_error("an area must run from south to north and from west to east");
			uint64_t const next = count + uint64_t(l.width) * uint64_t(l.height);
			if (next > 4'000'000) throw std::runtime_error("the area is too large");
			count = uint32_t(next);
			m_levels.push_back(l);
		}
	}

	std::optional<uint32_t> RegionPlan::Find(TileId t) const
	{
		if (t.z < 0 || size_t(t.z) >= m_levels.size()) return {};
		auto const& l = m_levels[size_t(t.z)];
		int const x = t.x - l.x, y = t.y - l.y;
		if (x < 0 || y < 0 || x >= l.width || y >= l.height) return {};
		return l.first + uint32_t(y) * uint32_t(l.width) + uint32_t(x);
	}

	TileId RegionPlan::At(uint32_t index) const
	{
		size_t z = m_levels.size() - 1;
		while (m_levels[z].first > index) --z;
		auto const& l = m_levels[z];
		index -= l.first;
		return { int(z), l.x + int(index % uint32_t(l.width)), l.y + int(index / uint32_t(l.width)) };
	}

	std::vector<bool> RegionPlan::Touching(Outline const& outline) const
	{
		std::vector<bool> touched(count);
		int const z = int(m_levels.size()) - 1;
		double const side = std::exp2(z);
		auto const& level = m_levels.back();
		auto const mark = [&](double x, double y) { if (auto const i = Find({ z, int(std::floor(x)), int(std::floor(y)) })) touched[*i] = true; };
		std::vector<double> crossings;
		for (auto const& polygon : outline)
		{
			for (auto const& ring : polygon) for (size_t i = 0; i + 1 < ring.size(); ++i)
			{
				double const x = ring[i].x * side, y = ring[i].y * side, dx = ring[i + 1].x * side - x, dy = ring[i + 1].y * side - y;
				int const steps = int(std::max(std::abs(dx), std::abs(dy)) * 8) + 1;
				for (int k = 0; k <= steps; ++k) mark(x + dx * k / steps, y + dy * k / steps);
			}
			// Inside: between the crossings of the line through the middle of each row.
			for (int row = level.y; row < level.y + level.height; ++row)
			{
				double const y = (row + 0.5) / side;
				crossings.clear();
				for (auto const& ring : polygon) for (size_t i = 0; i + 1 < ring.size(); ++i)
					if (Point const a = ring[i], b = ring[i + 1]; (a.y > y) != (b.y > y)) crossings.push_back((a.x + (b.x - a.x) * (y - a.y) / (b.y - a.y)) * side);
				std::sort(crossings.begin(), crossings.end());
				for (size_t i = 0; i + 1 < crossings.size(); i += 2)
					for (double x = std::ceil(crossings[i] - 0.5) + 0.5; x < crossings[i + 1]; ++x) mark(x, row + 0.5);
			}
		}
		for (uint32_t i = count; i-- > 0;)
			if (auto const t = At(i); touched[i] && t.z) touched[*Find({ t.z - 1, t.x / 2, t.y / 2 })] = true;
		return touched;
	}

	namespace
	{
		[[noreturn]] void Damaged() { throw std::runtime_error("damaged gzip data"); }

		struct Bits
		{
			std::span<uint8_t const> in;
			size_t at{};
			uint32_t hold{};
			int count{};

			// Past the end come zeros, a few of them at most.
			void Need(int n)
			{
				while (count < n)
				{
					if (at > in.size() + 4) Damaged();
					hold |= uint32_t(at < in.size() ? in[at] : 0) << count;
					++at;
					count += 8;
				}
			}
			uint32_t Take(int n)
			{
				if (!n) return 0;
				Need(n);
				uint32_t const v = hold & ((1u << n) - 1);
				hold >>= n;
				count -= n;
				return v;
			}
		};

		// A Huffman code. Codes of up to nine bits are looked up at once, longer ones are counted down.
		struct Code
		{
			static constexpr int Fast = 9;
			std::array<uint16_t, 1 << Fast> fast;
			std::array<uint16_t, 16> counts;
			std::array<uint16_t, 288> symbols;

			void Make(uint8_t const* lengths, int n)
			{
				fast.fill(0);
				counts.fill(0);
				for (int i = 0; i < n; ++i) ++counts[lengths[i]];
				counts[0] = 0;
				std::array<uint16_t, 16> offset{}, code{};
				int left = 1;
				for (int l = 1; l < 16; ++l)
				{
					left = left * 2 - counts[size_t(l)];
					if (left < 0) Damaged();
					offset[size_t(l)] = uint16_t(offset[size_t(l - 1)] + counts[size_t(l - 1)]);
					code[size_t(l)] = uint16_t((code[size_t(l - 1)] + counts[size_t(l - 1)]) << 1);
				}
				for (int i = 0; i < n; ++i)
				{
					int const l = lengths[i];
					if (!l) continue;
					symbols[offset[size_t(l)]++] = uint16_t(i);
					uint32_t const c = code[size_t(l)]++;
					if (l > Fast) continue;
					uint32_t turned = 0; // the code's first bit comes first
					for (int b = 0; b < l; ++b) turned |= (c >> b & 1) << (l - 1 - b);
					for (uint32_t k = turned; k < 1u << Fast; k += 1u << l) fast[k] = uint16_t(i << 4 | l);
				}
			}

			int Read(Bits& bits) const
			{
				bits.Need(15);
				if (uint16_t const f = fast[bits.hold & ((1 << Fast) - 1)])
				{
					bits.hold >>= f & 15;
					bits.count -= f & 15;
					return f >> 4;
				}
				int code = 0, first = 0, index = 0;
				for (int l = 1; l < 16; ++l)
				{
					code |= int(bits.hold >> (l - 1) & 1);
					int const n = counts[size_t(l)];
					if (code - first < n)
					{
						bits.hold >>= l;
						bits.count -= l;
						return symbols[size_t(index + code - first)];
					}
					index += n;
					first = (first + n) << 1;
					code <<= 1;
				}
				Damaged();
			}
		};
	}

	std::vector<uint8_t> Unzip(std::span<uint8_t const> data)
	{
		if (data.size() < 18 || data[0] != 0x1F || data[1] != 0x8B) return { data.begin(), data.end() };
		size_t at = 10;
		auto const flags = data[3];
		if (flags & 4) at += 2u + data[10] + data[11] * 256u;
		for (int const text : { 8, 16 })
			if (flags & text) { while (at < data.size() && data[at]) ++at; ++at; }
		if (flags & 2) at += 2;
		if (data[2] != 8 || at + 8 > data.size()) Damaged();

		uint32_t size;
		std::memcpy(&size, &data[data.size() - 4], 4);
		if (size > 32u << 20) Damaged();
		std::vector<uint8_t> out(size);
		size_t to = 0;
		Bits bits{ data.subspan(at, data.size() - at - 8) };
		Code letters, distances;
		for (bool last = false; !last;)
		{
			last = bits.Take(1);
			uint32_t const kind = bits.Take(2);
			if (kind == 0)
			{
				bits.Take(bits.count & 7);
				uint32_t const n = bits.Take(16);
				if ((bits.Take(16) ^ n) != 0xFFFF || n > size - to) Damaged();
				for (uint32_t i = 0; i < n; ++i) out[to++] = uint8_t(bits.Take(8));
				continue;
			}
			std::array<uint8_t, 320> lengths{};
			if (kind == 1)
			{
				for (int i = 0; i < 288; ++i) lengths[size_t(i)] = i < 144 ? 8 : i < 256 ? 9 : i < 280 ? 7 : 8;
				letters.Make(lengths.data(), 288);
				std::fill_n(lengths.begin(), 30, uint8_t(5));
				distances.Make(lengths.data(), 30);
			}
			else if (kind == 2)
			{
				int const n = int(bits.Take(5)) + 257, d = int(bits.Take(5)) + 1, c = int(bits.Take(4)) + 4;
				static constexpr uint8_t order[]{ 16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15 };
				if (n > 286 || d > 30) Damaged();
				for (int i = 0; i < c; ++i) lengths[order[i]] = uint8_t(bits.Take(3));
				letters.Make(lengths.data(), 19);
				lengths.fill(0);
				for (int i = 0; i < n + d;)
				{
					int const s = letters.Read(bits);
					if (s < 16) { lengths[size_t(i++)] = uint8_t(s); continue; }
					if (s == 16 && !i) Damaged();
					uint8_t const value = s == 16 ? lengths[size_t(i - 1)] : 0;
					int const times = s == 16 ? 3 + int(bits.Take(2)) : s == 17 ? 3 + int(bits.Take(3)) : 11 + int(bits.Take(7));
					if (i + times > n + d) Damaged();
					for (int k = 0; k < times; ++k) lengths[size_t(i++)] = value;
				}
				letters.Make(lengths.data(), n);
				distances.Make(&lengths[size_t(n)], d);
			}
			else Damaged();

			for (;;)
			{
				static constexpr uint16_t lengthFrom[]{ 3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258 };
				static constexpr uint8_t lengthBits[]{ 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0 };
				static constexpr uint16_t backFrom[]{ 1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193, 257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577 };
				int const s = letters.Read(bits);
				if (s == 256) break;
				if (s < 256)
				{
					if (to >= size) Damaged();
					out[to++] = uint8_t(s);
					continue;
				}
				if (s > 285) Damaged();
				size_t const n = lengthFrom[s - 257] + bits.Take(lengthBits[s - 257]);
				int const b = distances.Read(bits);
				if (b > 29) Damaged();
				size_t const back = backFrom[b] + bits.Take(b < 2 ? 0 : b / 2 - 1);
				if (back > to || n > size - to) Damaged();
				for (size_t i = 0; i < n; ++i, ++to) out[to] = out[to - back];
			}
		}
		if (to != size) Damaged();
		return out;
	}
}
