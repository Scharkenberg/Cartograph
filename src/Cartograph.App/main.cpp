// The app around the map control: a command bar, the user's CARTO key, and frame times to read.
// Launch arguments, for tests: "basic" draws as on the oldest phones, "light" starts light, "log" writes the diagnostics to a file,
// "view=latitude,longitude,zoom,bearing,pitch" opens there.
#include <unknwn.h>
#include <winrt/Cartograph.Maps.h>
#include <winrt/Windows.ApplicationModel.Activation.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Security.Credentials.h>
#include <winrt/Windows.Storage.h>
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
		auto const entry = PasswordVault().Retrieve(VaultName, L"key");
		entry.RetrievePassword();
		return entry.Password();
	}
	catch (hresult_error const&) { return {}; } // none yet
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
	TextBlock stats{ nullptr };
	DispatcherTimer timer{ nullptr };
	bool log{};

	void OnLaunched(Windows::ApplicationModel::Activation::LaunchActivatedEventArgs const& e)
	{
		if (Window::Current().Content()) { Window::Current().Activate(); return; }
		std::wstring const arguments(e.Arguments());
		log = arguments.find(L"log") != arguments.npos;

		map = Cartograph::Maps::MapView();
		map.UseBasicGraphics(arguments.find(L"basic") != arguments.npos);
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
		map.IsDark(arguments.find(L"light") == arguments.npos);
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
		button(L"CARTO key", Symbol::Permissions, [this] { AskForKey(); });
		root.Children().Append(bar);

		timer = DispatcherTimer();
		timer.Interval(std::chrono::seconds(1));
		timer.Tick([this](auto&&, auto&&) { Tick(); });
		ShowStats(true);

		Window::Current().Content(root);
		Window::Current().Activate();
	}

	void ShowStats(bool show)
	{
		stats.Visibility(show ? Visibility::Visible : Visibility::Collapsed);
		if (show) timer.Start();
		else timer.Stop();
	}

	fire_and_forget Tick()
	{
		auto const text = map.Diagnostics();
		stats.Text(text);
		if (!log) co_return;
		try
		{
			using namespace Windows::Storage;
			auto const file = co_await ApplicationData::Current().LocalFolder().CreateFileAsync(L"diagnostics.txt", CreationCollisionOption::ReplaceExisting);
			co_await FileIO::WriteTextAsync(file, text);
		}
		catch (hresult_error const&) {}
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
	Application::Start([](auto&&) { make<App>(); });
}
