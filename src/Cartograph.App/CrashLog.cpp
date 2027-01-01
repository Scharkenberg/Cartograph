#include "CrashLog.h"
#include <windows.h>
#include <unknwn.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Storage.h>
#include <cwchar>
#include <algorithm>
#include <exception>
#include <mutex>
#include <vector>

namespace crashlog
{
	namespace
	{
		constexpr wchar_t Crashed[] = L"CRASH", Away[] = L"-- in the background", Back[] = L"-- in front";
		constexpr LONGLONG Limit = 1 << 20; // bytes of one run
		constexpr size_t Kept = 8;          // runs

		HANDLE g_file = INVALID_HANDLE_VALUE, g_touched = nullptr;
		std::wstring g_folder;
		std::vector<std::wstring> g_runs;
		LONGLONG g_written{};
		ULONGLONG g_start{};
		SRWLOCK g_lock = SRWLOCK_INIT;

		// Looked up at run time: old builds keep these in other libraries than the SDK says.
		using CaptureFn = USHORT(WINAPI*)(ULONG, ULONG, PVOID*, PULONG);
		using HeaderFn = PVOID(WINAPI*)(PVOID, PVOID*);
		using NameFn = DWORD(WINAPI*)(HMODULE, LPWSTR, DWORD);
		using VectoredFn = PVOID(WINAPI*)(ULONG, PVECTORED_EXCEPTION_HANDLER);
		using FilterFn = LPTOP_LEVEL_EXCEPTION_FILTER(WINAPI*)(LPTOP_LEVEL_EXCEPTION_FILTER);
		CaptureFn g_capture;
		HeaderFn g_header;
		NameFn g_name;

		// The SDK keeps GetModuleHandleW from apps, but the library that holds GetTickCount64 has it.
		HMODULE Library(wchar_t const* name)
		{
			MEMORY_BASIC_INFORMATION about{};
			if (!VirtualQuery(reinterpret_cast<void const*>(&GetTickCount64), &about, sizeof about)) return nullptr;
			auto const handle = reinterpret_cast<HMODULE(WINAPI*)(LPCWSTR)>(reinterpret_cast<void*>(GetProcAddress(static_cast<HMODULE>(about.AllocationBase), "GetModuleHandleW")));
			return handle ? handle(name) : nullptr;
		}

		template <class F> void Find(F& f, char const* name)
		{
			for (wchar_t const* library : { L"ntdll.dll", L"kernelbase.dll", L"kernel32.dll" })
				if (HMODULE const m = Library(library))
					if ((f = reinterpret_cast<F>(reinterpret_cast<void*>(GetProcAddress(m, name)))) != nullptr) return;
		}

		// Windows keeps the end of a file in memory for a while, and loses it when it goes down itself. So every touch sends
		// the log to the disk, on a thread and a handle of its own: a touch must not wait for that.
		DWORD WINAPI Keep(void* file) noexcept
		{
			while (WaitForSingleObjectEx(g_touched, INFINITE, FALSE) == WAIT_OBJECT_0) FlushFileBuffers(file);
			return 0;
		}

		// "Cartograph.Maps.dll+1A2B0"
		void WriteAddress(wchar_t const* label, void* address) noexcept
		{
			wchar_t line[400], path[260]{};
			void* base = nullptr;
			if (g_header) g_header(address, &base);
			if (base && g_name) g_name(static_cast<HMODULE>(base), path, 259);
			wchar_t const* const slash = wcsrchr(path, L'\\');
			_snwprintf_s(line, _TRUNCATE, L"  %ls %p %ls+%IX", label, address, slash ? slash + 1 : path, reinterpret_cast<size_t>(address) - reinterpret_cast<size_t>(base));
			Write(line);
		}

		void WriteStack() noexcept
		{
			if (!g_capture) return;
			void* frames[40];
			USHORT const n = g_capture(1, 40, frames, nullptr);
			for (USHORT i = 0; i < n; ++i) WriteAddress(L"at", frames[i]);
		}

