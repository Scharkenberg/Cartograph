// Reads the numbers and texts of a block in a region file (Guide.h).
#pragma once
#include <cstdint>
#include <stdexcept>
#include <string_view>
#include <vector>

namespace carto
{
	struct Cursor
	{
		std::vector<uint8_t> const& data;
		size_t at{};

		bool Ends() const { return at >= data.size(); }
		uint64_t Number()
		{
			uint64_t v = 0;
			for (int shift = 0; shift < 64; shift += 7)
			{
				if (Ends()) break;
				uint8_t const b = data[at++];
				v |= uint64_t(b & 127) << shift;
				if (b < 128) return v;
			}
			throw std::runtime_error("damaged region data");
		}
		uint32_t Small() { return uint32_t(Number()); }
		int64_t Signed() { uint64_t const v = Number(); return int64_t(v >> 1) ^ -int64_t(v & 1); }
		std::string_view Text()
		{
			uint64_t const n = Number();
			if (n > data.size() - at) throw std::runtime_error("damaged region data");
			at += size_t(n);
			return { reinterpret_cast<char const*>(data.data()) + at - size_t(n), size_t(n) };
		}
		uint32_t Count() // of things that take a byte or more each
		{
			uint64_t const n = Number();
			if (n > data.size() - at) throw std::runtime_error("damaged region data");
			return uint32_t(n);
		}
	};
}
