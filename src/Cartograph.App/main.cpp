// The app around the map control: its start, the user's CARTO key and the page with the log. Chrome.h has all that lies on the map.
// Launch arguments, for tests: "basic" draws as on the oldest phones, "light" and "dark" set the look, "log" puts the
// diagnostics in the log, "map" shows the map even after a crash, "crash" crashes,
// "view=latitude,longitude,zoom,bearing,pitch" opens there, "offline=south,west,north,east" loads that region,
// "region=dresden" installs that ready-made one,
// "size=width,height", "settings", "area", "show=kind", "find=text", "pick" and "here=latitude,longitude,accuracy,heading" see PrepareTest.
#include "Chrome.h"
#include "CrashLog.h"
#include <stdexcept>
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
#include <winrt/Windows.UI.Xaml.Controls.h>
#include <winrt/Windows.UI.Xaml.Controls.Primitives.h>
#include <winrt/Windows.UI.Xaml.Input.h>
#include <winrt/Windows.UI.Xaml.Media.h>
#include <cwchar>
#include <memory>
#include <string>

using namespace winrt;
using namespace Windows::UI::Xaml;
using namespace Windows::UI::Xaml::Controls;
using Windows::Security::Credentials::PasswordCredential;
using Windows::Security::Credentials::PasswordVault;

constexpr wchar_t VaultName[] = L"CARTO";

hstring ReadKey()
{
	try
	{
		// Retrieve would raise an error when there is none yet.
		for (auto const& entry : PasswordVault().RetrieveAll())
		{
			if (entry.Resource() != VaultName) continue;
			entry.RetrievePassword();
			return entry.Password();
		}
	}
	catch (hresult_error const&) {} // already in the log
	return {};
}

void SaveKey(hstring const& key)
{
	PasswordVault const vault;
	try { vault.Remove(vault.Retrieve(VaultName, L"key")); }
	catch (hresult_error const&) {}
	if (!key.empty()) vault.Add(PasswordCredential(VaultName, L"key", key));
}

