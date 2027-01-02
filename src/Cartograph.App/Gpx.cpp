#include "Gpx.h"
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <utility>
#ifdef _MSC_VER
#pragma warning(disable : 4996) // sscanf reads numbers only
#endif

namespace
{
	constexpr double Degree = 3.14159265358979 / 180;

	int64_t DaysTo(int y, int m, int d) // from 1970
	{
		y -= m <= 2;
		int const era = y / 400, year = y - era * 400, day = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
		return int64_t(era) * 146097 + year * 365 + year / 4 - year / 100 + day - 719468;
	}

	// "2027-01-02T08:15:30Z", or with "+01:00" at its end.
	int64_t ReadTime(std::string const& text)
	{
		int y, m, d, h, min, s, used = 0;
		if (std::sscanf(text.c_str(), "%d-%d-%dT%d:%d:%d%n", &y, &m, &d, &h, &min, &s, &used) != 6) return 0;
		int64_t at = DaysTo(y, m, d) * 86400 + h * 3600 + min * 60 + s;
		if (auto const zone = text.find_first_of("+-", used); zone != text.npos)
			if (std::sscanf(text.c_str() + zone + 1, "%d:%d", &h, &min) == 2) at -= (text[zone] == '-' ? -1 : 1) * (h * 3600 + min * 60);
		return at;
	}

	std::string Plain(std::string_view text)
	{
		if (text.starts_with("<![CDATA[") && text.ends_with("]]>")) return std::string(text.substr(9, text.size() - 12));
		std::string out;
		for (size_t i = 0; i < text.size(); ++i)
		{
			bool named = false;
			for (auto const& [code, letter] : { std::pair{ std::string_view("&amp;"), '&' }, { "&lt;", '<' }, { "&gt;", '>' }, { "&quot;", '"' }, { "&apos;", '\'' } })
				if (text.substr(i).starts_with(code)) { out += letter; i += code.size() - 1; named = true; break; }
			if (!named) out += text[i] == '\n' || text[i] == '\t' ? ' ' : text[i];
		}
		return out;
	}

	std::string const GpxStart = "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<gpx version=\"1.1\" creator=\"Cartograph\" xmlns=\"http://www.topografix.com/GPX/1/1\">\n";

	std::string Escaped(std::string_view text)
	{
		std::string out;
		for (char const c : text) out += c == '&' ? "&amp;" : c == '<' ? "&lt;" : c == '>' ? "&gt;" : std::string(1, c);
		return out;
	}

	// What stands between <name> and </name>.
	std::string_view Inside(std::string_view text, std::string_view name)
	{
		auto const open = "<" + std::string(name) + ">";
		auto const from = text.find(open);
		if (from == text.npos) return {};
		auto const to = text.find("</" + std::string(name) + ">", from);
		return to == text.npos ? std::string_view() : text.substr(from + open.size(), to - from - open.size());
	}

	double Attribute(std::string_view tag, std::string_view name)
	{
		for (size_t at = 0; (at = tag.find(name, at)) != tag.npos; at += name.size())
		{
			size_t const mark = at + name.size() + 1;
			if (at && static_cast<unsigned char>(tag[at - 1]) <= ' ' && mark < tag.size() && tag[mark - 1] == '=') return std::strtod(std::string(tag.substr(mark + 1, 24)).c_str(), nullptr);
		}
		return NAN;
	}
}

