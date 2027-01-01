// The app around the map control: a command bar, the user's CARTO key, and frame times to read.
// Launch arguments, for tests: "basic" draws as on the oldest phones, "light" starts light, "log" puts the
// diagnostics in the log, "map" shows the map even after a crash, "crash" crashes,
// "view=latitude,longitude,zoom,bearing,pitch" opens there.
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
#include <winrt/Windows.UI.Xaml.h>
#include <winrt/Windows.UI.Xaml.Controls.h>
#include <winrt/Windows.UI.Xaml.Controls.Primitives.h>
#include <winrt/Windows.UI.Xaml.Input.h>
#include <winrt/Windows.UI.Xaml.Media.h>
#include <cwchar>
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
	Grid mapPage{ nullptr };
	TextBlock stats{ nullptr };
	DispatcherTimer timer{ nullptr };
	std::wstring arguments;

	App()
	{
		UnhandledException([](auto&&, UnhandledExceptionEventArgs const& e) {
			wchar_t code[16];
			swprintf_s(code, L"0x%08X ", static_cast<uint32_t>(e.Exception()));
			crashlog::Write(L"CRASH: unhandled " + (code + std::wstring(e.Message())));
		});
		Suspending([](auto&&, auto&&) { crashlog::InFront(false); });
		Resuming([](auto&&, auto&&) { crashlog::InFront(true); });
	}

	bool Has(wchar_t const* word) const { return arguments.find(word) != arguments.npos; }

	void OnLaunched(Windows::ApplicationModel::Activation::LaunchActivatedEventArgs const& e)
	{
		if (Window::Current().Content()) { Window::Current().Activate(); return; }
		arguments = e.Arguments();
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
			if (mapPage) Window::Current().Content(mapPage);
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
		double v[5]{ 51.0504, 13.7373, 13.5, 0, 0 };
		if (auto const at = arguments.find(L"view="); at != arguments.npos)
			swscanf_s(arguments.c_str() + at, L"view=%lf,%lf,%lf,%lf,%lf", v, v + 1, v + 2, v + 3, v + 4);
		map.SetView(v[0], v[1], v[2], v[3], v[4]);

		Grid root;
		RowDefinition above, below;
		below.Height(GridLengthHelper::Auto());
		root.RowDefinitions().Append(above);
		root.RowDefinitions().Append(below);
		map.IsDark(!Has(L"light"));
		root.RequestedTheme(map.IsDark() ? ElementTheme::Dark : ElementTheme::Light);
		root.Children().Append(map);

		stats = TextBlock();
		stats.Margin({ 12, 32, 12, 0 });
		stats.FontSize(12);
		stats.IsHitTestVisible(false);
		stats.VerticalAlignment(VerticalAlignment::Top);
		stats.TextWrapping(TextWrapping::Wrap);
		root.Children().Append(stats);

		CommandBar bar;
		Grid::SetRow(bar, 1);
		auto const button = [&](wchar_t const* label, Symbol symbol, auto action) {
			AppBarButton b;
			b.Label(label);
			b.Icon(SymbolIcon(symbol));
			b.Click([action](auto&&, auto&&) { action(); });
			bar.PrimaryCommands().Append(b);
		};
		button(L"north up", Symbol::Up, [this] { map.SetView(map.Latitude(), map.Longitude(), map.Zoom(), 0, 0); });
		button(L"light or dark", Symbol::Highlight, [this, root] {
			map.IsDark(!map.IsDark());
			root.RequestedTheme(map.IsDark() ? ElementTheme::Dark : ElementTheme::Light);
		});
		button(L"frame times", Symbol::Clock, [this] { ShowStats(stats.Visibility() == Visibility::Collapsed); });
		button(L"log", Symbol::Document, [this] { ShowLog(0); });
		button(L"CARTO key", Symbol::Permissions, [this] { AskForKey(); });
		root.Children().Append(bar);

		timer = DispatcherTimer();
		timer.Interval(std::chrono::seconds(1));
		timer.Tick([this](auto&&, auto&&) { Tick(); });
		ShowStats(true);

		mapPage = root;
		Window::Current().Content(root);
		if (Has(L"crash")) *reinterpret_cast<int volatile*>(8) = 1; // for the test of the log
	}

	void ShowStats(bool show)
	{
		stats.Visibility(show ? Visibility::Visible : Visibility::Collapsed);
		if (show) timer.Start();
		else timer.Stop();
	}

	void Tick()
	{
		auto const text = map.Diagnostics();
		if (Has(L"log") && text != stats.Text())
		{
			std::wstring line(L"stats: " + text);
			for (auto& c : line) if (c == L'\n') c = L';';
			crashlog::Write(line);
		}
		stats.Text(text);
	}

	fire_and_forget AskForKey()
	{
		PasswordBox box;
		box.Password(map.CartoKey());
		TextBlock about;
		about.Text(L"Your own key from carto.com/basemaps/apikey. Without one the map comes from OpenFreeMap.");
		about.TextWrapping(TextWrapping::Wrap);
		about.Margin({ 0, 0, 0, 12 });
		StackPanel content;
		content.Children().Append(about);
		content.Children().Append(box);
		ContentDialog dialog;
		dialog.Title(box_value(L"CARTO key"));
		dialog.Content(content);
		dialog.PrimaryButtonText(L"save");
		dialog.SecondaryButtonText(L"cancel");
		if (co_await dialog.ShowAsync() != ContentDialogResult::Primary) co_return;
		SaveKey(box.Password());
		map.CartoKey(box.Password());
	}
};

int __stdcall wWinMain(HINSTANCE, HINSTANCE, PWSTR, int)
{
	init_apartment();
	crashlog::Start();
	Application::Start([](auto&&) { make<App>(); });
}
