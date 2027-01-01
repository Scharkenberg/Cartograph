// What a place is: in words, and as an icon on a tile of the color that its kind has on the map.
#pragma once
#include <string>
#include <winrt/Cartograph.Maps.h>
#include <winrt/Windows.UI.h>

// OpenStreetMap's word for what a place is, as people would say it.
std::wstring Kind(std::wstring kind);

struct KindLook { wchar_t const* icon; winrt::Windows::UI::Color color; }; // one of the templates of ChromeXaml.h
KindLook LookOf(winrt::Cartograph::Maps::Spot const& spot);
