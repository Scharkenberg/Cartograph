// The signs on the map that are not letters: dots, the pin, the measured line and the user's place. Their shapes are distance
// fields in the first rows of the letter texture, so they are drawn together with the names.
#pragma once
#include "Style.h"
#include "Camera.h"
#include <cstdint>
#include <limits>
#include <optional>
#include <vector>

namespace carto
{
	constexpr int AtlasSize = 1024, MarkCell = 64, MarkRows = 2 * MarkCell; // pixels

	// The anchor lies on the map, in pixels from LabelSet::center at LabelSet::zoom. The offset is in screen pixels;
	// with turns set it turns with the map. Plain ones have no halo, so that the pieces of a line don't rub out each other's ends.
	struct LabelVertex { float ax, ay, ox, oy, u, v; uint8_t turns, color, plain{}, fresh{}; }; // fresh: fades in

	enum class MarkShape : uint8_t { Disc, Pin, Arrow, Bar, Traveler, Pump, Bolt, Molecule, Bus, Train, Fork, Cup, Bag, Bed, Cross, Church, Columns, Tree, Camera, Letter, Count }; // from Pump on for kinds of places
	std::optional<MarkShape> SymbolOf(Category category, std::string_view kind); // the same as in the app's lists, as far as it is no letter
	enum class MarkColor : uint8_t { Text, Muted, Water, Accent, Here, Around, White, Other, Faint, Kinds, Rides = Kinds + 15, SignBlue = Rides + 8, SignYellow, SignInk, OnKind, Count }; // the palette of the shader; Kinds: the kinds of places, from Food on; Rides: those of carto::Vehicle; then road numbers, and what stands on the color of a kind
	constexpr double DiscShare = 44.0 / MarkCell; // how much of its square the disc fills

	// Draws the shapes into the first MarkRows rows of the texture.
	void DrawMarkShapes(uint8_t* pixels);

	// A square around a place on the map, turned on the screen by an angle.
	void AddMark(std::vector<LabelVertex>& out, MarkShape shape, Point anchor, double size, MarkColor color, double down = 0, double angle = 0, bool plain = false);

	// An upright rectangle, in screen pixels from the anchor.
	void AddPlate(std::vector<LabelVertex>& out, Point anchor, double left, double top, double right, double bottom, MarkColor color);

	constexpr double PlatformsOpen = 14; // the zoom from which the platforms of an open stop are there

	struct Marks
	{
		std::optional<Point> pin, here;
		bool platforms{}; // those of the stop at the pin mark the place, which would lie over one of them
		std::vector<Point> line;
		std::vector<std::vector<Point>> tracks; // where someone went, in pieces
		std::vector<Point> route; // thousands of points; drawn without those that make no difference at this zoom
		struct Other { uint32_t index; std::vector<Point> line; };
		std::vector<Other> others; // the routes that were not chosen, and their numbers
		struct Ride { std::vector<Point> line, stops; uint8_t vehicle; };
		std::vector<Ride> rides; // a way by public transport; 0 walks
		struct Place { Point at; Category category{}; };
		std::vector<Point> stops; // the start of the route and where it stops
		std::vector<Place> dots; // places that were found
		double accuracy{};                                          // of the user's place, in meters
		double heading{ std::numeric_limits<double>::quiet_NaN() }; // radians, clockwise from north

		// While someone is guided: an arrow for them, and of the route only what lies ahead, from this point of it on.
		bool guided{}, onRoute{};
		size_t passed{};

		bool Any() const { return pin || here || !line.empty() || !tracks.empty() || !route.empty() || !others.empty() || !rides.empty() || !dots.empty(); }
		// Placed for this very view.
		// The first ones, as many as it returns, belong below the names: the ways, which would strike them out.
		size_t Build(Camera const& camera, std::vector<LabelVertex>& out) const;
		// The route under a finger, unless the chosen one is as near.
		std::optional<uint32_t> OtherAt(Point at, double within) const;
	};
}