Gpx ReadGpx(std::string_view text)
{
	Gpx all;
	bool begins = true;
	for (size_t at = 0; (at = text.find('<', at)) != text.npos;)
	{
		size_t const end = text.find('>', at);
		if (end == text.npos) break;
		auto const tag = text.substr(at + 1, end - at - 1);
		auto const word = tag.substr(0, tag.find_first_of(" \t\r\n/", 1));
		if (word == "name" && all.name.empty()) all.name = Plain(Inside(text.substr(at, 2000), "name"));
		if (word == "trkseg" || word == "rte") begins = true;
		at = end + 1;
		bool const place = word == "wpt";
		if (!place && word != "trkpt" && word != "rtept") continue;

		TrackPoint p{ Attribute(tag, "lat"), Attribute(tag, "lon") };
		std::string_view about;
		if (!tag.ends_with('/'))
		{
			size_t const close = text.find("</" + std::string(word) + ">", at);
			if (close == text.npos) break; // cut off
			about = text.substr(at, close - at);
			at = close;
		}
		if (!(std::abs(p.latitude) <= 85 && std::abs(p.longitude) <= 180)) continue;
		if (place)
		{
			std::string const kind(Inside(about, "type"));
			bool const ours = kind.find_first_not_of("abcdefghijklmnopqrstuvwxyz_-") == kind.npos; // other maps have words of their own
			all.places.push_back({ Plain(Inside(about, "name")), ours ? kind : "", p.latitude, p.longitude });
			continue;
		}
		if (auto const height = Inside(about, "ele"); !height.empty()) p.height = std::strtod(std::string(height).c_str(), nullptr);
		p.time = ReadTime(std::string(Inside(about, "time")));
		if (std::exchange(begins, false)) all.parts.emplace_back();
		all.parts.back().push_back(p);
	}
	return all;
}

std::string GpxHead(std::string_view name)
{
	return GpxStart + "<trk><name>" + Escaped(name) + "</name>\n";
}

std::string GpxOf(std::vector<Gpx::Place> const& places)
{
	std::string text = GpxStart;
	for (auto const& p : places)
	{
		char at[80];
		std::snprintf(at, sizeof at, "<wpt lat=\"%.6f\" lon=\"%.6f\"><name>", p.latitude, p.longitude);
		text += at + Escaped(p.name) + "</name>" + (p.kind.empty() ? "" : "<type>" + Escaped(p.kind) + "</type>") + "</wpt>\n";
	}
	return text + "</gpx>\n";
}

std::string GpxPoint(TrackPoint const& p)
{
	char text[160], height[32] = "", time[48] = "";
	if (!std::isnan(p.height)) std::snprintf(height, sizeof height, "<ele>%.1f</ele>", p.height);
	if (p.time)
	{
		int64_t const days = p.time / 86400;
		int const s = int(p.time % 86400);
		// The year is found by trying: a track has few years to choose from.
		int y = 1970 + int(days / 366), m = 12;
		while (DaysTo(y + 1, 1, 1) <= days) ++y;
		while (DaysTo(y, m, 1) > days) --m;
		std::snprintf(time, sizeof time, "<time>%04d-%02d-%02dT%02d:%02d:%02dZ</time>", y, m, int(days - DaysTo(y, m, 1)) + 1, s / 3600, s / 60 % 60, s % 60);
	}
	std::snprintf(text, sizeof text, "<trkpt lat=\"%.6f\" lon=\"%.6f\">%s%s</trkpt>\n", p.latitude, p.longitude, height, time);
	return text;
}

std::string Closed(std::string text)
{
	if (text.find("</gpx>") != text.npos) return text;
	text.resize(text.rfind('\n') + 1); // without a line that was not finished
	if (text.rfind("<trkseg>") != text.npos && (text.rfind("</trkseg>") == text.npos || text.rfind("</trkseg>") < text.rfind("<trkseg>"))) text += GpxPartEnd;
	return text += GpxFoot;
}

double MetersBetween(TrackPoint const& a, TrackPoint const& b)
{
	double const s = std::sin((b.latitude - a.latitude) * Degree / 2), t = std::sin((b.longitude - a.longitude) * Degree / 2);
	return 2 * 6371008.8 * std::asin(std::min(1.0, std::sqrt(s * s + std::cos(a.latitude * Degree) * std::cos(b.latitude * Degree) * t * t)));
}

