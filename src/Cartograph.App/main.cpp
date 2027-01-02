// The app around the map control: its start, the user's CARTO key and the page with the log. Chrome.h has all that lies on the map.
// Launch arguments, for tests: "basic" draws as on the oldest phones, "light" and "dark" set the look, "log" puts the
// diagnostics in the log, "map" shows the map even after a crash, "crash" crashes,
// "view=latitude,longitude,zoom,bearing,pitch" opens there, "offline=south,west,north,east" loads that region,
// "region=dresden" installs that ready-made one,
// "size=width,height", "settings", "showlog", "area", "show=kind", "find=text", "pick" and "here=latitude,longitude,accuracy,heading" see PrepareTest.
#include "Chrome.h"
#include "CrashLog.h"
#include "DeviceCheck.h"
#include "Kinds.h"
#include "LogPage.h"
#include <unknwn.h>
#include <winrt/Cartograph.Maps.h>
#include <winrt/Windows.ApplicationModel.Activation.h>
#include <winrt/Windows.ApplicationModel.DataTransfer.h>
#include <winrt/Windows.ApplicationModel.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Security.Credentials.h>
#include <winrt/Windows.Security.ExchangeActiveSyncProvisioning.h>
#include <winrt/Windows.Storage.h>
#include <winrt/Windows.Storage.Pickers.h>
#include <winrt/Windows.System.h>
#include <winrt/Windows.System.Profile.h>
#include <winrt/Windows.UI.h>
#include <winrt/Windows.UI.Core.h>
#include <winrt/Windows.UI.ViewManagement.h>
#include <winrt/Windows.UI.Xaml.h>
#include <winrt/Windows.UI.Xaml.Automation.Peers.h>
#include <winrt/Windows.UI.Xaml.Automation.Provider.h>
#include <winrt/Windows.UI.Xaml.Controls.h>
#include <winrt/Windows.UI.Xaml.Controls.Primitives.h>
#include <winrt/Windows.UI.Xaml.Input.h>
#include <winrt/Windows.UI.Xaml.Media.h>
#include <algorithm>
#include <cwchar>
#include <memory>
#include <sstream>
#include <string>

using namespace winrt;
using namespace Windows::UI::Xaml;
using namespace Windows::UI::Xaml::Controls;
using Windows::Security::Credentials::PasswordCredential;
using Windows::Security::Credentials::PasswordVault;

constexpr wchar_t CartoVault[] = L"CARTO", PriceVault[] = L"Tankerkoenig";

hstring ReadKey(wchar_t const* vault)
{
	try
	{
		// Retrieve would raise an error when there is none yet.
		for (auto const& entry : PasswordVault().RetrieveAll())
		{
			if (entry.Resource() != vault) continue;
			entry.RetrievePassword();
			return entry.Password();
		}
	}
	catch (hresult_error const&) {} // already in the log
	return {};
}

void SaveKey(wchar_t const* name, hstring const& key)
{
	PasswordVault const vault;
	for (auto const& saved : vault.RetrieveAll()) if (saved.Resource() == name) vault.Remove(saved); // Retrieve fails when there is none
	if (!key.empty()) vault.Add(PasswordCredential(name, L"key", key));
}

struct App : ApplicationT<App>
{
	Cartograph::Maps::MapView map{ nullptr };
	std::unique_ptr<Chrome> chrome;
	std::unique_ptr<LogPage> logPage;
	std::wstring arguments;

	App()
	{
		UnhandledException([](auto&&, UnhandledExceptionEventArgs const& e) {
			wchar_t code[16];
			swprintf_s(code, L"0x%08X ", static_cast<uint32_t>(e.Exception()));
			crashlog::Write(L"CRASH: unhandled " + (code + std::wstring(e.Message())));
		});
		Suspending([this](auto&&, auto&&) {
			if (chrome) chrome->SaveView();
			crashlog::InFront(false);
		});
		Resuming([](auto&&, auto&&) { crashlog::InFront(true); });
	}

