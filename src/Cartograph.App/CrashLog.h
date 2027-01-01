// A log in the app's folder that survives a crash, and the crash itself with its stack.
#pragma once
#include <string>

namespace crashlog
{
	void Start(); // first thing in the program
	void Write(std::wstring_view line) noexcept; // from any thread; on disk, or in the system's hands, when it returns

	// The app was sent to the background or came back. An app that ends while in front of the user has crashed.
	void InFront(bool value) noexcept;

	// The log of the last run when that run crashed, else empty.
	std::wstring const& LastCrash();

	std::wstring Current();
}
