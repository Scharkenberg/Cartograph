// Fetches vector tiles: from CARTO when there is a key, else from OpenFreeMap. Windows' own HTTP cache keeps them on
// disk for as long as each server allows.
#pragma once
#include "Common.h"
#include "core/Cover.h"
#include <atomic>
#include <functional>
#include <memory>
#include <mutex>
#include <span>
#include <winrt/Windows.Storage.Streams.h>
#include <winrt/Windows.Web.Http.h>

namespace carto
{
	struct Source
	{
		enum class Result { Ready, None, Retry, Changed }; // None: the server has no such tile. Changed: another server now

		// To keep tiles in files they stay as the server packed them, and pass by Windows' cache.
		explicit Source(winrt::hstring key, bool forFiles = false);

		// Calls back from any thread, with the tile: unzipped, or as the server packed it when it is for a file.
		using Done = std::function<void(Result, std::span<uint8_t const>)>;
		static winrt::fire_and_forget Fetch(std::shared_ptr<Source> self, TileId id, Done done);

		winrt::Windows::Foundation::IAsyncAction Learn(); // reads the server's description; throws when there is none

		bool IsCarto() const { return m_carto; }

		// False until the server's description has been read: one request at a time then, or each would ask for it.
		bool KnowsServer()
		{
			std::lock_guard const lock(m_lock);
			return !m_template.empty() && m_templateIsCarto == m_carto;
		}
		// The highest zoom that has tiles: each server's own.
		int MaxZoom() const { return m_maxZoom; }
		// The same, as last heard from either server.
		static int LastMaxZoom(bool carto) { return s_maxZoom[carto]; }

	private:
		auto Start(winrt::Windows::Foundation::Uri const& uri)
		{
			std::lock_guard const lock(m_startLock);
			return m_client.GetAsync(uri);
		}
		winrt::Windows::Foundation::IAsyncOperation<winrt::hstring> Address(TileId id, bool carto);

		static inline std::atomic<int> s_maxZoom[2]{ 14, 14 };
		bool m_forFiles;
		winrt::Windows::Web::Http::HttpClient m_client;
		winrt::hstring m_key;
		std::atomic<bool> m_carto;
		std::atomic<int> m_maxZoom{ 14 };
		std::mutex m_lock;
		std::mutex m_startLock; // HttpClient fails with E_CHANGED_STATE when two threads start a request at the same time
		std::wstring m_template;
		bool m_templateIsCarto{};
	};
}
