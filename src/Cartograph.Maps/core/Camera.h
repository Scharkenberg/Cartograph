// The view: where the map is, and how a point on it reaches the screen. World coordinates are Web Mercator, 0 to 1, y down.
#pragma once
#include <algorithm>
#include <array>
#include <cmath>

namespace carto
{
	constexpr double Pi = 3.14159265358979323846;
	constexpr double TileDips = 512;

	struct Point { double x{}, y{}; };

	struct Mat3
	{
		std::array<double, 9> m{ 1, 0, 0, 0, 1, 0, 0, 0, 1 };

		Mat3 operator*(Mat3 const& o) const
		{
			Mat3 r;
			for (int i = 0; i < 3; ++i) for (int j = 0; j < 3; ++j)
				r.m[i * 3 + j] = m[i * 3] * o.m[j] + m[i * 3 + 1] * o.m[3 + j] + m[i * 3 + 2] * o.m[6 + j];
			return r;
		}
	};

	inline Point FromLatLon(double lat, double lon)
	{
		double const s = std::sin(std::clamp(lat, -85.0511, 85.0511) * Pi / 180);
		return { lon / 360 + 0.5, 0.5 - std::log((1 + s) / (1 - s)) / (4 * Pi) };
	}

	struct Camera
	{
		static constexpr double MinZoom = 1, MaxZoom = 20, MaxPitch = Pi / 3;

		Point center{ 0.5, 0.5 };
		double zoom = 2, bearing = 0, pitch = 0; // radians; bearing turns clockwise
		double width = 1, height = 1, dpi = 1;   // pixels, and pixels per DIP

		double Scale() const { return TileDips * dpi * std::exp2(zoom); } // pixels per world
		double Distance() const { return height * 1.5; }                  // eye to center, in pixels: a 37 degree lens

		void Clamp()
		{
			zoom = std::clamp(zoom, MinZoom, MaxZoom);
			pitch = std::clamp(pitch, 0.0, MaxPitch);
			bearing = std::remainder(bearing, 2 * Pi);
			center.x = std::clamp(center.x, 0.0, 1.0);
			center.y = std::clamp(center.y, 0.0, 1.0);
		}

		// From pixels on the map's plane (relative to the center, not turned) to clip space x, y, w.
		Mat3 PlaneToClip() const
		{
			double const c = std::cos(bearing), s = std::sin(bearing), d = Distance();
			double const sx = 2 * d / width, sy = -2 * d / height * std::cos(pitch), sw = -std::sin(pitch);
			return { { sx * c, sx * s, 0, -sy * s, sy * c, 0, -sw * s, sw * c, d } };
		}

		// From the units of a tile (4096 to its side) to clip space.
		Mat3 TileToClip(int z, int x, int y) const
		{
			double const side = Scale() / std::exp2(z);
			Mat3 const place{ { side / 4096, 0, x * side - center.x * Scale(), 0, side / 4096, y * side - center.y * Scale(), 0, 0, 1 } };
			return PlaneToClip() * place;
		}

		double PixelsPerMeter() const { return Scale() / 40075016.7 * std::cosh(Pi * (1 - 2 * center.y)); }

		// How much of their height buildings show: they grow while the map tilts and comes closer, and from zoom 17.5 on they stay as high on the screen.
		double Rise() const { return std::min(1.0, pitch / 0.35) * std::clamp((zoom - 16) * 2, 0.0, 1.0) * std::min(1.0, std::exp2(17.5 - zoom)); }

		// What a pixel of height above the plane adds to clip space x, y, w.
		std::array<double, 3> UpToClip() const { return { 0, 2 * Distance() / height * std::sin(pitch), -std::cos(pitch) }; }

		// How far a world point is from the eye, along the view.
		double Depth(Point world) const
		{
			double const k = Scale(), x = (world.x - center.x) * k, y = (world.y - center.y) * k;
			return Distance() - std::sin(pitch) * (-x * std::sin(bearing) + y * std::cos(bearing));
		}

		Point ToScreen(Point world) const
		{
			double const k = Scale(), c = std::cos(bearing), s = std::sin(bearing);
			double const x = (world.x - center.x) * k, y = (world.y - center.y) * k;
			double const rx = x * c + y * s, ry = -x * s + y * c, p = Distance() / std::max(1.0, Distance() - std::sin(pitch) * ry);
			return { width / 2 + rx * p, height / 2 + ry * std::cos(pitch) * p };
		}

		Point ToWorld(Point screen) const
		{
			double const sx = screen.x - width / 2, sy = screen.y - height / 2, d = Distance();
			double const ry = sy * d / (d * std::cos(pitch) + sy * std::sin(pitch));
			double const rx = sx * (d - std::sin(pitch) * ry) / d;
			double const k = Scale(), c = std::cos(bearing), s = std::sin(bearing);
			return { center.x + (rx * c - ry * s) / k, center.y + (rx * s + ry * c) / k };
		}

		// Moves the map so that this world point lies under this screen point.
		void Hold(Point world, Point screen)
		{
			Point const now = ToWorld(screen);
			center.x += world.x - now.x;
			center.y += world.y - now.y;
			Clamp();
		}
	};
}
