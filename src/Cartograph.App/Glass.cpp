#include "Glass.h"
#include <vector>
#include <windows.graphics.effects.interop.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Foundation.Metadata.h>
#include <winrt/Windows.Graphics.Effects.h>
#include <winrt/Windows.System.Power.h>
#include <winrt/Windows.UI.ViewManagement.h>

using namespace winrt;
using namespace Windows::UI::Composition;
namespace Abi = ABI::Windows::Graphics::Effects;

namespace
{
	using Windows::Foundation::IPropertyValue;
	using Windows::Foundation::PropertyValue;
	using Windows::Graphics::Effects::IGraphicsEffectSource;

	// One of Direct2D's effects in the form that Composition takes. AcrylicBrush came with build 16299, after the last phones.
	struct Effect : implements<Effect, Windows::Graphics::Effects::IGraphicsEffect, IGraphicsEffectSource, Abi::IGraphicsEffectD2D1Interop>
	{
		Effect(GUID const& id, std::vector<IPropertyValue> values, IGraphicsEffectSource const& source) : m_id(id), m_values(std::move(values)), m_source(source) {}

		hstring Name() const { return m_name; }
		void Name(hstring const& name) { m_name = name; }

		HRESULT __stdcall GetEffectId(GUID* id) noexcept override { *id = m_id; return S_OK; }
		HRESULT __stdcall GetNamedPropertyMapping(LPCWSTR, UINT*, Abi::GRAPHICS_EFFECT_PROPERTY_MAPPING*) noexcept override { return E_INVALIDARG; } // nothing is animated
		HRESULT __stdcall GetPropertyCount(UINT* count) noexcept override { *count = static_cast<UINT>(m_values.size()); return S_OK; }
		HRESULT __stdcall GetProperty(UINT index, ABI::Windows::Foundation::IPropertyValue** value) noexcept override
		{
			if (index >= m_values.size()) return E_BOUNDS;
			*value = static_cast<ABI::Windows::Foundation::IPropertyValue*>(detach_abi(IPropertyValue(m_values[index])));
			return S_OK;
		}
		HRESULT __stdcall GetSource(UINT, Abi::IGraphicsEffectSource** source) noexcept override
		{
			*source = static_cast<Abi::IGraphicsEffectSource*>(detach_abi(IGraphicsEffectSource(m_source)));
			return S_OK;
		}
		HRESULT __stdcall GetSourceCount(UINT* count) noexcept override { *count = 1; return S_OK; }

	private:
		GUID m_id;
		std::vector<IPropertyValue> m_values;
		IGraphicsEffectSource m_source;
		hstring m_name;
	};

	IPropertyValue Value(Windows::Foundation::IInspectable const& value) { return value.as<IPropertyValue>(); }
}

Glass GlassNow(std::wstring& why)
{
	// Build 15063 tells whether effects are fast.
	static bool const can = Windows::Foundation::Metadata::ApiInformation::IsTypePresent(L"Windows.UI.Composition.CompositionCapabilities");
	using namespace Windows::System::Power;
	why = !can ? L"Windows is older than 15063" : PowerManager::EnergySaverStatus() == EnergySaverStatus::On ? L"battery saver" : !Windows::UI::ViewManagement::UISettings().AdvancedEffectsEnabled() ? L"transparency is off in Windows"
		: !CompositionCapabilities::GetForCurrentView().AreEffectsFast() ? L"Windows calls effects slow" : L"";
	return why.empty() ? Glass::Blurred : Glass::Clear;
}

CompositionBrush BlurBrush(Compositor const& compositor, bool dark)
{
	// How far in pixels, for speed, and with a hard edge, so that nothing dark comes in from outside.
	auto const blur = make<Effect>(GUID{ 0x1feb6d69, 0x2fe6, 0x4ac9, { 0x8c, 0x58, 0x1d, 0x7f, 0x93, 0xe7, 0xa6, 0xa5 } }, // CLSID_D2D1GaussianBlur
		std::vector{ Value(PropertyValue::CreateSingle(20)), Value(PropertyValue::CreateUInt32(0)), Value(PropertyValue::CreateUInt32(1)) }, CompositionEffectSourceParameter(L"below"));
	// The map is pale, or nearly black, so below a tint only stronger colors are seen: how much stronger, and how much brighter.
	float const strong = dark ? 1.8f : 2.2f, bright = dark ? 1.5f : 1;
	float const red = 0.213f * (1 - strong), green = 0.715f * (1 - strong), blue = 0.072f * (1 - strong);
	float const matrix[20]{
		(red + strong) * bright, red * bright, red * bright, 0,
		green * bright, (green + strong) * bright, green * bright, 0,
		blue * bright, blue * bright, (blue + strong) * bright, 0,
		0, 0, 0, 1,
		0, 0, 0, 0 };
	auto const colors = make<Effect>(GUID{ 0x921f03d6, 0x641c, 0x47df, { 0x85, 0x2d, 0xb4, 0xbb, 0x61, 0x53, 0xae, 0x11 } }, // CLSID_D2D1ColorMatrix
		std::vector{ Value(PropertyValue::CreateSingleArray(matrix)), Value(PropertyValue::CreateUInt32(1)), Value(PropertyValue::CreateBoolean(true)) }, blur.as<IGraphicsEffectSource>());
	auto const brush = compositor.CreateEffectFactory(colors.as<Windows::Graphics::Effects::IGraphicsEffect>()).CreateBrush();
	brush.SetSourceParameter(L"below", compositor.CreateBackdropBrush());
	return brush;
}
