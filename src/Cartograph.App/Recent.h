// The places that were looked for last, the newest first. They stay on the device.
#pragma once
#include <vector>
#include <winrt/Cartograph.Maps.h>

struct Recent
{
	Recent(); // as the last run left them
	void Add(winrt::Cartograph::Maps::Spot const& spot);
	void Clear();
	std::vector<winrt::Cartograph::Maps::Spot> const& Places() const { return m_places; }

private:
	void Save() const;
	std::vector<winrt::Cartograph::Maps::Spot> m_places;
};
