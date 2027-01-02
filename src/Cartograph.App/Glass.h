// What panels over the map are made of: solid, see-through, or see-through with the map blurred below.
#pragma once
#include <unknwn.h>
#include <inspectable.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.UI.Composition.h>

enum class Glass { Solid, Clear, Blurred };

// The best one for this device at this moment: no blur in battery saver, without Windows' own transparency or on weak graphics.
Glass GlassNow(std::wstring& why); // why there is no blur
// Shows what lies below it, blurred.
winrt::Windows::UI::Composition::CompositionBrush BlurBrush(winrt::Windows::UI::Composition::Compositor const& compositor, bool dark);