	bool Has(wchar_t const* word) const { return arguments.find(word) != arguments.npos; }

	void OnLaunched(Windows::ApplicationModel::Activation::LaunchActivatedEventArgs const& e)
	{
		// A place's tile on Start carries a link, which stays out of the log as well.
		bool const link = e.Arguments().starts_with(L"geo:");
		if (Window::Current().Content()) Window::Current().Activate();
		else Begin(link ? L"" : e.Arguments());
		if (link) Open(e.Arguments());
	}

	// A link from another app. What it says stays out of the log.
	void OnActivated(Windows::ApplicationModel::Activation::IActivatedEventArgs const& e)
	{
		if (!Window::Current().Content()) Begin(L"");
		else Window::Current().Activate();
		if (e.Kind() == Windows::ApplicationModel::Activation::ActivationKind::Protocol) Open(e.as<Windows::ApplicationModel::Activation::IProtocolActivatedEventArgs>().Uri().RawUri());
	}

	void Open(hstring const& link)
	{
		if (!chrome) return;
		Window::Current().Content(chrome->Root());
		chrome->OpenLink(std::wstring(link));
	}

	void OnFileActivated(Windows::ApplicationModel::Activation::FileActivatedEventArgs const& e)
	{
		if (!Window::Current().Content()) Begin(L"");
		else Window::Current().Activate();
		if (!chrome) return;
		Window::Current().Content(chrome->Root());
		if (auto const file = e.Files().GetAt(0).try_as<Windows::Storage::StorageFile>()) chrome->MyTracks().Open(file);
	}

	void Begin(hstring const& text)
	{
		arguments = text;
		crashlog::Write(L"app: launched at " + crashlog::Runs()[0] + L" " + arguments);
		Describe();
		// After a crash the log comes first, so that the map cannot end the app again before it was read.
		if (crashlog::Runs().size() > 1 && !Has(L"map") && crashlog::EndedBadly(crashlog::Read(1))) ShowLog(1);
		else ShowMap();
		Window::Current().Activate();
		crashlog::Write(L"app: window active");
		Windows::UI::Core::SystemNavigationManager::GetForCurrentView().BackRequested([this](auto&&, Windows::UI::Core::BackRequestedEventArgs const& back) { GoBack(back); });
		if (Has(L"size=") || Has(L"settings") || Has(L"showlog") || Has(L"layers") || Has(L" area") || Has(L"show=") || Has(L"find=") || Has(L"here=") || Has(L"track") || Has(L"link=") || Has(L"turning")) PrepareTest();
	}

	static void Describe()
	{
		try
		{
			using namespace Windows::System::Profile;
			auto const system = AnalyticsInfo::VersionInfo();
			uint64_t const v = std::wcstoull(system.DeviceFamilyVersion().c_str(), nullptr, 10);
			auto const id = Windows::ApplicationModel::Package::Current().Id();
			auto const own = id.Version();
			Windows::Security::ExchangeActiveSyncProvisioning::EasClientDeviceInformation const device;
			wchar_t line[400];
			swprintf_s(line, L"app: Cartograph %u.%u.%u, package for %ls; %ls %llu.%llu.%llu.%llu on %.60ls %.60ls; %llu MB memory, the app uses %llu of the %llu MB allowed", own.Major, own.Minor, own.Build,
				id.Architecture() == Windows::System::ProcessorArchitecture::Arm ? L"ARM32" : id.Architecture() == Windows::System::ProcessorArchitecture::X64 ? L"x64" : id.Architecture() == Windows::System::ProcessorArchitecture::X86 ? L"x86" : L"ARM64",
				system.DeviceFamily().c_str(), v >> 48, v >> 32 & 0xFFFF, v >> 16 & 0xFFFF, v & 0xFFFF, device.SystemManufacturer().c_str(), device.SystemProductName().c_str(),
				crashlog::InstalledMemory(), Windows::System::MemoryManager::AppMemoryUsage() >> 20, Windows::System::MemoryManager::AppMemoryUsageLimit() >> 20);
			crashlog::Write(line);
		}
		catch (hresult_error const&) {} // already in the log
	}

