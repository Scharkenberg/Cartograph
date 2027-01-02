#include "Tracks.h"
#include "CrashLog.h"
#include "Signs.h"
#include <algorithm>
#include <chrono>
#include <iterator>
#include <tuple>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Globalization.DateTimeFormatting.h>
#include <winrt/Windows.Storage.FileProperties.h>
#include <winrt/Windows.Storage.Pickers.h>
#include <winrt/Windows.UI.Core.h>
#include <winrt/Windows.UI.Xaml.Automation.h>
#include <winrt/Windows.UI.Xaml.Controls.Primitives.h>
#include <winrt/Windows.UI.Xaml.Media.h>
#include <winrt/Windows.UI.Xaml.Shapes.h>

using namespace winrt;
using namespace Windows::Storage;
using namespace Windows::UI::Xaml;
using namespace Windows::UI::Xaml::Controls;

namespace
{
	std::wstring PathOf(std::wstring const& file)
	{
		static std::wstring const folder = [] {
			std::wstring const all = std::wstring(ApplicationData::Current().LocalFolder().Path()) + L"\\tracks";
			CreateDirectoryW(all.c_str(), nullptr);
			return all;
		}();
		return folder + L"\\" + file;
	}

	std::string ReadAll(std::wstring const& file)
	{
		std::ifstream in(PathOf(file), std::ios::binary);
		return { std::istreambuf_iterator<char>(in), {} };
	}

	std::wstring NameOf(Gpx const& gpx, std::wstring const& file) { return gpx.name.empty() ? file.substr(0, file.rfind(L'.')) : std::wstring(to_hstring(gpx.name)); }

	int64_t Seconds() { return std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count(); }

	std::wstring Line(TrackSums const& sums) { return Length(sums.meters) + (sums.seconds > 0 ? L", " + TimeText(sums.seconds) : L""); }

	std::wstring Climbs(TrackSums const& sums) { return sums.hasHeights ? L"\u2191 " + Length(sums.climb) + L"  \u2193 " + Length(sums.descent) : std::wstring(); }
}

Tracks::Tracks(Cartograph::Maps::MapView map, Grid root, Location& location) : m_map(std::move(map)), m_root(std::move(root)), m_location(location)
{
	m_ticking.Interval(std::chrono::seconds(10));
	m_ticking.Tick([this](auto&&, auto&&) { Write(); });
	Find<Button>(L"TrackOpen").Click([this](auto&&, auto&&) { Pick(); });
	Find<Button>(L"TrackClose").Click([this](auto&&, auto&&) { Back(); });
	Find<Button>(L"TrackFold").Click([this](auto&&, auto&&) { m_folded = !m_folded; Write(); });
	Find<Button>(L"TrackRecord").Click([this](auto&&, auto&&) { Record(); });
	Find<Button>(L"TrackStop").Click([this](auto&&, auto&&) { Stop(); });
	Find<Button>(L"TrackPause").Click([this](auto&&, auto&&) {
		m_paused = !m_paused;
		m_gap = true;
		m_location.NeedInBackground(Location::Recorder, !m_paused);
		if (!m_paused && !m_location.IsOn()) m_location.Start();
		Flush();
		Write();
	});
	Find<Button>(L"TrackShare").Click([](auto&&, auto&&) { Windows::ApplicationModel::DataTransfer::DataTransferManager::ShowShareUI(); });
	Find<Button>(L"TrackSave").Click([this](auto&&, auto&&) { Save(); });
	Find<Button>(L"TrackKeep").Click([this](auto&&, auto&&) {
		keep(Places());
		Find<TextBlock>(L"TrackKeepSign").Text(L"\uE735");
	});
	MenuFlyoutItem remove;
	remove.Text(L"Delete");
	remove.Click([this](auto&&, auto&&) { Remove(); });
	MenuFlyout menu;
	menu.Items().Append(remove);
	Find<Button>(L"TrackDelete").Flyout(menu);
}

void Tracks::Show()
{
	m_shown = true;
	if (!m_recording && !m_open) List();
	Write();
}

