#include "Source.h"
#include "Log.h"
#include "core/Region.h"
#include <algorithm>
#include <chrono>
#include <winrt/Windows.Data.Json.h>
#include <winrt/Windows.Web.Http.Filters.h>
#include <winrt/Windows.Web.Http.Headers.h>

using namespace winrt;
using namespace Windows::Foundation;
using namespace Windows::Web::Http;

namespace carto
{
	namespace
	{
		HttpClient MakeClient(bool forFiles)
		{
			if (!forFiles) return HttpClient();
			Filters::HttpBaseProtocolFilter filter;
			filter.AutomaticDecompression(false);
			filter.CacheControl().WriteBehavior(Filters::HttpCacheWriteBehavior::NoCache);
			HttpClient client(filter);
			client.DefaultRequestHeaders().AcceptEncoding().TryParseAdd(L"gzip");
			return client;
		}
	}

	Source::Source(hstring key, bool forFiles) : m_forFiles(forFiles), m_client(MakeClient(forFiles)), m_key(std::move(key)), m_carto(!m_key.empty())
	{
		m_client.DefaultRequestHeaders().UserAgent().TryParseAdd(L"Cartograph/0.1 (UWP map control)");
	}

	IAsyncAction Source::Learn() { co_await Address({}, m_carto); }

	// The tile's address, from the server's own description, which is read once.
	IAsyncOperation<hstring> Source::Address(TileId id, bool carto)
	{
		auto const withKey = [&](std::wstring url) {
			if (carto && url.find(L"key=") == url.npos) url += (url.find(L'?') == url.npos ? L"?key=" : L"&key=") + std::wstring(Uri::EscapeComponent(m_key));
			return url;
		};
		std::wstring url;
		{
			std::lock_guard const lock(m_lock);
			if (m_templateIsCarto == carto) url = m_template;
		}
		if (url.empty())
		{
			auto const about = withKey(carto ? L"https://tiles.basemaps.cartocdn.com/vector/carto.streets/v2/tiles.json" : L"https://tiles.openfreemap.org/planet");
			Log(L"source: asking %ls for its description", carto ? L"CARTO" : L"OpenFreeMap");
			auto const response = co_await Start(Uri(about));
			response.EnsureSuccessStatusCode();
			auto const packed = co_await response.Content().ReadAsBufferAsync();
			auto const text = Unzip({ packed.data(), packed.Length() });
			auto const json = Windows::Data::Json::JsonObject::Parse(to_hstring(std::string_view(reinterpret_cast<char const*>(text.data()), text.size())));
			url = json.GetNamedArray(L"tiles").GetStringAt(0);
			m_maxZoom = std::clamp(static_cast<int>(json.GetNamedNumber(L"maxzoom", 14)), 1, 16);
			s_maxZoom[carto] = m_maxZoom.load();
			Log(L"source: tiles to zoom %d at %ls", m_maxZoom.load(), url.substr(0, url.find(L'?')).c_str()); // what follows can hold the key
			std::lock_guard const lock(m_lock);
			m_template = url;
			m_templateIsCarto = carto;
		}
		auto const put = [&](std::wstring_view name, int value) {
			if (auto const at = url.find(name); at != url.npos) url.replace(at, name.size(), std::to_wstring(value));
		};
		put(L"{z}", id.z);
		put(L"{x}", id.x);
		put(L"{y}", id.y);
		co_return hstring(withKey(url));
	}

	fire_and_forget Source::Fetch(std::shared_ptr<Source> self, TileId id, Done done)
	{
		co_await resume_background();
		auto const start = std::chrono::steady_clock::now();
		int answer = 0;
		bool const carto = self->m_carto;
		Result result = Result::Retry;
		Windows::Storage::Streams::IBuffer data{ nullptr };
		bool refused = false;
		try
		{
			auto const url = co_await self->Address(id, carto);
			auto const response = co_await self->Start(Uri(url));
			auto const status = response.StatusCode();
			answer = static_cast<int>(status);
			if (status == HttpStatusCode::NoContent || status == HttpStatusCode::NotFound) result = Result::None;
			else if (response.IsSuccessStatusCode())
			{
				data = co_await response.Content().ReadAsBufferAsync();
				result = Result::Ready;
			}
			else refused = status == HttpStatusCode::Unauthorized || status == HttpStatusCode::Forbidden;
		}
		catch (hresult_error const& e)
		{
			Log(L"tile %d/%d/%d: 0x%08X %ls", id.z, id.x, id.y, static_cast<uint32_t>(e.code()), e.message().c_str());
			// The description itself was refused, or is gone: the status is in the error.
			for (uint32_t const status : { 401u, 403u, 404u, 410u }) refused = refused || e.code() == hresult(static_cast<int32_t>(0x80190000 + status));
		}
		if (refused && carto)
		{
			Log(L"source: CARTO refuses, going on with OpenFreeMap");
			self->m_carto = false;
			self->m_maxZoom = 14;
			result = Result::Changed;
		}
		if (!self->m_forFiles || result == Result::Retry) Log(L"tile %d/%d/%d: HTTP %d, %u bytes, %lld ms", id.z, id.x, id.y, answer, data ? data.Length() : 0,
			static_cast<long long>(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start).count()));
		try { done(result, data ? std::span<uint8_t const>(data.data(), data.Length()) : std::span<uint8_t const>()); }
		catch (...) { Log(L"tile %d/%d/%d: %ls", id.z, id.x, id.y, to_message().c_str()); }
	}
}
