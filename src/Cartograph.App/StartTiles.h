// What the app's tiles on Start tell. Windows turns their pages by itself from a schedule, so nothing runs in the background,
// and the timetable on the device knows what leaves, so nobody is asked.
#pragma once
#include <string>
#include <vector>
#include <winrt/Cartograph.Maps.h>

struct StopTile { winrt::Cartograph::Maps::Spot stop; std::wstring id; }; // id: of its tile; empty: the app's own

// The next twelve hours of these stops. The app's own tile tells where the car is when it has no stop, or none with a timetable.
winrt::fire_and_forget UpdateTiles(winrt::Cartograph::Maps::MapView map, std::vector<StopTile> stops, std::wstring car);
