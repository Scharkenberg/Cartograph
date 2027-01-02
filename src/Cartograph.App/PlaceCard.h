// The lower part of a place's card: whether it is open, what a station sells and asks, and what else OpenStreetMap knows.
#pragma once
#include "Prices.h"
#include <map>
#include <string>
#include <winrt/Cartograph.Maps.h>
#include <winrt/Windows.UI.Xaml.Controls.h>

using MoreDetails = std::map<std::wstring, std::wstring>; // OpenStreetMap's keys and values

// "Open until 18:00", or empty when the hours are too special.
std::wstring OpenText(std::wstring_view hours, bool& open, double ahead = 0); // in so many seconds
// Fills the panels anew: what a station sells, and the rest. `look` has the templates of ChromeXaml.h.
void ShowMore(winrt::Windows::UI::Xaml::Controls::StackPanel const& sells, winrt::Windows::UI::Xaml::Controls::StackPanel const& panel, winrt::Windows::UI::Xaml::ResourceDictionary const& look, winrt::Cartograph::Maps::Spot const& spot, MoreDetails const& more,
	Station const* station, uint32_t chosen);
