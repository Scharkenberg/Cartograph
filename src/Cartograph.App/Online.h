// The search of the whole world. It asks Photon, which komoot runs for occasional searches, and only when the user wants it.
#pragma once
#include <string>
#include <winrt/Cartograph.Maps.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Foundation.Collections.h>

// The best ones first, and those near the middle of the map before others. Fails without a network.
winrt::Windows::Foundation::IAsyncOperation<winrt::Windows::Foundation::Collections::IVectorView<winrt::Cartograph::Maps::Spot>> FindOnlineAsync(std::wstring text, double latitude, double longitude, double zoom);
