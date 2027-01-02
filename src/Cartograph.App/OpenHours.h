// Whether a place is open, from its hours as in OpenStreetMap: "Mo-Fr 08:00-18:00; Sa 09:00-12:00; PH off".
#pragma once
#include <optional>
#include <string>
#include <string_view>

struct OpenState
{
	bool open;
	int minutes; // since midnight when that changes; negative: not within a week
	int days; // from today until then
};
// The day is 0 for Monday, the minute counts from midnight. Nothing when the hours hold more than days and times.
std::optional<OpenState> IsOpen(std::wstring_view hours, int day, int minute);