TrackSums SumOf(Gpx const& track)
{
	TrackSums sums;
	for (auto const& part : track.parts)
	{
		double level = NAN; // satellites err by some meters up and down, which must not add up
		for (size_t i = 0; i < part.size(); ++i)
		{
			auto const& p = part[i];
			sums.south = std::min(sums.south, p.latitude);
			sums.north = std::max(sums.north, p.latitude);
			sums.west = std::min(sums.west, p.longitude);
			sums.east = std::max(sums.east, p.longitude);
			if (i) sums.meters += MetersBetween(part[i - 1], p);
			if (std::isnan(p.height)) continue;
			sums.hasHeights = true;
			double height = 0;
			int count = 0;
			for (size_t k = i < 2 ? 0 : i - 2; k < std::min(part.size(), i + 3); ++k) if (!std::isnan(part[k].height)) { height += part[k].height; ++count; }
			height /= count;
			if (std::isnan(level)) level = height;
			if (std::abs(height - level) < 5) continue;
			(height > level ? sums.climb : sums.descent) += std::abs(height - level);
			level = height;
		}
		if (!part.empty() && part.front().time && part.back().time > part.front().time) sums.seconds += double(part.back().time - part.front().time);
	}
	return sums;
}

TrackPlace PlaceOn(Gpx const& track, TrackPoint const& here, double last)
{
	double const down = 111195, across = down * std::cos(here.latitude * Degree);
	TrackPlace best{ 1e9, 0 };
	double done = 0, least = 1e9;
	for (auto const& part : track.parts)
		for (size_t i = 1; i < part.size(); ++i)
		{
			double const x = (part[i - 1].longitude - here.longitude) * across, y = (part[i - 1].latitude - here.latitude) * down;
			double const ex = (part[i].longitude - part[i - 1].longitude) * across, ey = (part[i].latitude - part[i - 1].latitude) * down, l = std::hypot(ex, ey);
			double const t = l > 0 ? std::clamp(-(x * ex + y * ey) / (l * l), 0.0, 1.0) : 0, off = std::hypot(x + ex * t, y + ey * t), at = done + l * t;
			if (double const worth = off + std::abs(at - last) * 0.02; worth < least) { least = worth; best = { off, at }; }
			done += l;
		}
	return best;
}

std::vector<double> HeightsOf(Gpx const& track, size_t count)
{
	std::vector<double> heights;
	double const all = SumOf(track).meters;
	double done = 0, last = NAN;
	for (auto const& part : track.parts)
		for (size_t i = 0; i < part.size(); ++i)
		{
			if (i) done += MetersBetween(part[i - 1], part[i]);
			if (!std::isnan(part[i].height)) last = part[i].height;
			while (!std::isnan(last) && heights.size() < count && double(heights.size()) * all <= done * double(count - 1)) heights.push_back(last);
		}
	return heights;
}

// After Douglas and Peucker: a point stays when the line without it would be that far off.
std::vector<TrackPoint> Thinned(std::vector<TrackPoint> const& part, double meters)
{
	if (part.size() < 3) return part;
	std::vector<bool> keep(part.size());
	keep.front() = keep.back() = true;
	double const down = 111195, across = down * std::cos(part.front().latitude * Degree);
	std::vector<std::pair<size_t, size_t>> open{ { 0, part.size() - 1 } };
	while (!open.empty())
	{
		auto const [a, b] = open.back();
		open.pop_back();
		double const ex = (part[b].longitude - part[a].longitude) * across, ey = (part[b].latitude - part[a].latitude) * down, l = ex * ex + ey * ey;
		double most = meters;
		size_t at = 0;
		for (size_t i = a + 1; i < b; ++i)
		{
			double const x = (part[i].longitude - part[a].longitude) * across, y = (part[i].latitude - part[a].latitude) * down, t = l > 0 ? std::clamp((x * ex + y * ey) / l, 0.0, 1.0) : 0;
			if (double const off = std::hypot(x - ex * t, y - ey * t); off > most) { most = off; at = i; }
		}
		if (!at) continue;
		keep[at] = true;
		open.push_back({ a, at });
		open.push_back({ at, b });
	}
	std::vector<TrackPoint> out;
	for (size_t i = 0; i < part.size(); ++i) if (keep[i]) out.push_back(part[i]);
	return out;
}
