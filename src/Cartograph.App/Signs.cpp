#include "Signs.h"
#include <algorithm>
#include <cmath>
#include <cwchar>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.UI.h>
#include <winrt/Windows.UI.Text.h>
#include <winrt/Windows.UI.Xaml.Media.h>

using namespace winrt;
using namespace Windows::UI::Xaml;
using namespace Windows::UI::Xaml::Controls;
using namespace Windows::UI::Xaml::Media;
using Windows::UI::Color;

double Meters(double lat0, double lon0, double lat1, double lon1)
{
	constexpr double k = 3.14159265358979 / 180;
	double const s = std::sin((lat1 - lat0) * k / 2), t = std::sin((lon1 - lon0) * k / 2);
	return 2 * 6371008.8 * std::asin(std::min(1.0, std::sqrt(s * s + std::cos(lat0 * k) * std::cos(lat1 * k) * t * t)));
}

void SetText(TextBlock const& block, std::wstring_view text) { if (std::wstring_view(block.Text()) != text) block.Text(hstring(text)); }

Style StyleOf(Grid const& root, wchar_t const* name) { return root.Resources().Lookup(box_value(name)).as<Style>(); }

std::wstring Clock(Windows::Foundation::DateTime time)
{
	FILETIME const utc = winrt::clock::to_file_time(time);
	SYSTEMTIME there{}, here{};
	FileTimeToSystemTime(&utc, &there);
	SystemTimeToTzSpecificLocalTime(nullptr, &there, &here);
	wchar_t text[8];
	swprintf_s(text, L"%02u:%02u", here.wHour, here.wMinute); // 24 hours, whatever the region says
	return text;
}

std::wstring Length(double meters)
{
	wchar_t text[40];
	if (meters < 1000) swprintf_s(text, L"%.0f m", meters);
	else swprintf_s(text, meters < 99950 ? L"%.1f km" : L"%.0f km", meters / 1000);
	return text;
}

int Minutes(double seconds) { return std::max(1, int(seconds / 60 + 0.5)); }

std::wstring TimeText(double seconds)
{
	int const minutes = Minutes(seconds);
	return minutes < 60 ? std::to_wstring(minutes) + L" min" : std::to_wstring(minutes / 60) + L" h " + std::to_wstring(minutes % 60) + L" min";
}

// What to do in words, its icon, and whether that is drawn the other way round.
Sign Turn(Cartograph::Maps::RouteStep const& s)
{
	using Cartograph::Maps::RouteTurn;
	switch (s.Turn)
	{
	case RouteTurn::Start: return { L"Start", L"TurnStart", false };
	case RouteTurn::SlightLeft: return { L"Slight left", L"TurnSlight", true };
	case RouteTurn::Left: return { L"Turn left", L"TurnRight", true };
	case RouteTurn::SharpLeft: return { L"Sharp left", L"TurnSharp", true };
	case RouteTurn::SlightRight: return { L"Slight right", L"TurnSlight", false };
	case RouteTurn::Right: return { L"Turn right", L"TurnRight", false };
	case RouteTurn::SharpRight: return { L"Sharp right", L"TurnSharp", false };
	case RouteTurn::RampLeft: return { L"Take ramp left", L"TurnRamp", true };
	case RouteTurn::RampRight: return { L"Take ramp right", L"TurnRamp", false };
	case RouteTurn::Merge: return { L"Merge", L"TurnMerge", false };
	case RouteTurn::Back: return { L"U-turn", L"TurnBack", true };
	case RouteTurn::Roundabout: return { s.Exit > 0 ? L"Roundabout, exit " + std::to_wstring(s.Exit) : L"Roundabout", L"TurnRound", false };
	case RouteTurn::Ferry: return { L"Ferry", L"TurnFerry", false };
	case RouteTurn::Stop: return { L"Stop", L"TurnStop", false };
	case RouteTurn::Arrive: return { L"Destination", L"TurnArrive", false };
	default: return { L"Continue straight", L"TurnStraight", false };
	}
}

// The numbers of a road, without the European ones: those stand beside a national one.
std::vector<std::wstring> Numbers(std::wstring_view ref)
{
	std::vector<std::wstring> numbers;
	while (!ref.empty())
	{
		auto const end = std::min(ref.find(L';'), ref.size());
		auto one = ref.substr(0, end);
		while (!one.empty() && one.front() == L' ') one.remove_prefix(1);
		if (!one.empty() && one.front() != L'E') numbers.emplace_back(one);
		ref.remove_prefix(std::min(end + 1, ref.size()));
	}
	return numbers;
}