void Tracks::Back()
{
	if (m_open) { Close(); Show(); return; }
	left();
}

void Tracks::Close()
{
	m_open.reset();
	m_map.ShowDots({});
	Draw();
}

// ---- recording ----

void Tracks::Record()
{
	if (m_recording) return;
	if (m_open) Close();
	using namespace Windows::Globalization::DateTimeFormatting;
	auto const now = winrt::clock::now();
	m_own = {};
	m_settled.clear();
	m_part = m_from = 0;
	m_own.name = DateTimeFormatter::ShortDate().Format(now) + L" " + DateTimeFormatter::ShortTime().Format(now);
	m_own.file = std::to_wstring(Seconds()) + L".gpx";
	m_recording = m_gap = true;
	m_paused = m_folded = false;
	m_file.open(PathOf(m_own.file), std::ios::binary);
	m_unwritten = GpxHead(to_string(m_own.name));
	m_waiting = 0;
	crashlog::Write(L"tracks: recording");
	m_map.IsFollowing(true);
	m_location.NeedInBackground(Location::Recorder, true);
	if (!m_location.IsOn()) m_location.Start();
	Write();
}

void Tracks::Moved(double latitude, double longitude, double accuracy, double height)
{
	if (accuracy > 50) return;
	if (m_open && m_shown && m_visible) Place(latitude, longitude);
	if (!m_recording || m_paused) return;
	TrackPoint const p{ latitude, longitude, height, Seconds() };
	auto& parts = m_own.gpx.parts;
	// A phone that lies still seems to move a little all the time.
	if (!m_gap && MetersBetween(parts.back().back(), p) < std::max(5.0, accuracy / 2)) return;
	if (std::exchange(m_gap, false))
	{
		if (!parts.empty()) m_unwritten += GpxPartEnd;
		m_unwritten += GpxPart;
		parts.emplace_back();
	}
	parts.back().push_back(p);
	m_unwritten += GpxPoint(p);
	if (++m_waiting >= 10) Flush();
	if (!m_visible) return;
	Draw();
	if (m_shown && parts.back().size() == 1) Write(); // after that every ten seconds will do
}

void Tracks::Flush()
{
	m_file << m_unwritten << std::flush;
	m_unwritten.clear();
	m_waiting = 0;
}

void Tracks::Stop()
{
	if (!m_recording) return;
	m_recording = false;
	m_location.NeedInBackground(Location::Recorder, false);
	if (!m_own.gpx.parts.empty()) m_unwritten += GpxPartEnd;
	m_unwritten += GpxFoot;
	Flush();
	m_file.close();
	auto own = std::exchange(m_own, {});
	size_t points = 0;
	for (auto const& part : own.gpx.parts) points += part.size();
	crashlog::Write(L"tracks: recorded, points: " + std::to_wstring(points));
	if (points < 2) DeleteFileW(PathOf(own.file).c_str());
	else
	{
		own.sums = SumOf(own.gpx);
		m_open = std::move(own);
		m_at.reset();
		m_place = { 0, m_open->sums.meters }; // at its end, perhaps about to go back
		m_back = false;
	}
	Draw();
	if (m_shown) Show();
	else Write();
}

// How much of the open track is left for the user, or how far away it is.
void Tracks::Place(double latitude, double longitude)
{
	TrackPoint const here{ latitude, longitude };
	if (m_at && MetersBetween(*m_at, here) < 10) return;
	m_at = here;
	double const before = m_place.done;
	m_place = PlaceOn(m_open->gpx, here, before);
	if (std::abs(m_place.done - before) > 5) m_back = m_place.done < before;
	Write();
}

void Tracks::SetVisible(bool visible)
{
	m_visible = visible;
	if (m_recording && !visible)
	{
		Flush();
		if (!m_location.KeepsGoing()) m_gap = true; // nothing is known of the way until the app is back
	}
	if (!visible) m_ticking.Stop();
	else if (m_recording) { Draw(); Write(); }
}

// ---- files ----

