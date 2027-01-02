// Follows someone along a route: where on it they are, what comes next, what is left, and when to say so.
#pragma once
#include "Roads.h"

namespace carto
{
	// What to say, each once: how long it goes on like this, the next step from afar (on fast roads), early and right before it, and where to leave a roundabout.
	enum class Call { None, Follow, Ahead, Early, Now, Leave };

	struct Progress
	{
		size_t step{};    // the one being followed; the next one is what the driver has to know
		double meters{};  // to the next step; in a roundabout to where it is left
		double left{}, seconds{}; // to the destination
		Point at{};       // on the route, or where they really are when that is elsewhere
		double bearing{}; // of the way there, in radians
		double along{};   // meters from the start
		size_t point{};   // of the route's line, the last one passed
		size_t stops{};   // reached so far
		int limit{};      // km/h, 0 when it is not known or there is none
		int beacons{};    // 3, 2, 1: as on the posts before a motorway's exit; 0 when the turn is far
		bool then{};      // the step after the next one follows at once
		bool inside{};    // the roundabout
		bool off{}, arrived{};
		Call call{};
	};

	struct Guidance
	{
		explicit Guidance(Route route);

		// A new position. Accuracy in meters, heading in radians or not a number, speed in meters per second.
		Progress Update(Point at, double accuracy, double heading, double speed);
		// The place and the direction so many meters from the start.
		std::pair<Point, double> At(double meters) const;
		double Length() const { return m_along.back(); }

	private:
		struct Hit { double away{ 1e12 }, cost{ 1e12 }, along{}; size_t point{}; };
		Hit Nearest(Point p, double from, double to, double heading) const;

		Route m_route;
		std::vector<double> m_along; // meters from the start to each point of the line
		double m_at{};
		int m_astray{}; // positions in a row that are not on the route
		size_t m_told{ SIZE_MAX }; // the step that the calls below are about
		Call m_call{};
	};
}
