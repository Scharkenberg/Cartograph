// Follows someone along a route. The work is done in core/Guidance.cpp.
#pragma once
#include "MapView.h"
#include "core/Guidance.h"
#include "Guidance.g.h"

namespace winrt::Cartograph::Maps::implementation
{
	struct Guidance : GuidanceT<Guidance>
	{
		explicit Guidance(Cartograph::Maps::Route const& route) : m_guidance(get_self<Route>(route)->Get()) {}
		GuidanceState Update(double latitude, double longitude, double accuracy, double heading, double speed);
		GuidancePoint At(double meters) const;

	private:
		carto::Guidance m_guidance;
	};
}

namespace winrt::Cartograph::Maps::factory_implementation
{
	struct Guidance : GuidanceT<Guidance, implementation::Guidance> {};
}
