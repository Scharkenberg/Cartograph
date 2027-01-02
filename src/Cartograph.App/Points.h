// Coordinates as people type and paste them: in degrees, with minutes and seconds, or within the link of another map.
// Needs no Windows, so core_tests.cpp tests it.
#pragma once
#include <optional>
#include <string>
#include <utility>

std::optional<std::pair<double, double>> ReadCoordinates(std::wstring text); // latitude and longitude
