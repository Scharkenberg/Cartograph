#include "LogPage.h"
#include "ChromeXaml.h"
#include "CrashLog.h"
#include <algorithm>
#include <winrt/Windows.ApplicationModel.Core.h>
#include <winrt/Windows.ApplicationModel.DataTransfer.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Storage.h>
#include <winrt/Windows.Storage.Pickers.h>
#include <winrt/Windows.UI.ViewManagement.h>
#include <winrt/Windows.UI.Xaml.Controls.Primitives.h>
#include <winrt/Windows.UI.Xaml.Documents.h>
#include <winrt/Windows.UI.Xaml.Markup.h>
#include <winrt/Windows.UI.Xaml.Media.h>

using namespace winrt;
using namespace Windows::UI::Xaml;
using namespace Windows::UI::Xaml::Controls;

namespace
{
	constexpr wchar_t PageXaml[] = LR"(
<Grid x:Name="Page" Background="{ThemeResource Ground}">
  <Grid.RowDefinitions><RowDefinition Height="Auto"/><RowDefinition Height="Auto"/><RowDefinition Height="Auto"/><RowDefinition/></Grid.RowDefinitions>
  <Grid>
    <StackPanel Orientation="Horizontal">
      <Button x:Name="Close" Style="{StaticResource Tool}" AutomationProperties.Name="Back"><TextBlock Style="{StaticResource Glyph}" Text="&#xE72B;"/></Button>
      <TextBlock Text="Log" FontSize="20" Foreground="{ThemeResource Ink}" VerticalAlignment="Center" Margin="0,0,0,3"/>
    </StackPanel>
    <StackPanel Orientation="Horizontal" HorizontalAlignment="Right">
      <Button x:Name="Copy" Style="{StaticResource Tool}" AutomationProperties.Name="Copy" ToolTipService.ToolTip="Copy"><TextBlock x:Name="CopySign" Style="{StaticResource Glyph}" Text="&#xE8C8;"/></Button>
      <Button x:Name="Save" Style="{StaticResource Tool}" AutomationProperties.Name="Save" ToolTipService.ToolTip="Save"><TextBlock x:Name="SaveSign" Style="{StaticResource Glyph}" Text="&#xE74E;"/></Button>
    </StackPanel>
  </Grid>
  <Grid Grid.Row="1" Margin="16,4,0,8">
    <Grid.ColumnDefinitions><ColumnDefinition/><ColumnDefinition Width="Auto"/></Grid.ColumnDefinitions>
    <ComboBox x:Name="Runs" HorizontalAlignment="Stretch" MaxWidth="400" VerticalAlignment="Center" AutomationProperties.Name="Session"/>
    <ToggleButton x:Name="Problems" Grid.Column="1" Style="{StaticResource Filter}" Width="48" AutomationProperties.Name="Errors only" ToolTipService.ToolTip="Errors only"><TextBlock Style="{StaticResource Glyph}" Text="&#xE7BA;"/></ToggleButton>
  </Grid>
  <Border x:Name="Bad" Grid.Row="2" Visibility="Collapsed" Background="{ThemeResource Surface}" BorderBrush="{ThemeResource Accent}" BorderThickness="4,0,0,0" Padding="12,8" Margin="16,0,16,8">
    <TextBlock x:Name="Cause" FontSize="13" Foreground="{ThemeResource Ink}" TextWrapping="Wrap" IsTextSelectionEnabled="True"/>
  </Border>
  <ScrollViewer x:Name="Scroll" Grid.Row="3" VerticalScrollBarVisibility="Auto" VerticalScrollMode="Auto">
    <RichTextBlock x:Name="Lines" FontFamily="Consolas" FontSize="12" Foreground="{ThemeResource Ink}" TextWrapping="Wrap" Margin="16,0,16,24"/>
  </ScrollViewer>
</Grid>
</Grid>)";

	bool IsProblem(std::wstring_view line)
	{
		for (auto const word : { L"CRASH", L"STOPPED", L"error", L"fail", L"could not", L"refuse", L"damaged", L"missing", L"HTTP 4", L"HTTP 5" })
			if (line.find(word) != line.npos) return true;
		return false;
	}
}

LogPage::LogPage(size_t run, bool dark, std::function<void()> close) : m_dark(dark)
{
	// The colors and styles are those of the app.
	std::wstring_view const look = ChromeXaml;
	constexpr std::wstring_view end = L"</Grid.Resources>";
	m_root = Markup::XamlReader::Load(hstring(std::wstring(look.substr(0, look.find(end) + end.size())) + PageXaml)).as<Grid>();
	m_root.RequestedTheme(dark ? ElementTheme::Dark : ElementTheme::Light);
	Find<Grid>(L"Page").SizeChanged([](Windows::Foundation::IInspectable const& sender, auto&&) {
		// Clear of the system's bars.
		auto const all = Window::Current().Bounds(), visible = Windows::UI::ViewManagement::ApplicationView::GetForCurrentView().VisibleBounds();
		double const bar = Windows::ApplicationModel::Core::CoreApplication::GetCurrentView().TitleBar().Height();
		sender.as<Grid>().Padding({ std::max(0.f, visible.X - all.X), std::max<double>(std::max(0.f, visible.Y - all.Y), bar), std::max(0.f, all.X + all.Width - visible.X - visible.Width), std::max(0.f, all.Y + all.Height - visible.Y - visible.Height) });
	});
	Find<Button>(L"Close").Click([close = std::move(close)](auto&&, auto&&) { close(); });
	Find<Button>(L"Copy").Click([this](auto&&, auto&&) {
		auto const sign = Find<TextBlock>(L"CopySign");
		try
		{
			Windows::ApplicationModel::DataTransfer::DataPackage package;
			package.SetText(m_log);
			Windows::ApplicationModel::DataTransfer::Clipboard::SetContent(package);
			Windows::ApplicationModel::DataTransfer::Clipboard::Flush();
			sign.Text(L"\uE73E"); // a check mark
		}
		catch (hresult_error const&) { sign.Text(L"\uE711"); }
	});
	Find<Button>(L"Save").Click([this](auto&&, auto&&) { Save(m_log, Find<TextBlock>(L"SaveSign")); });
	Find<Primitives::ToggleButton>(L"Problems").Click([this](auto&&, auto&&) { List(); });
	auto const runs = Find<ComboBox>(L"Runs");
	for (size_t i = 0; i < crashlog::Runs().size(); ++i)
	{
		auto name = crashlog::Runs()[i].substr(0, 16); // "2027-01-01 21.23"
		std::replace(name.begin(), name.end(), L'.', L':');
		runs.Items().Append(box_value(i ? hstring(name) : hstring(L"Current")));
	}
	runs.SelectedIndex(static_cast<int32_t>(run));
	runs.SelectionChanged([this](Windows::Foundation::IInspectable const& sender, auto&&) { Show(static_cast<size_t>(std::max(0, sender.as<ComboBox>().SelectedIndex()))); });
	Show(run);
}

