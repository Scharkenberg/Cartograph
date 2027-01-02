// The roads of a region and the way from one place to another on them.
//
// They follow the directory in a region file (Guide.h): their own directory of GuideHead::roads bytes, then the blocks.
//   directory: profiles (kind, km/h by car there and back, by bike there and back, on foot, roundabout), node blocks (size,
//              size of the shapes, x, y, width, height of everything in it); since 2027 also what each profile is (Is...) and
//              the sizes of the blocks of heights, and then the speed limit of each profile there and back. Then the blocks of nodes, those of shapes and those of heights.
//   nodes:     where roads meet, in the order of a curve that keeps neighbors together, PerBlock in each block. x and y in the
//              block; arcs << 4 | has bans << 3 | closed to cars << 2 | outside the region << 1 | traffic lights; each arc: step
//              to the other node, decimeters, profile << 1 | against the drawn direction; with bans: how many, and the pairs of
//              arcs (from, to) that no car may take one after the other.
//   shapes:    the block's road names, then for every node and each of its arcs in the drawn direction: name, points in
//              between, and the steps to each.
//   heights:   for every node its height in meters, as a step from the one before; then a byte for each arc in the drawn direction,
//              the steepest rise << 4 | fall on it, both as places in Grades; then one for each with the meters that it climbs beyond
//              the difference between its ends.
// A road that crosses the border is in both regions, with the same points: there a way goes on in the other file.
#pragma once
#include "Guide.h"
#include <array>
#include <compare>
#include <limits>
#include <memory>
#include <unordered_map>

namespace carto
{
	enum class Travel { Car, Bike, Foot };
	enum class RoadKind : uint8_t { Motorway, Trunk, Primary, Secondary, Tertiary, Minor, Residential, Service, Track, Path, Steps, Ferry, Link };
	enum class Turn { Start, Straight, SlightLeft, Left, SharpLeft, SlightRight, Right, SharpRight, Back, Roundabout, Ferry, Arrive, Stop, RampLeft, RampRight, Merge };

	struct Instruction
	{
		Turn turn{};
		int exit{}; // of a roundabout
		// Of the road that follows, each may be empty: its name, its numbers ("B 6;B 173"), and what the signs say. Those of a
		// ramp are of the road it leads to.
		std::string name, ref, toward;
		double meters{}, seconds{}; // until the next step
		size_t point{}; // where, in the line
		RoadKind kind{ RoadKind::Minor }; // what most of it is, to have a word for a way without a name
		size_t out{}; // of a roundabout: where it is left
		double bend{}; // degrees to the right: from before a roundabout to after it, or from the end of the way to the place itself
	};

	// What a route shall keep clear of. It goes there all the same when there is no other way, and then says so.
	struct Avoid
	{
		enum : uint8_t { Tolls = 1, Unpaved = 2, Cobbles = 4, Busy = 8, Motorways = 16, Ferries = 32, Steps = 64, Steep = 128 }; // the first four as in Profile::is
		uint8_t what{};
		uint8_t up{}, down{}; // the steepest slopes in percent, 0: any
		explicit operator bool() const { return what || up || down; }
	};

	struct Route { std::vector<Point> line; std::vector<Instruction> steps; double meters{}, seconds{}; std::vector<Point> through; Travel by{}; double heading{ std::numeric_limits<double>::quiet_NaN() };
		// heading: at its start, if it was known
		Avoid avoid;
		std::array<double, 8> against{}; // meters on what it should have avoided, by the bits of Avoid
		bool unknown{}; // a region on the way is too old to tell
		bool hasHeights{};
		double climb{}, descent{}; // meters
		std::vector<std::pair<double, double>> profile; // meters along the way, and the height there
		uint8_t up{}, down{}; // the steepest, in percent
		std::vector<std::pair<size_t, uint8_t>> limits; // for cars: from this point of the line on, as in Roads::Profile
	};

	struct Roads
	{
		static constexpr uint32_t PerBlock = 256;