	void ShowMap()
	{
		try { MakeMap(); }
		catch (hresult_error const& e)
		{
			crashlog::Write(L"app: the map could not be made: " + std::wstring(e.message()));
			ShowLog(0);
		}
	}

	void ShowLog(size_t run)
	{
		logPage = std::make_unique<LogPage>(run, chrome ? chrome->Root().RequestedTheme() == ElementTheme::Dark : Chrome::WantsDark(), [this] {
			if (chrome) Window::Current().Content(chrome->Root());
			else ShowMap();
		});
		Window::Current().Content(logPage->Root());
		if (!run) CheckDevice([this, dispatcher = Window::Current().Dispatcher()] { dispatcher.RunAsync(Windows::UI::Core::CoreDispatcherPriority::Low, [this] { logPage->Renew(); }); });
	}

	void MakeMap()
	{
		crashlog::Write(L"app: making the map");
		Cartograph::Maps::MapView::Logged([](auto&&, hstring const& line) { crashlog::Write(line); });
		map = Cartograph::Maps::MapView();
		map.UseBasicGraphics(Has(L"basic"));
		map.CartoKey(ReadKey(CartoVault));
		View v{ 51.0504, 13.7373, 13.5, 0, 0 };
		if (auto const at = arguments.find(L"view="); at != arguments.npos)
			swscanf_s(arguments.c_str() + at, L"view=%lf,%lf,%lf,%lf,%lf", &v.latitude, &v.longitude, &v.zoom, &v.bearing, &v.pitch);
		else Chrome::LastView(v);
		map.SetView(v.latitude, v.longitude, v.zoom, v.bearing, v.pitch);
		double south, west, north, east;
		if (auto const at = arguments.find(L"offline="); at != arguments.npos && swscanf_s(arguments.c_str() + at, L"offline=%lf,%lf,%lf,%lf", &south, &west, &north, &east) == 4)
			map.DownloadRegionAsync(L"Test", south, west, north, east);
		wchar_t id[32]{};
		if (auto const at = arguments.find(L"region="); at != arguments.npos && swscanf_s(arguments.c_str() + at, L"region=%31ls", id, unsigned(std::size(id))) == 1) map.InstallRegionAsync(id);

		chrome = std::make_unique<Chrome>(map, Has(L"log"));
		chrome->showLog = [this] { ShowLog(0); };
		chrome->askForKey = [this] { AskForKey(false); };
		chrome->askForPriceKey = [this] { AskForKey(true); };
		wchar_t answer[16]{};
		if (auto const at = arguments.find(L"prices="); at != arguments.npos && swscanf_s(arguments.c_str() + at, L"prices=%15ls", answer, unsigned(std::size(answer))) == 1) // "fine", "closed", "refused", "limit" or "offline", without asking Tankerkönig
		{
			chrome->Pretend(answer);
			chrome->SetPriceKey(L"none", false);
		}
		else chrome->SetPriceKey(ReadKey(PriceVault), false);
		unsigned fuels = 0;
		if (auto const at = arguments.find(L"fuels="); at != arguments.npos && swscanf_s(arguments.c_str() + at, L"fuels=%u", &fuels) == 1) chrome->UseFuels(fuels);
		if (Has(L"light")) chrome->SetLook(Chrome::Look::Light, false);
		if (Has(L"dark")) chrome->SetLook(Chrome::Look::Dark, false);
		if (Has(L"black")) chrome->SetBlack(true);
		if (Has(L"everything")) map.Layers(static_cast<Cartograph::Maps::MapLayers>(0xFFFF));
		if (Has(L"blur")) chrome->BlurAlways();
		int step = 0;
		if (auto const at = arguments.find(L"glass="); at != arguments.npos && swscanf_s(arguments.c_str() + at, L"glass=%d", &step) == 1) chrome->SetGlass(std::clamp(step, 0, 2));
		Window::Current().Content(chrome->Root());
		if (Has(L"crash")) *reinterpret_cast<int volatile*>(8) = 1; // for the test of the log
	}

