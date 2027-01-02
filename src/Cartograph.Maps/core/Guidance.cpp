#include "Guidance.h"
#include "Index.h"

namespace carto
{
	Guidance::Guidance(Route route) : m_route(std::move(route))
	{
		m_along.push_back(0);
		for (size_t i = 1; i < m_route.line.size(); ++i) m_along.push_back(m_along.back() + Meters(m_route.line[i - 1], m_route.line[i]));
	}

	std::pair<Point, double> Guidance::At(double meters) const
	{
		auto const& line = m_route.line;
		if (line.size() < 2) return { line.empty() ? Point{} : line[0], 0 };
		meters = std::clamp(meters, 0.0, Length());
		size_t i = size_t(std::upper_bound(m_along.begin(), m_along.end(), meters) - m_along.begin());
		i = std::clamp<size_t>(i, 1, line.size() - 1);
		while (i > 1 && m_along[i] == m_along[i - 1]) --i;
		Point const a = line[i - 1], b = line[i];
		double const l = m_along[i] - m_along[i - 1], t = l > 0 ? (meters - m_along[i - 1]) / l : 0;
		return { { a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t }, std::atan2(b.x - a.x, a.y - b.y) };
	}

	// The likeliest place between two points of the route. One that leads the other way counts as farther.
	Guidance::Hit Guidance::Nearest(Point p, double from, double to, double heading) const
	{
		Hit best;
		double least = best.cost;
		auto const& line = m_route.line;
		double const size = 40075016.686 / std::cosh(Pi * (1 - 2 * p.y)); // meters per world
		size_t i = size_t(std::upper_bound(m_along.begin(), m_along.end(), from) - m_along.begin());
		for (i = std::max<size_t>(i, 1); i < line.size() && m_along[i - 1] <= to; ++i)
		{
			Point const a = line[i - 1], e{ line[i].x - a.x, line[i].y - a.y }, w{ p.x - a.x, p.y - a.y };
			double const l = e.x * e.x + e.y * e.y;
			if (l <= 0) continue;
			double const t = std::clamp((w.x * e.x + w.y * e.y) / l, 0.0, 1.0);
			if (t == 1 && i + 1 < line.size()) continue; // past its end the next one counts, with its own direction
			double const away = std::hypot(w.x - e.x * t, w.y - e.y * t) * size, along = m_along[i - 1] + (m_along[i] - m_along[i - 1]) * t;
			// A missed turn shows in the direction sooner than in the distance.
			double const turned = std::isnan(heading) ? 0 : std::abs(std::remainder(heading - std::atan2(e.x, -e.y), 2 * Pi));
			double const cost = away + (turned > Pi * 0.55 ? 40 : turned > Pi * 0.25 ? 15 : 0), apart = std::abs(along - m_at) * 0.01; // of two passes the nearer one
			if (cost + apart < least) least = cost + apart, best = { away, cost, along, i - 1 };
		}
		return best;
	}