fire_and_forget Tracks::List()
{
	int const mine = ++m_lists;
	apartment_context const ui;
	auto const list = Find<StackPanel>(L"TrackList");
	list.Children().Clear();
	auto const known = m_known;
	co_await resume_background();
	struct Row { uint64_t time; std::wstring file, name; TrackSums sums; };
	std::vector<Row> all;
	WIN32_FIND_DATAW found;
	HANDLE const search = FindFirstFileExW(PathOf(L"*.gpx").c_str(), FindExInfoBasic, &found, FindExSearchNameMatch, nullptr, 0);
	if (search != INVALID_HANDLE_VALUE)
	{
		do
		{
			Row row{ uint64_t(found.ftLastWriteTime.dwHighDateTime) << 32 | found.ftLastWriteTime.dwLowDateTime, found.cFileName };
			if (auto const it = known.find(row.file); it != known.end()) std::tie(row.name, row.sums) = it->second;
			else
			{
				auto const gpx = ReadGpx(ReadAll(row.file));
				row.name = NameOf(gpx, row.file);
				row.sums = SumOf(gpx);
			}
			all.push_back(std::move(row));
		} while (FindNextFileW(search, &found));
		FindClose(search);
	}
	std::sort(all.begin(), all.end(), [](Row const& a, Row const& b) { return a.time > b.time; });
	co_await ui;
	if (mine != m_lists) co_return;
	for (auto const& [time, file, name, sums] : all)
	{
		m_known[file] = { name, sums };
		TextBlock title, about, side;
		title.Text(name);
		title.FontSize(14);
		title.TextTrimming(TextTrimming::CharacterEllipsis);
		about.Text(Line(sums));
		about.FontSize(12);
		about.Opacity(0.7);
		side.Text(sums.hasHeights ? L"\u2191 " + Length(sums.climb) : std::wstring());
		side.FontSize(13);
		side.HorizontalAlignment(HorizontalAlignment::Right);
		side.VerticalAlignment(VerticalAlignment::Center);
		StackPanel both;
		both.VerticalAlignment(VerticalAlignment::Center);
		both.Margin({ 0, 0, 72, 0 });
		both.Children().Append(title);
		both.Children().Append(about);
		Grid line;
		line.Children().Append(both);
		line.Children().Append(side);
		Button row;
		row.Style(m_root.Resources().Lookup(box_value(L"Row")).as<Style>());
		row.Content(line);
		Automation::AutomationProperties::SetName(row, name + L", " + about.Text());
		row.Click([this, file = file](auto&&, auto&&) { Open(file); });
		list.Children().Append(row);
	}
	Write();
}

fire_and_forget Tracks::Pick()
{
	try
	{
		Pickers::FileOpenPicker picker;
		picker.FileTypeFilter().Append(L".gpx");
		if (auto const file = co_await picker.PickSingleFileAsync()) Open(file);
	}
	catch (hresult_error const&) {} // already in the log
}

fire_and_forget Tracks::Open(StorageFile file)
{
	std::wstring name;
	try
	{
		name = file.Name();
		auto const size = (co_await file.GetBasicPropertiesAsync()).Size();
		// The same file is not kept twice.
		WIN32_FILE_ATTRIBUTE_DATA there{};
		if (!GetFileAttributesExW(PathOf(name).c_str(), GetFileExInfoStandard, &there) || (uint64_t(there.nFileSizeHigh) << 32 | there.nFileSizeLow) != size)
		{
			auto const folder = co_await ApplicationData::Current().LocalFolder().GetFolderAsync(L"tracks");
			name = (co_await file.CopyAsync(folder, name, NameCollisionOption::GenerateUniqueName)).Name();
		}
	}
	catch (hresult_error const&) { co_return; } // already in the log
	Open(name);
}

