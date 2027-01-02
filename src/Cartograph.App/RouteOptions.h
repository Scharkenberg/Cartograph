// What a route keeps clear of: switches and the steepest slopes. The same panel serves the route page and the settings.
#pragma once
#include <functional>
#include <vector>
#include <winrt/Cartograph.Maps.h>
#include <winrt/Windows.UI.Xaml.Controls.h>

// As kept in the settings, for each way of travel.
winrt::Cartograph::Maps::RouteOptions DefaultOptions(winrt::Cartograph::Maps::RouteMode mode);
void KeepOptions(winrt::Cartograph::Maps::RouteMode mode, winrt::Cartograph::Maps::RouteOptions const& options);
bool IsAny(winrt::Cartograph::Maps::RouteOptions const& options); // something is to be avoided

// Fills the panel anew. `changed` comes with each change, often while a finger is on a slider.
void ShowOptions(winrt::Windows::UI::Xaml::Controls::StackPanel const& panel, winrt::Windows::UI::Xaml::ResourceDictionary const& look, winrt::Cartograph::Maps::RouteMode mode,
	winrt::Cartograph::Maps::RouteOptions const& options, std::function<void(winrt::Cartograph::Maps::RouteOptions const&)> changed);

// The icon and the word for each.
struct Trait { winrt::Cartograph::Maps::RoadTraits is; wchar_t const* icon; wchar_t const* word; };
std::vector<Trait> TraitsOf(winrt::Cartograph::Maps::RoadTraits traits);
