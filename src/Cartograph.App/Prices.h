// What filling stations ask, from the public registers of their countries, and which fuels the user wants to see.
// Germany: Tankerkönig, with a key of the user's own. France and Slovenia: their governments' open services.
#pragma once
#include <chrono>
#include <functional>
#include <optional>
#include <string>
#include <vector>
#include <winrt/Cartograph.Maps.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.UI.Xaml.h>

// What the user's car takes, as bits: E5 and E10 are both petrol, but have prices of their own.
enum Fuel : uint32_t { E5 = 1, E10 = 2, Diesel = 4, Lpg = 8, Cng = 16, Electric = 32, Hydrogen = 64, Type2 = 128, Ccs = 256, Chademo = 512 };
constexpr uint32_t Priced = E5 | E10 | Diesel | Lpg | Cng, Plugs = Type2 | Ccs | Chademo; // the plugs count only with Electric
struct FuelName { Fuel is; wchar_t const* word; wchar_t const* icon; };
std::vector<FuelName> const& Fuels(); // the plugs last
uint32_t ChosenFuels(); // from the settings; 0: all
inline bool HavePrices(uint32_t fuels) { return !fuels || (fuels & Priced); } // no register tells those of the others
void KeepFuels(uint32_t fuels);
winrt::Cartograph::Maps::Energies EnergiesOf(uint32_t fuels);

struct Price { uint32_t fuels; std::wstring word; double euros; };
struct PriceSource { wchar_t const* name; wchar_t const* link; };
struct Station
{
	double latitude, longitude;
	std::vector<Price> prices;
	PriceSource const* source;
	std::chrono::system_clock::time_point at;
	std::optional<bool> open; // as the register says, if it does
};

// How it went with a register the last time.
enum class PriceState { Unknown, Asking, Fine, Refused, Limited, Offline, Failed };

struct Prices
{
	Prices();
	std::function<void()> changed; // other prices, or another state
	// Tankerkönig's. With a place, it is tried at once with the prices there.
	void SetKey(std::wstring key, std::optional<std::pair<double, double>> at);
	bool HasKey() const { return !m_key.empty(); }
	PriceState State() const { return m_state[0]; } // of Tankerkönig
	std::wstring pretend; // for tests, what Tankerkönig answers: "fine", "closed", "refused", "limit" or "offline"
	void Want(double latitude, double longitude); // around there, when they are not there yet or too old
	Station const* At(winrt::Cartograph::Maps::Spot const& spot) const;
	std::wstring Text(winrt::Cartograph::Maps::Spot const& spot) const; // what it asks for the chosen fuel; may be empty
	std::vector<winrt::Cartograph::Maps::Spot> Notes() const; // for the map: what each asks for the chosen fuel

private:
	struct Load { double latitude, longitude; std::chrono::steady_clock::time_point at; std::vector<Station> stations; PriceSource const* source; };
	winrt::fire_and_forget Get(size_t source, double latitude, double longitude);
	winrt::Windows::Foundation::IAsyncOperation<winrt::hstring> Ask(size_t source, std::wstring link); // sets the state when it fails
	void Age(); // what is too old goes

	std::wstring m_key;
	std::vector<Load> m_loads; // the newest last
	std::chrono::steady_clock::time_point m_asked[3]{}; // each source
	PriceState m_state[3]{};
	std::optional<std::pair<double, double>> m_wanted; // once a source may be asked again
	winrt::Windows::UI::Xaml::DispatcherTimer m_again, m_aging;
};

std::wstring Euros(double price);
