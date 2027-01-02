// Tracks in the format that other maps, watches and hiking sites use. Needs no Windows, so core_tests.cpp tests it.
#pragma once
#include <cmath>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

struct TrackPoint { double latitude, longitude, height{ NAN }; int64_t time{}; }; // meters, and seconds since 1970 or 0

struct Gpx
{
	struct Place { std::string name, kind; double latitude, longitude; };
	std::string name;
	std::vector<std::vector<TrackPoint>> parts; // tracks and routes, without what lies between two parts
	std::vector<Place> places;
};

Gpx ReadGpx(std::string_view text); // leaves out what it can't read; what was cut off in the middle counts up to there

// Written piece by piece while someone walks: the head, a part with its points, and the foot.
std::string GpxHead(std::string_view name);
std::string GpxPoint(TrackPoint const& p);
constexpr std::string_view GpxPart = "<trkseg>\n", GpxPartEnd = "</trkseg>\n", GpxFoot = "</trk>\n</gpx>\n";
std::string GpxOf(std::vector<Gpx::Place> const& places);
std::string Closed(std::string text); // with its end, when the app was ended while it wrote

struct TrackSums { double meters{}, seconds{}, climb{}, descent{}; bool hasHeights{}; double south{ 90 }, west{ 180 }, north{ -90 }, east{ -180 }; };
TrackSums SumOf(Gpx const& track);
double MetersBetween(TrackPoint const& a, TrackPoint const& b);
struct TrackPlace { double off, done; }; // meters to the track, and along it up to there
// Where someone is on it. A track can pass a place twice: then what is closer to where they last were counts.
TrackPlace PlaceOn(Gpx const& track, TrackPoint const& here, double last);
std::vector<double> HeightsOf(Gpx const& track, size_t count); // at even distances along it
std::vector<TrackPoint> Thinned(std::vector<TrackPoint> const& part, double meters); // what the map needs of it