struct App : ApplicationT<App>
{
	Cartograph::Maps::MapView map{ nullptr };
	std::unique_ptr<Chrome> chrome;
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
		if (Window::Current().Content()) { Window::Current().Activate(); return; }
		Begin(e.Arguments());
	}

	// A geo: link from another app. What it says stays out of the log.
	void OnActivated(Windows::ApplicationModel::Activation::IActivatedEventArgs const& e)
	{
		if (!Window::Current().Content()) Begin(L"");
		else Window::Current().Activate();
		if (e.Kind() != Windows::ApplicationModel::Activation::ActivationKind::Protocol || !chrome) return;
		Window::Current().Content(chrome->Root());
		chrome->OpenGeo(std::wstring(e.as<Windows::ApplicationModel::Activation::IProtocolActivatedEventArgs>().Uri().RawUri()));
	}

	void Begin(hstring const& text)
	{
		arguments = text;
		crashlog::Write(L"app: launched at " + crashlog::Runs()[0] + L" " + arguments);
		Describe();
		crashlog::Write(L"app: trying a C++ exception");
		try { throw std::runtime_error("test"); }
		catch (std::exception const&) { crashlog::Write(L"app: C++ exceptions work"); }
		// After a crash the log comes first, so that the map cannot end the app again before it was read.
		if (crashlog::Runs().size() > 1 && !Has(L"map") && crashlog::EndedBadly(crashlog::Read(1))) ShowLog(1);
		else ShowMap();
		Window::Current().Activate();
		crashlog::Write(L"app: window active");
		Windows::UI::Core::SystemNavigationManager::GetForCurrentView().BackRequested([this](auto&&, Windows::UI::Core::BackRequestedEventArgs const& back) { GoBack(back); });
		if (Has(L"size=") || Has(L"settings") || Has(L"layers") || Has(L" area") || Has(L"show=") || Has(L"find=") || Has(L"here=")) PrepareTest();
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
			swprintf_s(line, L"app: Cartograph %u.%u.%u, package for %ls; %ls %llu.%llu.%llu.%llu on %.60ls %.60ls; %llu of %llu MB memory", own.Major, own.Minor, own.Build,
				id.Architecture() == Windows::System::ProcessorArchitecture::Arm ? L"ARM32" : id.Architecture() == Windows::System::ProcessorArchitecture::X64 ? L"x64" : id.Architecture() == Windows::System::ProcessorArchitecture::X86 ? L"x86" : L"ARM64",
				system.DeviceFamily().c_str(), v >> 48, v >> 32 & 0xFFFF, v >> 16 & 0xFFFF, v & 0xFFFF, device.SystemManufacturer().c_str(), device.SystemProductName().c_str(),
				Windows::System::MemoryManager::AppMemoryUsage() >> 20, Windows::System::MemoryManager::AppMemoryUsageLimit() >> 20);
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

	// The newest lines on top, so that a screenshot shows what matters; the buttons give the whole log.
	void ShowLog(size_t run)
	{
		auto const log = crashlog::Read(run);
		auto title = run ? L"Run of " + crashlog::Runs()[run] : L"This run";
		if (run && crashlog::EndedBadly(log)) title += L", which stopped unexpectedly";
		std::wstring newest;
		size_t end = log.size();
		for (int lines = 0; end && lines < 150; ++lines)
		{
			size_t const from = end < 2 ? log.npos : log.rfind(L'\n', end - 2);
			size_t const begin = from == log.npos ? 0 : from + 1;
			newest.append(log, begin, end - begin);
			end = begin;
		}

		Grid root;
		root.RequestedTheme(ElementTheme::Dark);
		root.Background(Media::SolidColorBrush(Windows::UI::ColorHelper::FromArgb(255, 11, 13, 16)));
		root.Padding({ 12, 36, 12, 12 });
		for (bool const fills : { false, true, false })
		{
			RowDefinition row;
			if (!fills) row.Height(GridLengthHelper::Auto());
			root.RowDefinitions().Append(row);
		}
		TextBlock heading;
		// The crash and its place go in the heading: the stack below would push them out of a screenshot.
		std::wstring cause;
		if (auto const at = log.find(L"CRASH"); at != log.npos)
		{
			auto const line = log.find(L'\n', at);
			cause = log.substr(at, line == log.npos ? line : log.find(L'\n', line + 1) - at) + L"\n";
		}
		heading.Text(title + L"\n" + cause + L"Newest line first");
		heading.FontSize(15);
		heading.TextWrapping(TextWrapping::Wrap);
		root.Children().Append(heading);

		TextBlock text;
		text.Text(newest);
		text.FontSize(11);
		text.TextWrapping(TextWrapping::Wrap);
		text.IsTextSelectionEnabled(true);
		ScrollViewer scroll;
		scroll.Content(text);
		scroll.Margin({ 0, 12, 0, 12 });
		Grid::SetRow(scroll, 1);
		root.Children().Append(scroll);

		Grid buttons; // of equal width, so that they fit on a phone
		Grid::SetRow(buttons, 2);
		auto const button = [&](wchar_t const* label, auto action) {
			Button b;
			b.Content(box_value(label));
			b.HorizontalAlignment(HorizontalAlignment::Stretch);
			b.Margin({ 0, 0, 4, 0 });
			Grid::SetColumn(b, int32_t(buttons.ColumnDefinitions().Size()));
			buttons.ColumnDefinitions().Append(ColumnDefinition());
			b.Click([action](auto&& sender, auto&&) { action(sender.template as<Button>()); });
			buttons.Children().Append(b);
		};
		button(L"copy", [log](Button const& b) {
			try
			{
				Windows::ApplicationModel::DataTransfer::DataPackage package;
				package.SetText(log);
				Windows::ApplicationModel::DataTransfer::Clipboard::SetContent(package);
				Windows::ApplicationModel::DataTransfer::Clipboard::Flush();
				b.Content(box_value(L"copied"));
			}
			catch (hresult_error const&) { b.Content(box_value(L"failed")); }
		});
		button(L"save", [log](Button const& b) { Save(log, b); });
		if (run + 1 < crashlog::Runs().size()) button(L"older", [this, run](Button const&) { ShowLog(run + 1); });
		button(L"map", [this](Button const&) {
			if (chrome) Window::Current().Content(chrome->Root());
			else ShowMap();
		});
		root.Children().Append(buttons);
		Window::Current().Content(root);
	}

	static fire_and_forget Save(std::wstring log, Button b)
	{
		try
		{
			Windows::Storage::Pickers::FileSavePicker picker;
			picker.SuggestedFileName(L"Cartograph log");
			picker.FileTypeChoices().Insert(L"Text", single_threaded_vector<hstring>({ L".txt" }));
			if (auto const file = co_await picker.PickSaveFileAsync())
			{
				co_await Windows::Storage::FileIO::WriteTextAsync(file, log);
				b.Content(box_value(L"saved"));
			}
		}
		catch (hresult_error const&) { b.Content(box_value(L"failed")); }
	}

	void MakeMap()
	{
		crashlog::Write(L"app: making the map");
		Cartograph::Maps::MapView::Logged([](auto&&, hstring const& line) { crashlog::Write(line); });
		map = Cartograph::Maps::MapView();
		map.UseBasicGraphics(Has(L"basic"));
		map.CartoKey(ReadKey());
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
		chrome->askForKey = [this] { AskForKey(); };
		if (Has(L"light")) chrome->SetLook(Chrome::Look::Light, false);
		if (Has(L"dark")) chrome->SetLook(Chrome::Look::Dark, false);
		Window::Current().Content(chrome->Root());
		if (Has(L"crash")) *reinterpret_cast<int volatile*>(8) = 1; // for the test of the log
	}

	// For tests: "size=width,height" makes the window as small as a phone, "settings" and "area" open those,
	// "show=food" presses that chip, "here" stands in for the sensors, and "find" searches once the map has come
	// and "pick" takes the first that was found; "from=latitude,longitude" then finds the way to it,
	// and "along" the food along that way.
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
		if (Has(L"layers")) chrome->ShowLayers();
		if (Has(L" area")) chrome->ChooseArea();
		using Cartograph::Maps::Highlight;
		for (auto const& [word, kind] : { std::pair{ L"show=food", Highlight::Food }, { L"show=fuel", Highlight::Fuel }, { L"show=stops", Highlight::Stops }, { L"show=toilets", Highlight::Toilets } })
			if (Has(word)) chrome->Highlight(kind);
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
			if (Has(L"pick")) chrome->PickFirst();
			if (auto const from = arguments.find(L"from="); from != arguments.npos && swscanf_s(arguments.c_str() + from, L"from=%lf,%lf", &latitude, &longitude) == 2)
				chrome->StartRoute(Cartograph::Maps::Spot{ L"", L"", latitude, longitude });
			if (Has(L"along"))
			{
				co_await resume_after(std::chrono::milliseconds(1500));
				co_await resume_foreground(dispatcher);
				chrome->SearchAlong(Highlight::Food);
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

	fire_and_forget AskForKey()
	{
		PasswordBox box;
		box.Password(map.CartoKey());
		TextBlock about;
		about.Text(L"From carto.com/basemaps/apikey");
		about.TextWrapping(TextWrapping::Wrap);
		about.Margin({ 0, 0, 0, 12 });
		StackPanel content;
		content.Children().Append(about);
		content.Children().Append(box);
		ContentDialog dialog;
		dialog.RequestedTheme(chrome->Root().RequestedTheme());
		dialog.Title(box_value(L"CARTO key"));
		dialog.Content(content);
		dialog.PrimaryButtonText(L"Save");
		dialog.SecondaryButtonText(L"Cancel");
		if (co_await dialog.ShowAsync() != ContentDialogResult::Primary) co_return;
		SaveKey(box.Password());
		map.CartoKey(box.Password());
		chrome->ShowSource();
	}
};

int __stdcall wWinMain(HINSTANCE, HINSTANCE, PWSTR, int)
{
	init_apartment();
	crashlog::Start();
	Application::Start([](auto&&) { make<App>(); });
}
