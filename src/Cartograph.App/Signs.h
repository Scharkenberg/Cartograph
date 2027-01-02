// What the route page and the navigation both show: turns, road numbers as on their signs, lengths and times.
#pragma once
#include <string>
#include <string_view>
#include <vector>
#include <winrt/Cartograph.Maps.h>
#include <winrt/Windows.UI.Xaml.Controls.h>

double Meters(double lat0, double lon0, double lat1, double lon1);
void SetText(winrt::Windows::UI::Xaml::Controls::TextBlock const& block, std::wstring_view text); // no new layout for the same words
winrt::Windows::UI::Xaml::Style StyleOf(winrt::Windows::UI::Xaml::Controls::Grid const& root, wchar_t const* name);

std::wstring Length(double meters);
int Minutes(double seconds); // as TimeText shows them, for sums that add up
std::wstring TimeText(double seconds);
std::wstring Clock(winrt::Windows::Foundation::DateTime time); // as the user has set it in Windows

// What to do in words, its icon, and whether that is drawn the other way round.
struct Sign { std::wstring words; wchar_t const* icon; bool mirrored; };
Sign Turn(winrt::Cartograph::Maps::RouteStep const& s);
// Puts the icon into a control that shows one of the templates of ChromeXaml.h.
void ShowTurn(winrt::Windows::UI::Xaml::Controls::ContentControl const& icon, winrt::Windows::UI::Xaml::ResourceDictionary const& templates, winrt::Cartograph::Maps::RouteStep const& s);

// The numbers of a road, without the European ones: those stand beside a national one.
std::vector<std::wstring> Numbers(std::wstring_view ref);
// Where the way goes on from a step: its name, or for one without any what it is and where it leads, as in "Path to Hauptstraße".
// ends: the names of the stops and the destination. The numbers of the road are left to its signs.
std::wstring WayOn(std::vector<winrt::Cartograph::Maps::RouteStep> const& steps, size_t step, std::vector<std::wstring> const& ends);
std::wstring Direction(double heading); // "North"
enum class Road { Motorway, Federal, Other };
Road ClassOf(std::wstring_view number);
winrt::Windows::UI::Xaml::Controls::Border Shield(std::wstring const& number, double size = 12);
