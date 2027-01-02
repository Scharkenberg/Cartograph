#include "Glass.h"
#include <windows.graphics.effects.interop.h>
#include <winrt/Windows.Foundation.Metadata.h>
#include <winrt/Windows.Graphics.Effects.h>
#include <winrt/Windows.System.Power.h>
#include <winrt/Windows.UI.ViewManagement.h>

using namespace winrt;
using namespace Windows::UI::Composition;
namespace Abi = ABI::Windows::Graphics::Effects;

namespace
{
	// Direct2D's Gaussian blur in the form that Composition takes. AcrylicBrush came with build 16299, after the last phones.
	struct Blur : implements<Blur, Windows::Graphics::Effects::IGraphicsEffect, Windows::Graphics::Effects::IGraphicsEffectSource, Abi::IGraphicsEffectD2D1Interop>
	{
		hstring Name() const { return m_name; }
		void Name(hstring const& name) { m_name = name; }

		HRESULT __stdcall GetEffectId(GUID* id) noexcept override
		{
			*id = { 0x1feb6d69, 0x2fe6, 0x4ac9, { 0x8c, 0x58, 0x1d, 0x7f, 0x93, 0xe7, 0xa6, 0xa5 } }; // CLSID_D2D1GaussianBlur
			return S_OK;
		}
		HRESULT __stdcall GetNamedPropertyMapping(LPCWSTR, UINT*, Abi::GRAPHICS_EFFECT_PROPERTY_MAPPING*) noexcept override { return E_INVALIDARG; } // nothing is animated
		HRESULT __stdcall GetPropertyCount(UINT* count) noexcept override { *count = 3; return S_OK; }
		HRESULT __stdcall GetProperty(UINT index, ABI::Windows::Foundation::IPropertyValue** value) noexcept override try
		{
			using Windows::Foundation::PropertyValue;
			// How far in pixels, for speed, and with a hard edge, so that nothing dark comes in from outside.
			auto const made = index == 0 ? PropertyValue::CreateSingle(24) : PropertyValue::CreateUInt32(index == 1 ? 0 : 1);
			*value = static_cast<ABI::Windows::Foundation::IPropertyValue*>(detach_abi(made.as<Windows::Foundation::IPropertyValue>()));
			return S_OK;
		}
		catch (...) { return to_hresult(); }
		HRESULT __stdcall GetSource(UINT, Abi::IGraphicsEffectSource** source) noexcept override
		{
			*source = static_cast<Abi::IGraphicsEffectSource*>(detach_abi(Windows::Graphics::Effects::IGraphicsEffectSource(m_below)));
			return S_OK;
		}
		HRESULT __stdcall GetSourceCount(UINT* count) noexcept override { *count = 1; return S_OK; }

	private:
		hstring m_name;
		CompositionEffectSourceParameter m_below{ L"below" };
	};
}

Glass GlassNow()
{
	// Build 15063 tells whether effects are fast.
	static bool const can = Windows::Foundation::Metadata::ApiInformation::IsTypePresent(L"Windows.UI.Composition.CompositionCapabilities");
	using namespace Windows::System::Power;
	return can && PowerManager::EnergySaverStatus() != EnergySaverStatus::On && Windows::UI::ViewManagement::UISettings().AdvancedEffectsEnabled()
		&& CompositionCapabilities::GetForCurrentView().AreEffectsFast() ? Glass::Blurred : Glass::Clear;
}

CompositionBrush BlurBrush(Compositor const& compositor)
{
	auto const brush = compositor.CreateEffectFactory(make<Blur>()).CreateBrush();
	brush.SetSourceParameter(L"below", compositor.CreateBackdropBrush());
	return brush;
}
