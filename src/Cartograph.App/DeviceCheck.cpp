#include "DeviceCheck.h"
#include "CrashLog.h"
#include <winrt/Windows.ApplicationModel.Background.h>
#include <winrt/Windows.Devices.Enumeration.h>
#include <winrt/Windows.Devices.Input.h>
#include <winrt/Windows.Devices.Sensors.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Graphics.Display.h>
#include <winrt/Windows.Media.Devices.h>
#include <winrt/Windows.Media.SpeechSynthesis.h>
#include <winrt/Windows.Networking.Connectivity.h>
#include <winrt/Windows.System.h>
#include <winrt/Windows.System.Power.h>
#include <winrt/Windows.UI.Notifications.h>
#include <winrt/Windows.UI.Xaml.h>

using namespace winrt;
using namespace Windows::Devices::Sensors;
using namespace Windows::Foundation;

namespace
{
	std::wstring Number(double v) { wchar_t text[32]; swprintf_s(text, L"%.4g", v); return text; }

	// One line for each, also when it fails or takes long. If one never answers, the log ends with the line before it.
	template <class F> void Check(wchar_t const* name, F const& ask)
	{
		auto const start = GetTickCount64();
		std::wstring answer;
		try { answer = ask(); }
		catch (hresult_error const& e) { wchar_t code[32]; swprintf_s(code, L"error 0x%08X", static_cast<uint32_t>(e.code())); answer = code; }
		auto const took = GetTickCount64() - start;
		crashlog::Write(std::wstring(L"device: ") + name + L": " + answer + (took > 200 ? L", took " + std::to_wstring(took) + L" ms" : L""));
	}

	template <class T> void CheckSensor(wchar_t const* name)
	{
		Check(name, [] { return std::wstring(T::GetDefault() ? L"yes" : L"missing"); });
	}

	fire_and_forget CheckRest(std::function<void()> done)
	{
		co_await resume_background();
		CheckSensor<Compass>(L"compass");
		CheckSensor<Accelerometer>(L"accelerometer");
		CheckSensor<Gyrometer>(L"gyrometer");
		CheckSensor<OrientationSensor>(L"orientation sensor");
		CheckSensor<SimpleOrientationSensor>(L"upright or sideways");
		CheckSensor<LightSensor>(L"light sensor");
		CheckSensor<Barometer>(L"barometer");
		Check(L"access to the location", [] {
			using namespace Windows::Devices::Enumeration;
			auto const s = DeviceAccessInformation::CreateFromDeviceClass(DeviceClass::Location).CurrentStatus();
			return std::wstring(s == DeviceAccessStatus::Allowed ? L"allowed" : s == DeviceAccessStatus::Unspecified ? L"not asked yet" : L"refused");
		});
		Check(L"connection", [] {
			using namespace Windows::Networking::Connectivity;
			auto const p = NetworkInformation::GetInternetConnectionProfile();
			if (!p) return std::wstring(L"missing");
			auto const adapter = p.NetworkAdapter();
			return L"level " + std::to_wstring(static_cast<int>(p.GetNetworkConnectivityLevel())) + L" of 3, cost " + std::to_wstring(static_cast<int>(p.GetConnectionCost().NetworkCostType()))
				+ L" (0 unknown, 1 free), kind " + (adapter ? std::to_wstring(adapter.IanaInterfaceType()) : L"missing") + L" (6 cable, 71 Wi-Fi, 243 mobile)";
		});
		Check(L"battery", [] {
			using namespace Windows::System::Power;
			return PowerManager::BatteryStatus() == BatteryStatus::NotPresent ? std::wstring(L"missing")
				: std::to_wstring(PowerManager::RemainingChargePercent()) + L" %, battery saver " + std::to_wstring(static_cast<int>(PowerManager::EnergySaverStatus())) + L" (0 never, 1 off, 2 on)";
		});
		Check(L"memory", [] {
			using Windows::System::MemoryManager;
			return std::to_wstring(MemoryManager::AppMemoryUsage() >> 20) + L" of " + std::to_wstring(MemoryManager::AppMemoryUsageLimit() >> 20) + L" MB, level " + std::to_wstring(static_cast<int>(MemoryManager::AppMemoryUsageLevel())) + L" (0 low, 1 medium, 2 high)";
		});
		Check(L"work in the background", [] {
			return std::to_wstring(static_cast<int>(Windows::ApplicationModel::Background::BackgroundExecutionManager::GetAccessStatus())) + L" (0 not asked yet, 1, 2, 4 and 5 allowed, 3, 6 and 7 denied)";
		});
		Check(L"notifications", [] {
			return std::to_wstring(static_cast<int>(Windows::UI::Notifications::ToastNotificationManager::CreateToastNotifier().Setting())) + L" (0 on, 1 to 4 off)";
		});
		Check(L"sound", [] {
			using namespace Windows::Media::Devices;
			return std::wstring(MediaDevice::GetDefaultAudioRenderId(AudioDeviceRole::Default).empty() ? L"missing" : L"yes");
		});
		Check(L"voices", [] {
			std::wstring all;
			for (auto const& v : Windows::Media::SpeechSynthesis::SpeechSynthesizer::AllVoices()) all += std::wstring(all.empty() ? L"" : L", ") + std::wstring(v.Language());
			return all.empty() ? std::wstring(L"missing") : all;
		});
		for (wchar_t const* const link : { L"https://example.org", L"tel:1", L"mailto:a@example.org" }) // places have these
			Check(link, [link] {
				using namespace Windows::System;
				auto const asked = Launcher::QueryUriSupportAsync(Uri(link), LaunchQuerySupportType::Uri);
				if (asked.wait_for(std::chrono::seconds(3)) != AsyncStatus::Completed) return std::wstring(L"failed to answer");
				return std::wstring(asked.GetResults() == LaunchQuerySupportStatus::Available ? L"opens" : L"no app, missing");
			});
		crashlog::Write(L"device: checked");
		done();
	}
}

void CheckDevice(std::function<void()> done)
{
	static bool checked;
	if (std::exchange(checked, true)) return;
	Check(L"screen", [] {
		using namespace Windows::Graphics::Display;
		auto const d = DisplayInformation::GetForCurrentView();
		auto const size = Windows::UI::Xaml::Window::Current().Bounds();
		return Number(size.Width) + L" x " + Number(size.Height) + L" at " + Number(d.RawPixelsPerViewPixel()) + L", " + Number(d.RawDpiX()) + L" x " + Number(d.RawDpiY())
			+ L" dots an inch, built " + std::to_wstring(static_cast<int>(d.NativeOrientation())) + L", held " + std::to_wstring(static_cast<int>(d.CurrentOrientation())) + L" (1 wide, 2 upright, 4 and 8 the other way round)";
	});
	Check(L"touch", [] {
		Windows::Devices::Input::TouchCapabilities const touch;
		return touch.TouchPresent() ? std::to_wstring(touch.Contacts()) + L" fingers" : std::wstring(L"missing");
	});
	CheckRest(std::move(done));
}