		void WriteException(EXCEPTION_RECORD const& e) noexcept
		{
			wchar_t line[200];
			_snwprintf_s(line, _TRUNCATE, L"%ls: exception 0x%08X, %ls %p", Crashed, e.ExceptionCode,
				e.ExceptionCode == EXCEPTION_ACCESS_VIOLATION && e.NumberParameters > 1 ? (e.ExceptionInformation[0] == 1 ? L"writing" : e.ExceptionInformation[0] == 8 ? L"running" : L"reading") : L"flags",
				e.NumberParameters > 1 ? reinterpret_cast<void*>(e.ExceptionInformation[1]) : nullptr);
			Write(line);
			WriteAddress(L"in", e.ExceptionAddress);
			WriteStack();
		}

		// Only what no program survives; other exceptions are part of normal work.
		LONG CALLBACK OnException(EXCEPTION_POINTERS* p)
		{
			switch (p->ExceptionRecord->ExceptionCode)
			{
			case EXCEPTION_ILLEGAL_INSTRUCTION: // Microsoft's start code tries one on ARM64 to learn about the processor
				Write(L"unknown instruction, which may be part of a test:");
				WriteAddress(L"in", p->ExceptionRecord->ExceptionAddress);
				break;
			case EXCEPTION_ACCESS_VIOLATION: case EXCEPTION_STACK_OVERFLOW: case EXCEPTION_IN_PAGE_ERROR:
			case EXCEPTION_DATATYPE_MISALIGNMENT: case EXCEPTION_PRIV_INSTRUCTION: case EXCEPTION_INT_DIVIDE_BY_ZERO: case 0xC06D007E: case 0xC06D007F: // the last two: a library or function that is missing
				static LONG count;
				if (InterlockedIncrement(&count) <= 3) WriteException(*p->ExceptionRecord);
			}
			return EXCEPTION_CONTINUE_SEARCH;
		}

		LONG WINAPI OnUnhandled(EXCEPTION_POINTERS* p)
		{
			WriteException(*p->ExceptionRecord);
			return EXCEPTION_CONTINUE_SEARCH;
		}

		[[noreturn]] void OnTerminate()
		{
			std::wstring why = L"no exception";
			if (std::current_exception())
			{
				try { throw; }
				catch (winrt::hresult_error const& e) { wchar_t code[16]; swprintf_s(code, L"0x%08X ", static_cast<uint32_t>(e.code())); why = code + std::wstring(e.message()); }
				catch (std::exception const& e) { why = winrt::to_hstring(e.what()); }
				catch (...) { why = L"unknown exception"; }
			}
			Write(std::wstring(Crashed) + L": terminated, " + why);
			WriteStack();
			abort();
		}

		void __stdcall OnThrown(uint32_t line, char const* file, char const*, void* address, winrt::hresult const result) noexcept
		{
			wchar_t text[300];
			_snwprintf_s(text, _TRUNCATE, L"error 0x%08X raised in the app, %hs:%u", static_cast<uint32_t>(result), file ? file : "", line);
			Write(text);
			WriteAddress(L"at", address);
		}

		std::wstring ReadAll(std::wstring const& path)
		{
			HANDLE const f = CreateFile2(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, OPEN_EXISTING, nullptr);
			if (f == INVALID_HANDLE_VALUE) return {};
			std::string text;
			char block[4096];
			DWORD n = 0;
			while (ReadFile(f, block, sizeof block, &n, nullptr) && n) text.append(block, n);
			CloseHandle(f);
			return std::wstring(winrt::to_hstring(text));
		}
	}