	// For tests: "size=width,height" makes the window as small as a phone, "everything" shows all kinds of places, "settings" and "area" open those,
	// "show=food" presses that chip, "fuels=4" chooses diesel (Prices.h), "here" stands in for the sensors, "turning" turns the map for ten seconds, "blur" blurs below the panels even where it is slow, "glass=2" makes them as clear as they get, and "find" searches once the map has come
	// and "pick" takes the first that was found; "from=latitude,longitude" then finds the way to it,
	// by "bike", on "foot" or by public "transit" ("timetable": without the network; "trip": with its legs, or the first ride from a spot that is a "stop"), "along" the food along that way ("wider": up to a longer detour), and "drive=meters" simulates it from there on, "preview" shows its turns. "later=hours" leaves then, or arrives by then ("arriveby").
	fire_and_forget PrepareTest()
	{
		auto const dispatcher = Window::Current().Dispatcher();
		co_await resume_after(std::chrono::milliseconds(700));
		co_await resume_foreground(dispatcher);
		float width, height;
		if (auto const at = arguments.find(L"size="); at != arguments.npos && swscanf_s(arguments.c_str() + at, L"size=%f,%f", &width, &height) == 2)
		{
			auto const view = Windows::UI::ViewManagement::ApplicationView::GetForCurrentView();
			view.SetPreferredMinSize({ 320, 320 });
			crashlog::Write(view.TryResizeView({ width, height }) ? L"app: resized" : L"app: not resized");
		}
		if (!chrome) co_return;
		if (Has(L"settings")) chrome->ShowSettings(true);
		if (Has(L"timetable")) map.UsesLiveTransport(false);
		if (auto const at = arguments.find(L"link="); at != arguments.npos) Open(hstring(arguments.substr(at + 5, arguments.find(L' ', at) - at - 5))); // as from another app
		if (Has(L"opened")) chrome->OpenRegion(1);
		if (Has(L"showlog")) ShowLog(0);
		if (Has(L"turning")) // what a moving map costs; "stats" in the log tell it
		{
			co_await resume_after(std::chrono::seconds(4));
			for (int i = 0; i < 600; ++i)
			{
				co_await resume_after(std::chrono::milliseconds(15));
				co_await resume_foreground(dispatcher);
				map.SetView(map.Latitude(), map.Longitude(), map.Zoom(), i * 0.3, 0);
			}
		}
		if (Has(L"layers")) chrome->ShowLayers();
		if (Has(L" area")) chrome->ChooseArea();
		if (Has(L"track")) // a made-up walk along the Elbe; "track=stop" ends it, "track=back" goes back on it
		{
			chrome->MyTracks().entered();
			chrome->MyTracks().Record();
			for (int i = 0; i < 300; ++i) chrome->MyTracks().Moved(51.0535 + 0.004 * std::sin(i / 40.0), 13.7300 + i * 0.0001, 5, 110 + 25 * std::sin(i / 50.0));
			if (Has(L"track=stop")) chrome->MyTracks().Stop();
			if (Has(L"track=back")) // from its end a part of the way back
			{
				chrome->MyTracks().Stop();
				chrome->MyTracks().Moved(51.0535 + 0.004 * std::sin(5.0), 13.75, 5, 110);
			}
		}
		using Cartograph::Maps::Highlight;
		for (auto const& c : Categories())
		{
			std::wstring word = L"show=" + std::wstring(c.word);
			word[5] = static_cast<wchar_t>(word[5] + 32);
			if (Has(word.c_str())) chrome->Highlight(c.is);
		}
		double latitude, longitude, accuracy, heading;
		if (auto const at = arguments.find(L"here="); at != arguments.npos && swscanf_s(arguments.c_str() + at, L"here=%lf,%lf,%lf,%lf", &latitude, &longitude, &accuracy, &heading) == 4)
		{
			map.ShowLocation(latitude, longitude, accuracy);
			map.Heading(heading);
		}
		if (auto const at = arguments.find(L"find="); at != arguments.npos)
		{
			co_await resume_after(std::chrono::seconds(4));
			co_await resume_foreground(dispatcher);
			chrome->Search(arguments.substr(at + 5, arguments.find(L' ', at) - at - 5));
			co_await resume_after(std::chrono::seconds(1));
			co_await resume_foreground(dispatcher);
			if (auto const number = arguments.find(L"number="); number != arguments.npos)
			{
				chrome->PickNumber(arguments.substr(number + 7, arguments.find(L' ', number) - number - 7));
				co_await resume_after(std::chrono::seconds(3));
				co_await resume_foreground(dispatcher);
			}
			if (Has(L"online")) // in the whole world
			{
				chrome->FindOnline();
				co_await resume_after(std::chrono::seconds(4));
				co_await resume_foreground(dispatcher);
			}
			if (Has(L"pick")) chrome->PickFirst();
			if (Has(L"measure")) chrome->StartMeasure();
			if (Has(L"bike")) chrome->SetMode(Cartograph::Maps::RouteMode::Bike);
			if (Has(L"foot")) chrome->SetMode(Cartograph::Maps::RouteMode::Foot);
			if (Has(L"transit")) chrome->SetTransit(true);
			if (auto const from = arguments.find(L"from="); from != arguments.npos && swscanf_s(arguments.c_str() + from, L"from=%lf,%lf", &latitude, &longitude) == 2)
				chrome->StartRoute(Cartograph::Maps::Spot{ L"", L"", latitude, longitude }, chrome->Chosen());
			if (Has(L"avoid")) // "avoid=traits,climb,descent", else only the options
			{
				unsigned traits = 0;
				double climb = 0, descent = 0;
				if (auto const at = arguments.find(L"avoid="); at != arguments.npos) swscanf_s(arguments.c_str() + at, L"avoid=%u,%lf,%lf", &traits, &climb, &descent);
				chrome->ShowAvoid(true);
				if (traits || climb > 0 || descent > 0) { chrome->Avoid({ static_cast<Cartograph::Maps::RoadTraits>(traits), climb, descent }); chrome->ShowAvoid(true); }
			}
			if (Has(L"tohere")) chrome->StartRoute({}, chrome->Chosen());
			if (Has(L"turns")) chrome->ShowTurns(true);
			for (bool const aim : { true, false })
				if (auto const at = arguments.find(aim ? L"aim=" : L"spot="); at != arguments.npos && swscanf_s(arguments.c_str() + arguments.find(L'=', at), L"=%lf,%lf", &latitude, &longitude) == 2)
				{
					co_await resume_after(std::chrono::seconds(3));
					co_await resume_foreground(dispatcher);
					std::wstring name; // "named=Postplatz,_Platform_1"
					if (auto const from = arguments.find(L"named="); from != arguments.npos) name = arguments.substr(from + 6, arguments.find(L' ', from) - from - 6);
					std::replace(name.begin(), name.end(), L'_', L' ');
					Cartograph::Maps::Spot const spot{ hstring(name), Has(L"stop") ? L"tram_stop" : L"", latitude, longitude };
					if (aim) chrome->AimAt(spot);
					else chrome->ShowSpot(spot);
				}
			if (auto const later = arguments.find(L"later="); later != arguments.npos) // hours from now; "arriveby" then
			{
				co_await resume_after(std::chrono::seconds(4));
				co_await resume_foreground(dispatcher);
				chrome->SetTime(winrt::clock::now() + std::chrono::hours(_wtoi(arguments.c_str() + later + 6)), Has(L"arriveby"));
			}
			if (Has(L"trip"))
			{
				co_await resume_after(std::chrono::seconds(8));
				co_await resume_foreground(dispatcher);
				chrome->OpenTrip();
			}
			if (auto const go = arguments.find(L"drive="); go != arguments.npos && swscanf_s(arguments.c_str() + go, L"drive=%lf", &latitude) == 1)
			{
				co_await resume_after(std::chrono::milliseconds(1500));
				co_await resume_foreground(dispatcher);
				chrome->Simulate(latitude);
			}
			if (Has(L"preview"))
			{
				co_await resume_after(std::chrono::milliseconds(1500));
				co_await resume_foreground(dispatcher);
				chrome->StartDrive();
			}
			if (Has(L"along"))
			{
				co_await resume_after(std::chrono::milliseconds(1500));
				co_await resume_foreground(dispatcher);
				chrome->SearchAlong(Has(L"stations") ? Highlight::Stations : Highlight::Food);
				if (Has(L"wider")) // as with the finger on the slider
				{
					co_await resume_after(std::chrono::seconds(2));
					co_await resume_foreground(dispatcher);
					chrome->Root().FindName(L"Detour").as<Controls::Slider>().Value(4);
				}
			}
			if (auto const at = arguments.find(L"press="); at != arguments.npos) // buttons by their names, as in "press=RouteTo,SearchClose"
			{
				std::wstringstream names(arguments.substr(at + 6, arguments.find(L' ', at) - at - 6));
				for (std::wstring name; std::getline(names, name, L',');)
				{
					co_await resume_after(std::chrono::seconds(2));
					co_await resume_foreground(dispatcher);
					auto const named = chrome->Root().FindName(name);
					auto const list = named.try_as<Controls::Panel>(); // the first one of a list
					if (auto const button = (list && list.Children().Size() ? list.Children().GetAt(0) : named).try_as<Controls::Button>()) Automation::Peers::ButtonAutomationPeer(button).Invoke();
				}
			}
		}
	}