void LogPage::Show(size_t run)
{
	m_log = crashlog::Read(run);
	Find<TextBlock>(L"CopySign").Text(L"\uE8C8");
	Find<TextBlock>(L"SaveSign").Text(L"\uE74E");
	// The crash and its place go on top, so that a screenshot has them.
	std::wstring cause = run && crashlog::EndedBadly(m_log) ? L"Crashed" : L"";
	if (auto const at = m_log.find(L"CRASH"); at != m_log.npos)
	{
		auto const line = m_log.find(L'\n', at);
		cause = m_log.substr(at, line == m_log.npos ? line : m_log.find(L'\n', line + 1) - at);
	}
	Find<TextBlock>(L"Cause").Text(cause);
	Find<Border>(L"Bad").Visibility(cause.empty() ? Visibility::Collapsed : Visibility::Visible);
	List();
}

void LogPage::Renew() { if (Find<ComboBox>(L"Runs").SelectedIndex() == 0) Show(0); }

// The newest lines on top, and no more than a slow phone lays out at once. Copy and save give all.
void LogPage::List()
{
	using namespace Windows::UI::Xaml::Documents;
	bool const problems = Find<Primitives::ToggleButton>(L"Problems").IsChecked().Value();
	Media::SolidColorBrush const soft(m_dark ? Windows::UI::ColorHelper::FromArgb(255, 139, 147, 157) : Windows::UI::ColorHelper::FromArgb(255, 95, 102, 110));
	Media::SolidColorBrush const bad(m_dark ? Windows::UI::ColorHelper::FromArgb(255, 255, 120, 110) : Windows::UI::ColorHelper::FromArgb(255, 190, 30, 30));
	auto const blocks = Find<RichTextBlock>(L"Lines").Blocks();
	blocks.Clear();
	size_t end = m_log.size();
	for (int lines = 0; end && lines < 150;)
	{
		size_t const from = end < 2 ? m_log.npos : m_log.rfind(L'\n', end - 2);
		size_t const begin = from == m_log.npos ? 0 : from + 1;
		std::wstring_view line = std::wstring_view(m_log).substr(begin, end - begin);
		end = begin;
		while (!line.empty() && (line.back() == L'\n' || line.back() == L'\r')) line.remove_suffix(1);
		bool const problem = IsProblem(line);
		if (line.empty() || (problems && !problem)) continue;
		++lines;

		// "   0.406  4580 frame 1: drawing": the seconds, the thread, which stays out of here, and the words.
		std::wstring_view time;
		if (auto const t = line.find_first_not_of(L' '); t != line.npos && line[t] >= L'0' && line[t] <= L'9')
			if (auto const after = line.find(L' ', t); after != line.npos)
				if (auto const thread = line.find_first_not_of(L' ', after); thread != line.npos)
					if (auto const words = line.find(L' ', thread); words != line.npos)
					{
						time = line.substr(t, after - t);
						line = line.substr(words + 1);
					}
		Paragraph paragraph;
		paragraph.Margin({ 59.4, 0, 0, 2 }); // nine letters
		paragraph.TextIndent(-59.4);
		Run when, what;
		std::wstring column(time);
		column.resize(std::max<size_t>(column.size() + 1, 9), L' '); // as wide as the indent
		when.Text(column);
		when.Foreground(soft);
		what.Text(hstring(line));
		if (problem) what.Foreground(bad);
		paragraph.Inlines().Append(when);
		paragraph.Inlines().Append(what);
		blocks.Append(paragraph);
	}
	Find<ScrollViewer>(L"Scroll").ChangeView(nullptr, 0.0, nullptr, true);
}

fire_and_forget LogPage::Save(std::wstring log, TextBlock sign)
{
	try
	{
		Windows::Storage::Pickers::FileSavePicker picker;
		picker.SuggestedFileName(L"Cartograph log");
		picker.FileTypeChoices().Insert(L"Text", single_threaded_vector<hstring>({ L".txt" }));
		if (auto const file = co_await picker.PickSaveFileAsync())
		{
			co_await Windows::Storage::FileIO::WriteTextAsync(file, log);
			sign.Text(L"\uE73E"); // a check mark
		}
	}
	catch (hresult_error const&) { sign.Text(L"\uE711"); }
}
