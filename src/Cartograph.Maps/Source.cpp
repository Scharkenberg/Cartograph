#include "Source.h"
#include <winrt/Windows.Data.Json.h>
#include <winrt/Windows.Web.Http.Headers.h>

using namespace winrt;
using namespace Windows::Foundation;
using namespace Windows::Web::Http;

namespace carto
{
	Source::Source(hstring key) : m_key(std::move(key)), m_carto(!m_key.empty())
	{
		m_client.DefaultRequestHeaders().UserAgent().TryParseAdd(L"Cartograph/0.1 (UWP map control)");
	}

	// The tile's address, from the server's own description, which is read once.
	IAsyncOperation<hstring> Source::Address(TileId id, bool carto)
	{
		auto const withKey = [&](std::wstring url) {
			if (carto) url += (url.find(L'?') == url.npos ? L"?key=" : L"&key=") + std::wstring(Uri::EscapeComponent(m_key));
			return url;
		};
		std::wstring url;
		{
			std::lock_guard const lock(m_lock);
			if (m_templateIsCarto == carto) url = m_template;
		}
		if (url.empty())
		{
			auto const about = withKey(carto ? L"https://tiles.basemaps.cartocdn.com/vector/carto.streets/v1/tiles.json" : L"https://tiles.openfreemap.org/planet");
			auto const text = co_await m_client.GetStringAsync(Uri(about));
			url = Windows::Data::Json::JsonObject::Parse(text).GetNamedArray(L"tiles").GetStringAt(0);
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
		bool const carto = self->m_carto;
		Result result = Result::Retry;
		Windows::Storage::Streams::IBuffer data{ nullptr };
		bool refused = false;
		try
		{
			auto const url = co_await self->Address(id, carto);
			auto const response = co_await self->m_client.GetAsync(Uri(url));
			auto const status = response.StatusCode();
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
			// The description itself was refused: the status is in the error.
			refused = e.code() == hresult(static_cast<int32_t>(0x80190191)) || e.code() == hresult(static_cast<int32_t>(0x80190193));
		}
		if (refused && carto)
		{
			self->m_carto = false;
			result = Result::Changed;
		}
		done(result, data);
	}
}
