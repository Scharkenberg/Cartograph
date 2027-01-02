#include "RouteOptions.h"
#include <algorithm>
#include <memory>
#include <string>
#include <vector>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Storage.h>
#include <winrt/Windows.UI.Xaml.Automation.h>
#include <winrt/Windows.UI.Xaml.Controls.Primitives.h>
#include <winrt/Windows.UI.Xaml.Media.h>

using namespace winrt;
using namespace Windows::UI::Xaml;
using namespace Windows::UI::Xaml::Controls;
using Cartograph::Maps::RoadTraits;
using Cartograph::Maps::RouteMode;
using Cartograph::Maps::RouteOptions;

namespace
{
	constexpr Trait Traits[]{
		{ RoadTraits::Tolls, L"KindMoney", L"Tolls" }, { RoadTraits::Motorways, L"KindRoad", L"Motorways" }, { RoadTraits::BusyRoads, L"RoadBusy", L"Traffic" }, { RoadTraits::Steps, L"RoadSteps", L"Steps" },
		{ RoadTraits::Ferries, L"RoadFerry", L"Ferries" }, { RoadTraits::Unpaved, L"RoadUnpaved", L"Unpaved" }, { RoadTraits::Cobbles, L"RoadCobbles", L"Cobbles" }, { RoadTraits::Steep, L"RoadSteep", L"Steep" } };
	constexpr double Slopes[]{ 3, 4, 5, 6, 8, 10, 12, 15, 20, 0 }; // percent, for the steps of the sliders; the last: any
	constexpr int AnySlope = int(std::size(Slopes)) - 1;

	auto Settings() { return Windows::Storage::ApplicationData::Current().LocalSettings().Values(); }
	hstring SettingOf(RouteMode mode) { return L"avoid" + to_hstring(static_cast<int32_t>(mode)); }

	RoadTraits Offered(RouteMode mode)
	{
		auto const all = RoadTraits::Ferries | RoadTraits::Unpaved;
		return mode == RouteMode::Car ? all | RoadTraits::Tolls | RoadTraits::Motorways : mode == RouteMode::Bike ? all | RoadTraits::BusyRoads | RoadTraits::Cobbles : all | RoadTraits::Steps;
	}
}

RouteOptions DefaultOptions(RouteMode mode)
{
	auto const all = static_cast<uint32_t>(unbox_value_or<int32_t>(Settings().TryLookup(SettingOf(mode)), 0));
	return { static_cast<RoadTraits>(all & 127), double(all >> 8 & 127), double(all >> 16 & 127) };
}

void KeepOptions(RouteMode mode, RouteOptions const& o)
{
	Settings().Insert(SettingOf(mode), box_value(static_cast<int32_t>(static_cast<uint32_t>(o.Avoid) | uint32_t(o.MaxClimb) << 8 | uint32_t(o.MaxDescent) << 16)));
}

bool IsAny(RouteOptions const& o) { return o.Avoid != RoadTraits::None || o.MaxClimb > 0 || o.MaxDescent > 0; }

std::vector<Trait> TraitsOf(RoadTraits traits)
{
	std::vector<Trait> found;
	for (auto const& t : Traits) if ((traits & t.is) != RoadTraits::None) found.push_back(t);
	return found;
}

void ShowOptions(StackPanel const& panel, ResourceDictionary const& look, RouteMode mode, RouteOptions const& options, std::function<void(RouteOptions const&)> changed)
{
	panel.Children().Clear();
	auto const now = std::make_shared<RouteOptions>(options);
	Grid switches;
	for (auto const& t : TraitsOf(Offered(mode)))
	{
		ColumnDefinition column;
		switches.ColumnDefinitions().Append(column);
		Primitives::ToggleButton button;
		button.Style(look.Lookup(box_value(L"Avoid")).as<Windows::UI::Xaml::Style>());
		button.Tag(look.Lookup(box_value(t.icon)));
		button.Content(box_value(t.word));
		button.IsChecked((options.Avoid & t.is) != RoadTraits::None);
		auto const name = L"Avoid: " + hstring(t.word);
		Automation::AutomationProperties::SetName(button, name);
		ToolTipService::SetToolTip(button, box_value(name));
		button.Click([now, changed, is = t.is](Windows::Foundation::IInspectable const& sender, auto&&) {
			bool const on = sender.as<Primitives::ToggleButton>().IsChecked().Value();
			now->Avoid = on ? now->Avoid | is : static_cast<RoadTraits>(static_cast<uint32_t>(now->Avoid) & ~static_cast<uint32_t>(is));
			changed(*now);
		});
		Grid::SetColumn(button, static_cast<int32_t>(switches.ColumnDefinitions().Size()) - 1);
		switches.Children().Append(button);
	}
	panel.Children().Append(switches);

	for (bool const up : { true, false })
	{
		Grid row;
		row.Height(38);
		row.Margin({ 16, 0, 16, 0 });
		ColumnDefinition sign, text, rest;
		sign.Width(GridLengthHelper::FromPixels(32));
		text.Width(GridLengthHelper::FromPixels(64));
		for (auto const& c : { sign, text, rest }) row.ColumnDefinitions().Append(c);
		ContentControl icon;
		icon.Template(look.Lookup(box_value(up ? L"RoadSteep" : L"RoadFalls")).as<ControlTemplate>());
		icon.IsTabStop(false);
		icon.VerticalAlignment(VerticalAlignment::Center);
		TextBlock limit;
		limit.FontSize(14);
		limit.VerticalAlignment(VerticalAlignment::Center);
		auto const write = [limit](int step) { limit.Text(step == AnySlope ? L"Any" : L"\u2264 " + to_hstring(int(Slopes[step])) + L" %"); };
		double const most = up ? options.MaxClimb : options.MaxDescent;
		int step = AnySlope;
		for (int i = AnySlope; i--;) if (most > 0 && most <= Slopes[i]) step = i;
		Slider slider;
		slider.Minimum(0);
		slider.Maximum(AnySlope);
		slider.StepFrequency(1);
		slider.IsThumbToolTipEnabled(false);
		slider.Value(step);
		slider.VerticalAlignment(VerticalAlignment::Center);
		auto const name = up ? L"Steepest climb" : L"Steepest descent";
		Automation::AutomationProperties::SetName(slider, name);
		ToolTipService::SetToolTip(icon, box_value(name));
		write(step);
		slider.ValueChanged([now, changed, write, up](auto&&, Primitives::RangeBaseValueChangedEventArgs const& e) {
			int const step = std::clamp(int(e.NewValue() + 0.5), 0, AnySlope);
			write(step);
			(up ? now->MaxClimb : now->MaxDescent) = Slopes[step];
			changed(*now);
		});
		Grid::SetColumn(limit, 1);
		Grid::SetColumn(slider, 2);
		for (UIElement const& e : { icon.as<UIElement>(), limit.as<UIElement>(), slider.as<UIElement>() }) row.Children().Append(e);
		panel.Children().Append(row);
	}
}
