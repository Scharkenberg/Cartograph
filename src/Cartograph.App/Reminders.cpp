#include "Reminders.h"
#include "CrashLog.h"
#include "Kinds.h"
#include <algorithm>
#include <vector>
#include <winrt/Windows.Data.Xml.Dom.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Globalization.DateTimeFormatting.h>
#include <winrt/Windows.UI.Notifications.h>

using namespace winrt;
using namespace Cartograph::Maps;
using namespace Windows::UI::Notifications;
using Windows::Foundation::DateTime;

namespace
{
	std::wstring Clock(DateTime time) { return std::wstring(Windows::Globalization::DateTimeFormatting::DateTimeFormatter::ShortTime().Format(time)); }

	// "11 to Pillnitz, 14:32, Platform 1"
	std::wstring Ride(ConnectionLeg const& leg)
	{
		auto const platform = PlatformText(leg.By, leg.From.Platform);
		return std::wstring(leg.Line) + L" to " + std::wstring(leg.Toward) + L", " + Clock(leg.From.Leaves) + (platform.empty() ? L"" : L", ") + platform;
	}
}

void ForgetReminders()
{
	try
	{
		auto const notifier = ToastNotificationManager::CreateToastNotifier();
		for (auto const& one : notifier.GetScheduledToastNotifications()) notifier.RemoveFromSchedule(one);
	}
	catch (hresult_error const& e) { crashlog::Write(L"reminders: not removed, " + std::wstring(e.message())); }
}

bool Remind(Connection const& trip)
{
	ForgetReminders();
	try
	{
		auto const notifier = ToastNotificationManager::CreateToastNotifier();
		if (notifier.Setting() != NotificationSetting::Enabled) { crashlog::Write(L"reminders: switched off, setting " + std::to_wstring(int(notifier.Setting()))); return false; }
		int count = 0;
		auto const add = [&](DateTime at, std::wstring const& title, std::wstring const& text)
		{
			if (at <= winrt::clock::now()) return;
			auto const toast = ToastNotificationManager::GetTemplateContent(ToastTemplateType::ToastText02);
			auto const lines = toast.GetElementsByTagName(L"text");
			lines.Item(0).InnerText(title);
			lines.Item(1).InnerText(text);
			ScheduledToastNotification const one(toast, at);
			one.Tag(to_hstring(count++));
			notifier.AddToSchedule(one);
		};
		std::vector<ConnectionLeg> rides;
		for (auto const& leg : trip.Legs()) if (leg.By != Vehicle::Walk) rides.push_back(leg);
		for (size_t i = 0; i < rides.size(); ++i)
		{
			auto const& ride = rides[i];
			bool const walk = trip.Leaves() < ride.From.Leaves;
			if (!i) add(trip.Leaves() - std::chrono::minutes(walk ? 2 : 5), walk ? L"Leave at " + Clock(trip.Leaves()) : std::wstring(ride.From.Name), (walk ? std::wstring(ride.From.Name) + L", " : std::wstring()) + Ride(ride));
			auto const at = std::max<DateTime>(ride.From.Leaves + std::chrono::seconds(30), ride.To.Arrives - std::chrono::minutes(2));
			bool const last = i + 1 == rides.size();
			add(at, (last ? L"Get off at " : L"Change at ") + std::wstring(ride.To.Name) + L", " + Clock(ride.To.Arrives), last ? L"" : Ride(rides[i + 1]));
		}
		crashlog::Write(L"reminders: " + std::to_wstring(count) + L" set");
		return true;
	}
	catch (hresult_error const& e) { crashlog::Write(L"reminders: refused, " + std::wstring(e.message())); return false; }
}