	void GoBack(Windows::UI::Core::BackRequestedEventArgs const& e)
	{
		if (!chrome) return;
		if (Window::Current().Content() != chrome->Root()) Window::Current().Content(chrome->Root());
		else if (!chrome->Back()) return;
		e.Handled(true);
	}

	fire_and_forget AskForKey(bool prices)
	{
		PasswordBox box;
		box.Password(prices ? ReadKey(PriceVault) : map.CartoKey());
		HyperlinkButton about;
		about.Content(box_value(prices ? L"Get a free key at onboarding.tankerkoenig.de" : L"Get a key at carto.com/basemaps/apikey"));
		about.NavigateUri(Windows::Foundation::Uri(prices ? L"https://onboarding.tankerkoenig.de" : L"https://carto.com/basemaps/apikey"));
		about.Padding({ 0, 8, 0, 8 });
		about.Margin({ 0, 0, 0, 12 });
		StackPanel content;
		content.Children().Append(about);
		content.Children().Append(box);
		ContentDialog dialog;
		dialog.RequestedTheme(chrome->Root().RequestedTheme());
		dialog.Title(box_value(prices ? L"Tankerk\u00F6nig key" : L"CARTO key"));
		dialog.Content(content);
		dialog.PrimaryButtonText(L"Save");
		dialog.SecondaryButtonText(L"Cancel");
		try
		{
			if (co_await dialog.ShowAsync() != ContentDialogResult::Primary) co_return;
			// Pasted ones often have a space or a line's end around them.
			std::wstring key(box.Password());
			key.erase(0, std::min(key.find_first_not_of(L" \t\r\n"), key.size()));
			key.erase(key.find_last_not_of(L" \t\r\n") + 1);
			if (prices) chrome->SetPriceKey(hstring(key), true);
			else
			{
				map.CartoKey(key);
				chrome->ShowSource();
			}
			SaveKey(prices ? PriceVault : CartoVault, hstring(key));
		}
		catch (hresult_error const&) {} // another dialog is open, or Windows can't keep the key; already in the log
	}
};

int __stdcall wWinMain(HINSTANCE, HINSTANCE, PWSTR, int)
{
	init_apartment();
	crashlog::Start();
	Application::Start([](auto&&) { make<App>(); });
}
