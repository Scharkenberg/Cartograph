// Toolchain probe: XAML + SwapChainPanel + Direct3D 11 at feature level 9_3, C++/WinRT, no product code.
#include <d3d11_2.h>
#include <dxgi1_3.h>
#include <d3dcompiler.h>
#include <windows.ui.xaml.media.dxinterop.h>
#include <winrt/Windows.ApplicationModel.Activation.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.UI.Xaml.h>
#include <winrt/Windows.UI.Xaml.Controls.h>

using namespace winrt;
using namespace Windows::UI::Xaml;

struct App : ApplicationT<App>
{
	Controls::SwapChainPanel panel;
	com_ptr<IDXGISwapChain1> chain;

	void OnLaunched(Windows::ApplicationModel::Activation::LaunchActivatedEventArgs const&)
	{
		D3D_FEATURE_LEVEL levels[]{ D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_0, D3D_FEATURE_LEVEL_9_3 };
		com_ptr<ID3D11Device> device;
		com_ptr<ID3D11DeviceContext> context;
		check_hresult(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT,
			levels, 3, D3D11_SDK_VERSION, device.put(), nullptr, context.put()));

		com_ptr<IDXGIAdapter> adapter;
		check_hresult(device.as<IDXGIDevice>()->GetAdapter(adapter.put()));
		com_ptr<IDXGIFactory2> factory;
		check_hresult(adapter->GetParent(IID_PPV_ARGS(factory.put())));

		DXGI_SWAP_CHAIN_DESC1 desc{};
		desc.Width = desc.Height = 256;
		desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
		desc.SampleDesc.Count = 1;
		desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
		desc.BufferCount = 2;
		desc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL;
		check_hresult(factory->CreateSwapChainForComposition(device.get(), &desc, nullptr, chain.put()));
		check_hresult(panel.as<ISwapChainPanelNative>()->SetSwapChain(chain.get()));

		com_ptr<ID3D11Texture2D> back;
		check_hresult(chain->GetBuffer(0, IID_PPV_ARGS(back.put())));
		com_ptr<ID3D11RenderTargetView> view;
		check_hresult(device->CreateRenderTargetView(back.get(), nullptr, view.put()));
		float const color[]{ 0.1f, 0.4f, 0.6f, 1 };
		context->ClearRenderTargetView(view.get(), color);
		check_hresult(chain->Present(1, 0));

		Window::Current().Content(panel);
		Window::Current().Activate();
	}
};

int __stdcall wWinMain(HINSTANCE, HINSTANCE, PWSTR, int)
{
	init_apartment();
	Application::Start([](auto&&) { make<App>(); });
}