fire_and_forget Tracks::Open(std::wstring file)
{
	apartment_context const ui;
	co_await resume_background();
	Track track{ file };
	track.gpx = ReadGpx(ReadAll(file));
	track.sums = SumOf(track.gpx);
	track.name = NameOf(track.gpx, file);
	co_await ui;
	m_known[file] = { track.name, track.sums };
	double south = track.sums.south, west = track.sums.west, north = track.sums.north, east = track.sums.east;
	for (auto const& p : track.gpx.places)
	{
		south = std::min(south, p.latitude);
		north = std::max(north, p.latitude);
		west = std::min(west, p.longitude);
		east = std::max(east, p.longitude);
	}
	m_open = std::move(track);
	m_at.reset();
	m_place = {};
	m_back = false;
	m_folded = false;
	m_map.IsFollowing(false);
	entered();
	auto const places = Places();
	m_map.ShowDots(places);
	Find<TextBlock>(L"TrackKeepSign").Text(L"\uE734");
	Find(L"TrackKeep").Visibility(places.empty() ? Visibility::Collapsed : Visibility::Visible);
	Find<Grid>(L"TrackActions").ColumnDefinitions().GetAt(3).Width(GridLengthHelper::FromValueAndType(places.empty() ? 0 : 1, GridUnitType::Star));
	Draw();
	if (south <= north) fit(south, west, north, east);
}

std::vector<Cartograph::Maps::Spot> Tracks::Places() const
{
	std::vector<Cartograph::Maps::Spot> places;
	if (m_open) for (auto const& p : m_open->gpx.places) places.push_back({ to_hstring(p.name), to_hstring(p.kind), p.latitude, p.longitude });
	return places;
}

fire_and_forget Tracks::Save()
{
	if (!m_open) co_return;
	auto const file = m_open->file;
	try
	{
		Pickers::FileSavePicker picker;
		picker.FileTypeChoices().Insert(L"GPX", single_threaded_vector<hstring>({ L".gpx" }));
		std::wstring name = m_open->name;
		std::replace_if(name.begin(), name.end(), [](wchar_t c) { return c < 32 || std::wstring_view(L"<>:\"/\\|?*").find(c) != std::wstring_view::npos; }, L'-');
		picker.SuggestedFileName(name);
		auto const to = co_await picker.PickSaveFileAsync();
		if (to) co_await FileIO::WriteTextAsync(to, to_hstring(Closed(ReadAll(file))));
	}
	catch (hresult_error const&) {} // already in the log
}

fire_and_forget Tracks::Share(Windows::ApplicationModel::DataTransfer::DataRequest request)
{
	if (!m_open) co_return;
	auto const waiting = request.GetDeferral();
	try
	{
		auto const path = PathOf(m_open->file);
		if (auto const text = ReadAll(m_open->file); text.find("</gpx>") == text.npos) std::ofstream(path, std::ios::binary) << Closed(text);
		request.Data().Properties().Title(m_open->name);
		auto const file = co_await StorageFile::GetFileFromPathAsync(path);
		request.Data().SetStorageItems(single_threaded_vector<IStorageItem>({ file }));
	}
	catch (hresult_error const&) {} // already in the log
	waiting.Complete();
}

void Tracks::Remove()
{
	if (!m_open) return;
	DeleteFileW(PathOf(m_open->file).c_str());
	m_known.erase(m_open->file);
	Close();
	Show();
}

// ---- the panel and the map ----

void Tracks::Draw()
{
	std::vector<double> places;
	auto const add = [](std::vector<double>& to, std::vector<TrackPoint> const& points, bool begins) {
		if (begins) to.insert(to.end(), { NAN, NAN });
		for (auto const& p : Thinned(points, 2)) to.insert(to.end(), { p.latitude, p.longitude });
	};
	if (m_open) for (auto const& part : m_open->gpx.parts) add(places, part, true);
	if (m_recording)
	{
		// It is drawn with each new point, so all but its end is thinned only once.
		constexpr size_t most = 200;
		auto const& parts = m_own.gpx.parts;
		auto const rest = [&](size_t count) { auto const from = parts[m_part].begin() + std::ptrdiff_t(m_from); return std::vector<TrackPoint>(from, from + std::ptrdiff_t(count)); };
		while (m_part < parts.size())
		{
			size_t const left = parts[m_part].size() - m_from;
			bool const ends = left <= most;
			if (ends && m_part + 1 == parts.size()) break;
			add(m_settled, rest(ends ? left : most), !m_from);
			if (ends) { ++m_part; m_from = 0; }
			else m_from += most - 1; // the next piece begins where this one ended
		}
		places.insert(places.end(), m_settled.begin(), m_settled.end());
		if (m_part < parts.size()) add(places, rest(parts[m_part].size() - m_from), !m_from);
	}
	m_map.ShowTracks(places);
}