std::wstring WayOn(std::vector<Cartograph::Maps::RouteStep> const& steps, size_t step, std::vector<std::wstring> const& ends)
{
	using Cartograph::Maps::RouteTurn;
	using Cartograph::Maps::WayKind;
	auto const end = [&](size_t i) {
		if (ends.empty()) return std::wstring();
		if (steps[i].Turn == RouteTurn::Arrive) return ends.back();
		auto const stops = std::count_if(steps.begin(), steps.begin() + i, [](auto const& s) { return s.Turn == RouteTurn::Stop; });
		return ends[std::min<size_t>(stops, ends.size() - 1)];
	};
	auto const isEnd = [&](size_t i) { return steps[i].Turn == RouteTurn::Arrive || steps[i].Turn == RouteTurn::Stop; };
	auto const& s = steps[step];
	if (isEnd(step)) return end(step);
	if (!s.Road.empty()) return std::wstring(s.Road);
	if (!s.Toward.empty()) return std::wstring(s.Toward);
	if (!s.Ref.empty()) return {};
	std::wstring way = s.Way == WayKind::Service ? L"Service road" : s.Way == WayKind::Track ? L"Track" : s.Way == WayKind::Path ? L"Path" : s.Way == WayKind::Steps ? L"Steps" : s.Way == WayKind::Ferry ? L"Ferry" : L"Road";
	for (size_t i = step + 1; i < steps.size(); ++i)
	{
		auto const numbers = Numbers(steps[i].Ref);
		auto const to = isEnd(i) ? end(i) : !steps[i].Road.empty() ? std::wstring(steps[i].Road) : numbers.empty() ? std::wstring() : numbers.front();
		if (!to.empty()) return way + L" to " + to;
		if (isEnd(i)) break;
	}
	return way;
}

std::wstring Direction(double heading)
{
	static constexpr wchar_t const* names[]{ L"North", L"Northeast", L"East", L"Southeast", L"South", L"Southwest", L"West", L"Northwest" };
	return names[(static_cast<int>(std::floor(heading / 45 + 0.5)) % 8 + 8) % 8];
}

Road ClassOf(std::wstring_view number) { return number.starts_with(L'A') ? Road::Motorway : number.starts_with(L'B') ? Road::Federal : Road::Other; }

// A road number as on its signs.
Border Shield(std::wstring const& number, double size)
{
	auto const road = ClassOf(number);
	Border shield;
	TextBlock text;
	text.Text(number);
	text.FontSize(size);
	text.FontWeight(Windows::UI::Text::FontWeights::Bold());
	text.Foreground(SolidColorBrush(road == Road::Motorway ? Windows::UI::Colors::White() : Windows::UI::Colors::Black()));
	shield.Child(text);
	shield.Background(SolidColorBrush(road == Road::Motorway ? Color{ 255, 0, 82, 165 } : road == Road::Federal ? Color{ 255, 250, 200, 0 } : Windows::UI::Colors::White()));
	shield.BorderBrush(SolidColorBrush(road == Road::Motorway ? Windows::UI::Colors::White() : Windows::UI::Colors::Black()));
	shield.BorderThickness({ 1, 1, 1, 1 });
	shield.CornerRadius({ 3, 3, 3, 3 });
	shield.Padding({ 5, 0, 5, 1 });
	shield.Margin({ 0, 0, 6, 0 });
	shield.VerticalAlignment(VerticalAlignment::Center);
	return shield;
}

void ShowTurn(ContentControl const& icon, ResourceDictionary const& templates, Cartograph::Maps::RouteStep const& s)
{
	auto const sign = Turn(s);
	icon.Template(templates.Lookup(box_value(sign.icon)).as<ControlTemplate>());
	if (s.Turn == Cartograph::Maps::RouteTurn::Roundabout && s.Exit > 0) icon.Content(box_value(to_hstring(s.Exit)));
	else icon.Content(nullptr);
	icon.Tag(box_value(std::clamp(s.Bend, -150.0, 150.0))); // where a roundabout is left
	ScaleTransform mirror;
	mirror.ScaleX(sign.mirrored ? -1 : 1);
	icon.RenderTransformOrigin({ 0.5f, 0.5f });
	icon.RenderTransform(mirror);
}
