// Reads directions aloud. The newest one wins. From Windows 10 1607 on it is heard with the screen off, too.
#pragma once
#include <string>
#include <winrt/Windows.Media.Playback.h>
#include <winrt/Windows.Media.SpeechSynthesis.h>
#include <winrt/Windows.UI.Xaml.Controls.h>

struct Voice
{
	explicit Voice(winrt::Windows::UI::Xaml::Controls::Panel const& host) : m_host(host) {}

	// Of the voice that the user chose in Windows.
	bool IsGerman();
	winrt::fire_and_forget Say(std::wstring text);
	void Stop();
	void InBackground(bool background);

private:
	bool Start();

	winrt::Windows::UI::Xaml::Controls::Panel m_host;
	winrt::Windows::Media::SpeechSynthesis::SpeechSynthesizer m_voice{ nullptr };
	winrt::Windows::Media::Playback::MediaPlayer m_player{ nullptr };
	winrt::Windows::UI::Xaml::Controls::MediaElement m_element{ nullptr }; // before 1607
	bool m_broken{};
	int m_said{};
};
