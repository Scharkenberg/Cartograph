// Where the user went: records a track, also with the screen off, and keeps and shows others from .gpx files.
// All of them are files in LocalState\tracks. One that is being recorded is written as it grows, so that a crash costs little.
#pragma once
#include "Gpx.h"
#include "Location.h"
#include <fstream>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>
#include <winrt/Cartograph.Maps.h>
#include <winrt/Windows.ApplicationModel.DataTransfer.h>
#include <winrt/Windows.Storage.h>
#include <winrt/Windows.UI.Xaml.Controls.h>

struct Tracks
{
	Tracks(winrt::Cartograph::Maps::MapView map, winrt::Windows::UI::Xaml::Controls::Grid root, Location& location);

	std::function<void()> left;    // the panel is to be closed
	std::function<void()> entered; // it is to be opened
	std::function<void(std::vector<winrt::Cartograph::Maps::Spot> const&)> keep; // the places of a file among the user's own
	std::function<void(double south, double west, double north, double east)> fit; // the map to what it shows

	void Show();     // what the panel holds: all tracks, or the one that is open
	void Hide() { m_shown = false; m_ticking.Stop(); }
	void Back();     // from the open one to all, and from there out of the panel
	bool IsOpen() const { return m_open.has_value(); } // and on the map
	bool IsRecording() const { return m_recording; }
	void Record();
	void Stop();
	winrt::fire_and_forget Open(winrt::Windows::Storage::StorageFile file); // keeps a copy
	winrt::fire_and_forget Share(winrt::Windows::ApplicationModel::DataTransfer::DataRequest request);

	void Moved(double latitude, double longitude, double accuracy, double height);
	void SetVisible(bool visible);

private:
	using Element = winrt::Windows::UI::Xaml::FrameworkElement;
	template <typename T = Element> T Find(wchar_t const* name) const { return m_root.FindName(name).as<T>(); }
	struct Track { std::wstring file, name; Gpx gpx; TrackSums sums; };

	std::vector<winrt::Cartograph::Maps::Spot> Places() const; // of the open one
	winrt::fire_and_forget List();
	winrt::fire_and_forget Pick();
	winrt::fire_and_forget Save();
	winrt::fire_and_forget Open(std::wstring file);
	void Remove();
	void Write();
	void Draw();
	void Place(double latitude, double longitude);
	void Flush();
	void Close(); // the open one

	winrt::Cartograph::Maps::MapView m_map;
	winrt::Windows::UI::Xaml::Controls::Grid m_root;
	Location& m_location;
	winrt::Windows::UI::Xaml::DispatcherTimer m_ticking; // the time of a recording, while it is seen
	std::optional<Track> m_open;
	std::map<std::wstring, std::pair<std::wstring, TrackSums>> m_known; // name and sums by file, so that each is read once
	std::optional<TrackPoint> m_at; // the user, when the open track was last compared with it
	TrackPlace m_place{}; // on it
	bool m_back{}; // and walks towards its start
	int m_lists{};

	Track m_own; // being recorded
	std::vector<double> m_settled; // its line as it is drawn, up to the point m_from of its part m_part
	size_t m_part{}, m_from{};
	std::ofstream m_file;
	std::string m_unwritten;
	int m_waiting{}; // points in it
	bool m_recording{}, m_paused{}, m_gap{}, m_folded{}, m_visible{ true }, m_shown{}; // gap: the next point begins another part
};
