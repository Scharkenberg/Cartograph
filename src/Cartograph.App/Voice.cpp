#include "Voice.h"
#include "CrashLog.h"
#include <winrt/Windows.Foundation.Metadata.h>
#include <winrt/Windows.Media.Core.h>

using namespace winrt;
using namespace Windows::Media::Playback;
using namespace Windows::Media::SpeechSynthesis;
using namespace Windows::UI::Xaml::Controls;

bool Voice::Start()
{
	if (m_voice || m_broken) return !m_broken;
	try
	{
		m_voice = SpeechSynthesizer();
		if (!m_voice.Voice()) throw_hresult(HRESULT_FROM_WIN32(ERROR_NOT_FOUND));
		if (Windows::Foundation::Metadata::ApiInformation::IsTypePresent(L"Windows.Media.Playback.MediaPlaybackCommandManager"))
		{
			m_player = MediaPlayer();
			m_player.AudioCategory(MediaPlayerAudioCategory::Speech);
			m_player.CommandManager().IsEnabled(false); // music keeps its buttons
		}
		else
		{
			m_element = MediaElement();
			m_element.AudioCategory(Windows::UI::Xaml::Media::AudioCategory::Speech);
			m_host.Children().Append(m_element);
		}
	}
	catch (hresult_error const&) // no voices on this device; already in the log
	{
		m_broken = true;
		m_voice = nullptr;
	}
	return !m_broken;
}

bool Voice::IsGerman() { return Start() && std::wstring_view(m_voice.Voice().Language()).starts_with(L"de"); }

fire_and_forget Voice::Say(std::wstring text)
{
	if (!Start()) co_return;
	int const mine = ++m_said;
	try
	{
		auto const stream = co_await m_voice.SynthesizeTextToStreamAsync(text);
		if (mine != m_said) co_return;
		if (m_player)
		{
			m_player.Source(Windows::Media::Core::MediaSource::CreateFromStream(stream, stream.ContentType()));
			m_player.Play();
		}
		else m_element.SetSource(stream, stream.ContentType());
	}
	catch (hresult_error const&) {} // already in the log
}

void Voice::Stop()
{
	++m_said;
	try
	{
		if (m_player) m_player.Pause();
		if (m_element) m_element.Stop();
	}
	catch (hresult_error const&) {}
}

// Windows plays sound in the background only for who shows up in its media controls.
void Voice::InBackground(bool background) { if (m_player) m_player.CommandManager().IsEnabled(background); }
