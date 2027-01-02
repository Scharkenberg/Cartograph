// What a place is: in words, and as an icon on a tile of the color that its kind has on the map.
#pragma once
#include <string>
#include <vector>
#include <winrt/Cartograph.Maps.h>
#include <winrt/Windows.UI.h>

// OpenStreetMap's word for what a place is, as people would say it.
std::wstring Kind(std::wstring kind);

// 0 for the car, 1 for home, 2 for work, by the name that the user gave the place, and 3 for the others.
int Daily(std::wstring_view name);

// As the signs at the stop call it.
std::wstring PlatformText(winrt::Cartograph::Maps::Vehicle by, winrt::hstring const& platform);

struct KindLook { wchar_t const* icon; winrt::Windows::UI::Color color; }; // one of the templates of ChromeXaml.h
KindLook LookOf(winrt::Cartograph::Maps::Spot const& spot);

// The kinds of places to choose from, in the filters, the search and the layers; those without a layer are part of Stations.
struct Category
{
	winrt::Cartograph::Maps::Highlight is;
	winrt::Cartograph::Maps::MapLayers layer;
	wchar_t const* icon;
	winrt::Windows::UI::Color color;
	wchar_t const* word;
};
std::vector<Category> const& Categories();