		struct Profile
		{
			RoadKind kind{};
			uint8_t car{}, carBack{}, bike{}, bikeBack{}, foot{}, roundabout{}; // km/h, 0: not allowed
			uint8_t is{}; // the first four of Avoid
			uint8_t limit{}, limitBack{}; // km/h as on the signs, 0: not known, 255: none
			uint8_t Speed(Travel by, bool back) const { return by == Travel::Car ? back ? carBack : car : by == Travel::Bike ? back ? bikeBack : bike : foot; }
			auto operator<=>(Profile const&) const = default;
		};
		struct Arc { uint32_t to, decimeters; uint16_t profile; bool back; };
		struct Node { uint32_t x, y, first; uint8_t count; bool lights, outside, closed; };
		struct Nodes { std::vector<Node> nodes; std::vector<Arc> arcs; std::vector<std::array<uint32_t, 2>> bans; }; // bans: node << 8 | from, to; sorted
		struct Slope { uint8_t up, down, more; }; // percent, percent, meters
		static constexpr std::array<uint8_t, 14> Grades{ 2, 3, 4, 5, 6, 8, 10, 12, 15, 20, 25, 30, 40, 60 }; // at most so steep
		struct Heights { std::vector<int16_t> nodes; std::vector<Slope> arcs; }; // those against the drawn direction are empty
		struct Shape { std::string name; std::vector<Point> between; };

		// Null when the file has no roads. Throws std::runtime_error when it is damaged, and so do the others.
		static std::shared_ptr<Roads> Open(Guide::Read read);

		std::vector<Profile> const& Profiles() const { return m_profiles; }
		size_t Blocks() const { return m_blocks.size(); }
		std::shared_ptr<Nodes const> Load(size_t block);
		std::shared_ptr<std::vector<Shape> const> Shapes(size_t block); // by arc; those against the drawn direction are empty
		std::shared_ptr<Heights const> HeightsOf(size_t block); // null when the file has none
		bool KnowsRoads() const { return m_knows; } // what Profile::is says
		bool KnowsHeights() const { return m_hasHeights; }
		double Distance(size_t block, Point p) const; // at most this far is anything in it, in meters
		std::optional<uint32_t> Find(uint32_t x, uint32_t y); // the node right there

	private:
		struct Block { uint64_t at, shapesAt; uint32_t size, shapesSize, x, y, width, height; uint64_t heightsAt; uint32_t heightsSize; };
		Guide::Read m_read;
		std::vector<Profile> m_profiles;
		std::vector<Block> m_blocks;
		bool m_knows{}, m_hasHeights{};
		// What was used lately stays unpacked.
		std::unordered_map<size_t, std::shared_ptr<Nodes const>> m_nodes;
		std::unordered_map<size_t, std::shared_ptr<std::vector<Shape> const>> m_shapes;
		std::unordered_map<size_t, std::shared_ptr<Heights const>> m_heights;
	};

	// A place along a route and what it costs to go there, compared with the route as it is.
	struct Detour
	{
		Found place;
		size_t stop{}; // it lies best between this point of the route and the next one
		double meters{}, seconds{};
		double from{}; // meters from the start of the route to the place
	};

	// The fastest way through these points, over all the regions. Nothing when there is none, or when `stop` says so. The heading, in
	// radians clockwise from north, is that of someone on the move: turning round at the start then takes time as well.
	std::optional<Route> FindRoute(std::vector<std::shared_ptr<Roads>> const& regions, std::vector<Point> const& through, Travel by, std::function<bool()> const& stop = {}, double heading = std::numeric_limits<double>::quiet_NaN(), Avoid avoid = {});

	// Up to three other ways between the ends of a route, the fastest first: little slower, and for a good part elsewhere. None for
	// a route with stops.
	std::vector<Route> FindAlternatives(std::vector<std::shared_ptr<Roads>> const& regions, Route const& route, std::function<bool()> const& stop = {});

	// Places of a category, or with these words, that the route through these points can visit with at most so many more meters,
	// in the order in which it comes by. Nothing when there is no way, or when `stop` says so.
	std::vector<Detour> FindAlong(std::vector<std::shared_ptr<Roads>> const& regions, std::vector<std::shared_ptr<Guide>> const& guides, std::vector<Point> const& through, Travel by,
		Wanted wanted, std::string_view query, double most, std::function<bool()> const& stop = {}, Avoid avoid = {});
}
