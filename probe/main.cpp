// Toolchain probe: XAML + SwapChainPanel + Direct3D 11 in C++/WinRT, no product code.
// Shows a blue square, what draws it, the Windows build, and whether both tile servers can be reached over HTTPS.
#include <d3d11_2.h>
#include <dxgi1_3.h>
#include <windows.ui.xaml.media.dxinterop.h>
#include <winrt/Windows.ApplicationModel.h>
#include <winrt/Windows.ApplicationModel.Activation.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.System.Profile.h>
#include <winrt/Windows.UI.Xaml.h>
#include <winrt/Windows.UI.Xaml.Controls.h>
#include <winrt/Windows.Web.Http.h>
#include <cwchar>
#include <string>

using namespace winrt;
using namespace Windows::UI::Xaml;
namespace Http = Windows::Web::Http;

std::wstring Hex(uint32_t value)
{
	wchar_t text[11];
	swprintf_s(text, L"0x%08X", value);
	return text;
}

std::wstring Describe(hresult_error const& e)
{
	return L"FAILED " + Hex(static_cast<uint32_t>(e.code())) + L" " + e.message().c_str();
}

std::wstring System()
{
	auto const info = Windows::System::Profile::AnalyticsInfo::VersionInfo();
	uint64_t const v = std::wcstoull(info.DeviceFamilyVersion().c_str(), nullptr, 10);
	wchar_t const* arch =
#if defined(_M_ARM64)
		L"ARM64";
#elif defined(_M_ARM)
		L"ARM32";
#else
		L"x86";
#endif
	return std::wstring(info.DeviceFamily()) + L" " + std::to_wstring(v >> 48) + L"." + std::to_wstring(v >> 32 & 0xFFFF)
		+ L"." + std::to_wstring(v >> 16 & 0xFFFF) + L"." + std::to_wstring(v & 0xFFFF) + L"\nPackage: " + arch;
}

// Draws the square and says which adapter did it.
std::wstring Draw(Controls::SwapChainPanel const& panel)
{
	D3D_FEATURE_LEVEL const levels[]{ D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_1, D3D_FEATURE_LEVEL_10_0, D3D_FEATURE_LEVEL_9_3 };
	com_ptr<ID3D11Device> device;
	com_ptr<ID3D11DeviceContext> context;
	std::wstring driver = L"hardware";
	auto const create = [&](D3D_DRIVER_TYPE type) {
		return D3D11CreateDevice(nullptr, type, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT,
			levels, ARRAYSIZE(levels), D3D11_SDK_VERSION, device.put(), nullptr, context.put());
	};
	if (HRESULT const hr = create(D3D_DRIVER_TYPE_HARDWARE); FAILED(hr))
	{
		driver = L"WARP, because hardware failed with " + Hex(static_cast<uint32_t>(hr));
		check_hresult(create(D3D_DRIVER_TYPE_WARP));
	}

	com_ptr<IDXGIAdapter> adapter;
	check_hresult(device.as<IDXGIDevice>()->GetAdapter(adapter.put()));
	DXGI_ADAPTER_DESC1 about{};
	check_hresult(adapter.as<IDXGIAdapter1>()->GetDesc1(&about));
	com_ptr<IDXGIFactory2> factory;
	check_hresult(adapter->GetParent(IID_PPV_ARGS(factory.put())));

	DXGI_SWAP_CHAIN_DESC1 desc{};
	desc.Width = desc.Height = 256;
	desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
	desc.SampleDesc.Count = 1;
	desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
	desc.BufferCount = 2;
	desc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL;
	com_ptr<IDXGISwapChain1> chain;
	check_hresult(factory->CreateSwapChainForComposition(device.get(), &desc, nullptr, chain.put()));
	check_hresult(panel.as<ISwapChainPanelNative>()->SetSwapChain(chain.get()));

	com_ptr<ID3D11Texture2D> back;
	check_hresult(chain->GetBuffer(0, IID_PPV_ARGS(back.put())));
	com_ptr<ID3D11RenderTargetView> view;
	check_hresult(device->CreateRenderTargetView(back.get(), nullptr, view.put()));
	float const color[]{ 0.1f, 0.4f, 0.6f, 1 };
	context->ClearRenderTargetView(view.get(), color);
	check_hresult(chain->Present(1, 0));

	uint32_t const level = device->GetFeatureLevel();
	return std::wstring(about.Description) + L"\nDriver: " + driver
		+ (about.Flags & DXGI_ADAPTER_FLAG_SOFTWARE ? L" (software adapter)" : L"")
		+ L"\nFeature level: " + std::to_wstring(level >> 12) + L"_" + std::to_wstring(level >> 8 & 0xF);
}

// Any HTTP status means that the secure connection itself worked.
fire_and_forget Reach(Controls::TextBlock line, std::wstring name, hstring url)
{
	line.Text(name + L": connecting");
	std::wstring result;
	try
	{
		Http::HttpClient client;
		auto const response = co_await client.GetAsync(Windows::Foundation::Uri(url), Http::HttpCompletionOption::ResponseHeadersRead);
		result = L"connected, HTTP " + std::to_wstring(static_cast<int>(response.StatusCode()));
	}
	catch (hresult_error const& e) { result = Describe(e); }
	line.Text(name + L": " + result);
}

struct App : ApplicationT<App>
{
	void OnLaunched(Windows::ApplicationModel::Activation::LaunchActivatedEventArgs const&)
	{
		Controls::StackPanel root;
		root.Margin({ 16, 40, 16, 16 });
		Controls::SwapChainPanel panel;
		panel.Width(256);
		panel.Height(256);
		panel.HorizontalAlignment(HorizontalAlignment::Left);
		root.Children().Append(panel);
		auto const line = [&](std::wstring const& text) {
			Controls::TextBlock block;
			block.Text(text);
			block.TextWrapping(TextWrapping::Wrap);
			block.Margin({ 0, 12, 0, 0 });
			root.Children().Append(block);
			return block;
		};

		line(L"Windows: " + System());
		std::wstring graphics;
		try { graphics = Draw(panel); }
		catch (hresult_error const& e) { graphics = Describe(e); }
		line(L"Graphics: " + graphics);
		Reach(line(L""), L"OpenFreeMap", L"https://tiles.openfreemap.org/styles/positron");
		Reach(line(L""), L"CARTO", L"https://tiles.basemaps.cartocdn.com/vector/carto.streets/v1/tiles.json");

		Window::Current().Content(root);
		Window::Current().Activate();
	}
};

int __stdcall wWinMain(HINSTANCE, HINSTANCE, PWSTR, int)
{
	init_apartment();
	Application::Start([](auto&&) { make<App>(); });
}
