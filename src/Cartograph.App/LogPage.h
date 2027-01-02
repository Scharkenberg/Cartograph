// The logs of the last runs, in the look of the app. It needs no map, as it also opens after a crash, before there is one.
#pragma once
#include <unknwn.h>
#include <inspectable.h>
#include <functional>
#include <string>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.UI.Xaml.Controls.h>

struct LogPage
{
	LogPage(size_t run, bool dark, std::function<void()> close);
	winrt::Windows::UI::Xaml::Controls::Grid Root() const { return m_root; }
	void Renew(); // this run's log has grown

private:
	template <typename T> T Find(wchar_t const* name) const { return m_root.FindName(name).as<T>(); }
	void Show(size_t run);
	void List();
	static winrt::fire_and_forget Save(std::wstring log, winrt::Windows::UI::Xaml::Controls::TextBlock sign);

	winrt::Windows::UI::Xaml::Controls::Grid m_root{ nullptr };
	std::wstring m_log;
	bool m_dark;
};