void Tracks::Write()
{
	Find(L"TracksOn").Opacity(m_recording ? 1 : 0);
	auto const show = [this](wchar_t const* name, bool shown) { Find(name).Visibility(shown ? Visibility::Visible : Visibility::Collapsed); };
	auto const* track = m_open ? &*m_open : m_recording ? &m_own : nullptr;
	bool const own = track && track == &m_own, all = !track;
	show(L"TrackOpen", all);
	show(L"TrackFold", !all);
	show(L"TrackScroll", all);
	show(L"TrackFacts", !all && !m_folded);
	show(L"TrackRecord", all);
	show(L"TrackRunning", own && !m_folded);
	show(L"TrackActions", !all && !own && !m_folded);
	SetText(Find<TextBlock>(L"TrackFoldSign"), m_folded ? L"\uE70E" : L"\uE70D");
	if (m_shown && m_visible && own && !m_paused) m_ticking.Start();
	else m_ticking.Stop();
	if (all)
	{
		SetText(Find<TextBlock>(L"TrackName"), L"Tracks");
		SetText(Find<TextBlock>(L"TrackAbout"), m_known.empty() ? L"None yet" : std::to_wstring(m_known.size()));
		show(L"TrackAbout", true);
		return;
	}
	auto sums = own ? SumOf(m_own.gpx) : track->sums;
	if (own && !m_paused && !m_gap && !m_own.gpx.parts.empty()) sums.seconds += double(Seconds() - m_own.gpx.parts.back().back().time);
	SetText(Find<TextBlock>(L"TrackName"), track->name);
	double const left = m_back ? m_place.done : sums.meters - m_place.done;
	SetText(Find<TextBlock>(L"TrackAbout"), own ? m_paused ? L"Paused" : m_own.gpx.parts.empty() ? L"Locating\u2026" : L"Recording" : !m_at || (m_place.off <= 50 && left < 20) ? m_folded ? Line(sums) : L"" : m_place.off > 50 ? Length(m_place.off) + L" to the track" : Length(left) + L" left");
	show(L"TrackAbout", !Find<TextBlock>(L"TrackAbout").Text().empty());
	SetText(Find<TextBlock>(L"TrackLength"), Length(sums.meters));
	SetText(Find<TextBlock>(L"TrackTime"), sums.seconds > 0 ? TimeText(sums.seconds) : std::wstring());
	SetText(Find<TextBlock>(L"TrackClimb"), Climbs(sums));
	SetText(Find<TextBlock>(L"TrackPauseSign"), m_paused ? L"\uE768" : L"\uE769");
	Automation::AutomationProperties::SetName(Find(L"TrackPause"), m_paused ? L"Resume" : L"Pause");

	auto const heights = HeightsOf(track->gpx, 160);
	show(L"TrackHeights", heights.size() > 2);
	show(L"TrackHere", heights.size() > 2 && !own && m_at && m_place.off <= 50);
	auto const sides = Find<Grid>(L"TrackHere").ColumnDefinitions();
	sides.GetAt(0).Width(GridLengthHelper::FromValueAndType(m_place.done, GridUnitType::Star));
	sides.GetAt(1).Width(GridLengthHelper::FromValueAndType(std::max(1.0, sums.meters - m_place.done), GridUnitType::Star));
	if (heights.size() <= 2) return;
	auto const [low, high] = std::minmax_element(heights.begin(), heights.end());
	double const bottom = std::max(20.0, *high - *low) * 1.15; // a flat way looks flat
	Media::PointCollection points;
	points.Append({ 0, float(bottom) });
	for (size_t i = 0; i < heights.size(); ++i) points.Append({ float(i), float(*high - heights[i]) });
	points.Append({ float(heights.size() - 1), float(bottom) });
	Find<Shapes::Polygon>(L"TrackHeights").Points(points);
}