	Progress Guidance::Update(Point p, double accuracy, double heading, double speed)
	{
		Progress now;
		auto const& steps = m_route.steps;
		if (m_route.line.size() < 2 || steps.size() < 2) { now.at = p; now.arrived = true; return now; }
		if (Length() < 1) // already there
		{
			now.at = m_route.line[0];
			now.arrived = true;
			if (m_call != Call::Now) now.call = m_call = Call::Now;
			return now;
		}
		if (std::isnan(speed) || speed < 0) speed = 0;
		bool const car = m_route.by == Travel::Car, foot = m_route.by == Travel::Foot;
		if (foot || speed < 5) heading = std::nan(""); // a slow one means nothing
		double const wide = std::clamp(accuracy * 1.5, 30.0, 80.0);

		Hit hit = Nearest(p, m_at - 50, m_at + std::max(300.0, speed * 12), heading);
		if (hit.cost > wide)
			if (auto const any = Nearest(p, m_at, Length(), heading); any.cost < wide) hit = any; // a short cut
			else if (auto const back = Nearest(p, m_at - 1500, m_at, heading); back.cost < wide) hit = back; // a jam in a tunnel, where it was guessed too far
		// At the very start one has still to get to the road.
		bool const astray = hit.cost > wide && !(m_at < 1 && hit.along < 1 && hit.away < 100);
		m_astray = astray ? m_astray + 1 : 0;
		now.off = m_astray >= 3;
		if (!astray && !(hit.along < m_at && hit.along > m_at - 15)) m_at = hit.along; // standing still it trembles

		now.along = m_at;
		std::tie(now.at, std::ignore) = At(m_at);
		now.point = size_t(std::upper_bound(m_along.begin(), m_along.end(), m_at) - m_along.begin());
		now.point = std::min(now.point ? now.point - 1 : 0, m_route.line.size() - 2);
		// A little ahead, so that the map begins to turn with the road.
		Point const ahead = At(m_at + std::clamp(speed, 8.0, 30.0)).first;
		now.bearing = ahead.x != now.at.x || ahead.y != now.at.y ? std::atan2(ahead.x - now.at.x, now.at.y - ahead.y) : At(m_at).second;
		if (auto const next = std::upper_bound(m_route.limits.begin(), m_route.limits.end(), now.point, [](size_t at, auto const& l) { return at < l.first; }); next != m_route.limits.begin() && !m_astray)
			now.limit = std::prev(next)->second % 255;
		if (m_astray)
		{
			now.at = p;
			if (!std::isnan(heading)) now.bearing = heading;
		}

		// A roundabout is over only where it is left.
		auto const Done = [&](size_t i) { return m_along[std::max(steps[i].point, steps[i].out)]; };
		while (now.step + 2 < steps.size() && Done(now.step + 1) <= m_at) ++now.step;
		auto const& coming = steps[now.step + 1];
		now.inside = m_along[coming.point] <= m_at && Done(now.step + 1) > m_at;
		for (size_t i = 1; i <= now.step; ++i) now.stops += steps[i].turn == Turn::Stop;
		now.meters = std::max(0.0, (now.inside ? Done(now.step + 1) : m_along[coming.point]) - m_at);
		now.left = Length() - m_at;
		double const whole = m_along[coming.point] - m_along[steps[now.step].point];
		now.seconds = whole > 0 && !now.inside ? steps[now.step].seconds * std::min(1.0, now.meters / whole) : 0;
		for (size_t i = now.step + 1; i < steps.size(); ++i) now.seconds += steps[i].seconds;
		now.arrived = !astray && now.step + 2 == steps.size() && now.meters < (car ? 25 : 12);

		// Early enough to get ready, and again right before it. Who is fast hears of it farther away.
		double const early = std::clamp(speed * 25, car ? 150.0 : foot ? 40.0 : 80.0, 1000.0);
		auto const next = coming.turn;
		double const close = next == Turn::Arrive || next == Turn::Stop ? (car ? 25 : 12) : speed * 5 + (foot ? 8 : 15);
		double const posts = car && speed > 22 ? 300 : std::min(early, 300.0);
		now.beacons = now.meters > posts ? 0 : std::clamp(int(std::ceil(now.meters / posts * 3)), 1, 3);
		if (now.step + 2 < steps.size()) now.then = coming.meters - (Done(now.step + 1) - m_along[coming.point]) < std::max(car ? 60.0 : 25.0, speed * 7);
		// Who trembles around a turn doesn't hear it again.
		bool const first = m_told == SIZE_MAX, begins = first || now.step > m_told || (now.step < m_told && now.meters > 100);
		if (begins) { m_told = now.step; m_call = Call::None; }
		if (!astray && m_told == now.step)
		{
			auto const Tell = [&](Call call) { now.call = m_call = call; };
			if (now.inside) { if (m_call != Call::Leave && now.meters <= speed * 2 + 10 && Done(now.step + 1) - m_along[coming.point] > 40) Tell(Call::Leave); }
			else if (now.meters <= close) { if (m_call < Call::Now && next != Turn::Merge) Tell(Call::Now); } // merging needs no second word
			else if (now.meters <= early) { if (m_call < Call::Early && now.meters > close + speed * 5) Tell(Call::Early); } // not when the last word follows at once
			else if (car && speed > 25 && now.meters <= 2000) { if (m_call < Call::Ahead && now.meters > early + speed * 15) Tell(Call::Ahead); }
			else if (begins && now.meters > (car ? 3000 : 1500)) Tell(Call::Follow);
			else if (first) now.call = Call::Ahead; // where it goes, also after another way was found
		}
		now.stops += next == Turn::Stop && m_told == now.step && m_call == Call::Now; // who parks before it has been there
		return now;
	}
}