	void Start()
	{
		g_start = GetTickCount64();
		g_folder = std::wstring(winrt::Windows::Storage::ApplicationData::Current().LocalFolder().Path()) + L"\\logs\\";
		CreateDirectoryW(g_folder.c_str(), nullptr);
		WIN32_FIND_DATAW found;
		if (HANDLE const search = FindFirstFileExW((g_folder + L"*.txt").c_str(), FindExInfoBasic, &found, FindExSearchNameMatch, nullptr, 0); search != INVALID_HANDLE_VALUE)
		{
			do g_runs.emplace_back(found.cFileName, wcslen(found.cFileName) - 4);
			while (FindNextFileW(search, &found));
			FindClose(search);
		}
		SYSTEMTIME t;
		GetLocalTime(&t);
		wchar_t name[40];
		swprintf_s(name, L"%04u-%02u-%02u %02u.%02u.%02u.%03u", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond, t.wMilliseconds);
		std::sort(g_runs.begin(), g_runs.end(), std::greater<>());
		g_runs.insert(g_runs.begin(), name);
		for (; g_runs.size() > Kept; g_runs.pop_back()) DeleteFileW((g_folder + g_runs.back() + L".txt").c_str());
		std::wstring const path = g_folder + name + L".txt";
		g_file = CreateFile2(path.c_str(), GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, CREATE_ALWAYS, nullptr);
		HANDLE const same = CreateFile2(path.c_str(), GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, OPEN_EXISTING, nullptr);
		g_touched = CreateEventExW(nullptr, nullptr, 0, EVENT_MODIFY_STATE | SYNCHRONIZE);
		if (same != INVALID_HANDLE_VALUE && g_touched)
			if (HANDLE const thread = CreateThread(nullptr, 0, Keep, same, 0, nullptr)) CloseHandle(thread);

		Find(g_capture, "RtlCaptureStackBackTrace");
		Find(g_header, "RtlPcToFileHeader");
		Find(g_name, "GetModuleFileNameW");
		VectoredFn vectored{};
		FilterFn filter{};
		Find(vectored, "AddVectoredExceptionHandler");
		Find(filter, "SetUnhandledExceptionFilter");
		if (vectored) vectored(1, OnException);
		if (filter) filter(OnUnhandled);
		std::set_terminate(OnTerminate);
		winrt_throw_hresult_handler = OnThrown;
		if (!vectored || !filter || !g_capture || !g_header) Write(L"log: parts of the crash handler are missing on this system");
	}

	void Write(std::wstring_view line) noexcept
	{
		if (g_file == INVALID_HANDLE_VALUE) return;
		wchar_t wide[1000];
		int const n = _snwprintf_s(wide, _TRUNCATE, L"%8.3f %5u %.*ls\r\n", (GetTickCount64() - g_start) / 1000.0, GetCurrentThreadId(), int(std::min<size_t>(line.size(), 900)), line.data());
		char bytes[3000];
		int const size = WideCharToMultiByte(CP_UTF8, 0, wide, n < 0 ? int(wcslen(wide)) : n, bytes, sizeof bytes, nullptr, nullptr);
		if (size <= 0) return;
		AcquireSRWLockExclusive(&g_lock);
		if (g_written < Limit || line.starts_with(Crashed) || line.starts_with(L"  ") || line.starts_with(L"--"))
		{
			DWORD done = 0;
			WriteFile(g_file, bytes, DWORD(size), &done, nullptr);
			g_written += done;
		}
		ReleaseSRWLockExclusive(&g_lock);
		if (g_touched && line.starts_with(L"touch")) SetEvent(g_touched);
	}

	uint64_t InstalledMemory() noexcept
	{
		BOOL(WINAPI* status)(LPMEMORYSTATUSEX) = nullptr;
		Find(status, "GlobalMemoryStatusEx");
		MEMORYSTATUSEX memory{ sizeof memory };
		return status && status(&memory) ? memory.ullTotalPhys >> 20 : 0;
	}

	void InFront(bool value) noexcept { Write(value ? Back : Away); }

	std::vector<std::wstring> const& Runs() { return g_runs; }

	std::wstring Read(size_t run) { return ReadAll(g_folder + g_runs.at(run) + L".txt"); }

	bool EndedBadly(std::wstring const& log)
	{
		size_t const away = log.rfind(Away), back = log.rfind(Back);
		return log.find(Crashed) != log.npos || away == log.npos || (back != log.npos && back > away);
	}
}
