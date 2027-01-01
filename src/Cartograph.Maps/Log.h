// Tells the app what the map does, line by line, at once: what was said before a crash is then known.
#pragma once
#include <string_view>

namespace carto
{
	void Log(_Printf_format_string_ wchar_t const* format, ...) noexcept;
}
