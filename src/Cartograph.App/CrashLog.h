// A log in the app's folder that survives a crash, and the crash itself with its stack.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace crashlog
{
	void Start(); // first thing in the program
	void Write(std::wstring_view line) noexcept; // from any thread; on disk, or in the system's hands, when it returns

	// The app was sent to the background or came back. An app that ends while in front of the user has crashed.
	void InFront(bool value) noexcept;

	uint64_t InstalledMemory() noexcept; // in MB, as Windows sees it; 0 if it does not tell

	// The runs that still have a log, newest first; the first is this one. Each is named after the time it began.
	std::vector<std::wstring> const& Runs();
	std::wstring Read(size_t run);

	// Whether a run ended while it was in front of the user: by a crash, or with the whole system.
	bool EndedBadly(std::wstring const& log);
}
