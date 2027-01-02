#include "Transport.h"
#include "Log.h"
#include <algorithm>
#include <winrt/Windows.ApplicationModel.h>
#include <winrt/Windows.System.Threading.h>
#include <winrt/Windows.Web.Http.Headers.h>

using namespace winrt;
using Windows::Data::Json::JsonObject;

namespace carto
{
	namespace
	{
		int64_t DaysTo(int64_t y, int m, int d) // since 1970 (Howard Hinnant's days_from_civil)
		{
			y -= m <= 2;
			int64_t const era = y / 400, year = y - era * 400, day = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
			return era * 146097 + year * 365 + year / 4 - year / 100 + day - 719468;
		}

		// The timetables are in Central European time. Its summer goes from the last Sunday of March to that of October.
		int64_t SummerOf(int64_t minute, int64_t startsAt, int64_t endsAt)
		{
			auto const year = 1970 + minute / 1440 * 400 / 146097;
			auto const Sunday = [&](int month) { auto const d = DaysTo(year, month, 31); return d - (d - 3) % 7; };
			return minute >= Sunday(3) * 1440 + startsAt && minute < Sunday(10) * 1440 + endsAt ? 60 : 0;
		}
		int64_t ToUtc(int64_t local) { return local - 60 - SummerOf(local, 120, 180); }
		int64_t ToLocal(int64_t utc) { return utc + 60 + SummerOf(utc, 60, 60); }

		int64_t Minute(hstring const& iso) // "2027-01-02T07:00:00Z"; 0 when it is none
		{
			int y, m, d, h, n;
			return swscanf_s(iso.c_str(), L"%d-%d-%dT%d:%d", &y, &m, &d, &h, &n) == 5 ? DaysTo(y, m, d) * 1440 + h * 60 + n : 0;
		}

		std::wstring Iso(int64_t minute)
		{
			SYSTEMTIME t{};
			uint64_t const ticks = (uint64_t(minute) * 60 + 11644473600) * 10'000'000;
			FILETIME const file{ DWORD(ticks), DWORD(ticks >> 32) };
			FileTimeToSystemTime(&file, &t);
			wchar_t text[32];
			swprintf_s(text, L"%04d-%02d-%02dT%02d:%02d:00Z", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute);
			return text;
		}

		std::wstring Coordinates(Point p)
		{
			wchar_t text[48];
			swprintf_s(text, L"%.6f,%.6f", std::atan(std::sinh(Pi * (1 - 2 * p.y))) * 180 / Pi, (p.x - 0.5) * 360);
			return text;
		}

		std::string TextOf(JsonObject const& o, wchar_t const* name) { return o.HasKey(name) && o.GetNamedValue(name).ValueType() == Windows::Data::Json::JsonValueType::String ? to_string(o.GetNamedString(name)) : std::string(); }
		int64_t TimeOf(JsonObject const& o, wchar_t const* name) { return o.HasKey(name) ? Minute(o.GetNamedString(name, L"")) : 0; }

		Vehicle VehicleOf(std::string const& mode)
		{
			if (mode == "WALK") return Vehicle::Walk;
			if (mode == "TRAM") return Vehicle::Tram;
			if (mode == "SUBWAY") return Vehicle::Subway;
			if (mode == "SUBURBAN" || mode == "METRO") return Vehicle::Suburban;
			if (mode == "FERRY") return Vehicle::Ferry;
			if (mode == "FUNICULAR" || mode == "AERIAL_LIFT" || mode == "CABLE_CAR" || mode == "AREAL_LIFT") return Vehicle::Cable;
			if (mode.find("RAIL") != mode.npos || mode == "LONG_DISTANCE") return Vehicle::Train;
			return Vehicle::Bus;
		}

		std::string LineOf(JsonObject const& o)
		{
			auto name = TextOf(o, L"displayName");
			if (name.empty()) name = TextOf(o, L"routeShortName");
			if (auto const number = name.find(" ("); number != name.npos && number && name.back() == ')') name.resize(number); // "RB60 (76502)"
			return name;
		}

		Point PlaceOf(JsonObject const& place) { return FromLatLon(place.GetNamedNumber(L"lat", 0), place.GetNamedNumber(L"lon", 0)); }

		Halt CallOf(JsonObject const& place)
		{
			auto const planned = TextOf(place, L"scheduledTrack");
			auto platform = TextOf(place, L"track");
			if (platform.empty()) platform = planned;
			Halt c{ WholeName(TextOf(place, L"name")), PlatformOf(platform), PlaceOf(place), TimeOf(place, L"arrival"), TimeOf(place, L"departure"), TimeOf(place, L"scheduledArrival"), TimeOf(place, L"scheduledDeparture") };
			// A trip's first stop has no arrival, and its last one no departure.
			if (!c.arrives) { c.arrives = c.leaves; c.plannedArrives = c.plannedLeaves; }
			if (!c.leaves) { c.leaves = c.arrives; c.plannedLeaves = c.plannedArrives; }
			c.moved = !planned.empty() && PlatformOf(planned) != c.platform;
			if (!c.plannedArrives) c.plannedArrives = c.arrives;
			if (!c.plannedLeaves) c.plannedLeaves = c.leaves;
			return c;
		}

		// Google's encoded polyline.
		std::vector<Point> Unpack(JsonObject const& geometry)
		{
			auto const text = TextOf(geometry, L"points");
			double const unit = std::pow(10, -geometry.GetNamedNumber(L"precision", 6));
			std::vector<Point> way;
			int64_t lat = 0, lon = 0;
			size_t i = 0;
			auto const next = [&] {
				int64_t v = 0;
				for (int shift = 0; i < text.size() && shift < 60; shift += 5)
				{
					int const b = text[i++] - 63;
					v |= int64_t(b & 31) << shift;
					if (b < 32) break;
				}
				return v & 1 ? ~(v >> 1) : v >> 1;
			};
			while (i < text.size())
			{
				lat += next();
				lon += next();
				way.push_back(FromLatLon(double(int32_t(lat)) * unit, double(int32_t(lon)) * unit));
			}
			return way;
		}

		Connection ConnectionOf(JsonObject const& itinerary)
		{
			Connection c;
			for (auto const& value : itinerary.GetNamedArray(L"legs"))
			{
				auto const o = value.GetObject();
				Leg leg;
				leg.by = VehicleOf(TextOf(o, L"mode"));
				leg.meters = o.GetNamedNumber(L"distance", 0);
				leg.calls.push_back(CallOf(o.GetNamedObject(L"from")));
				if (leg.by != Vehicle::Walk)
				{
					leg.line = LineOf(o);
					leg.toward = WholeName(TextOf(o, L"headsign"));
					leg.agency = TextOf(o, L"agencyName");
					leg.live = o.GetNamedBoolean(L"realTime", false);
					leg.cancelled = o.GetNamedBoolean(L"cancelled", false);
					if (o.HasKey(L"intermediateStops")) for (auto const& stop : o.GetNamedArray(L"intermediateStops")) leg.calls.push_back(CallOf(stop.GetObject()));
				}
				leg.calls.push_back(CallOf(o.GetNamedObject(L"to")));
				// The leg's own times are the ones that count; at its ends the places also have those of the other leg.
				auto& first = leg.calls.front();
				auto& last = leg.calls.back();
				if (auto const t = TimeOf(o, L"startTime")) first.leaves = t;
				if (auto const t = TimeOf(o, L"scheduledStartTime")) first.plannedLeaves = t;
				if (auto const t = TimeOf(o, L"endTime")) last.arrives = t;
				if (auto const t = TimeOf(o, L"scheduledEndTime")) last.plannedArrives = t;
				if (o.HasKey(L"legGeometry")) leg.way = Unpack(o.GetNamedObject(L"legGeometry"));
				if (leg.way.size() < 2) { leg.way.clear(); for (auto const& call : leg.calls) leg.way.push_back(call.at); }
				if (leg.by == Vehicle::Walk && leg.Arrives() <= leg.Leaves() && leg.meters < 50) continue; // just another platform
				c.legs.push_back(std::move(leg));
			}
			return c;
		}

		Connection OnClock(Connection c) // of a timetable
		{
			for (auto& leg : c.legs) for (auto& call : leg.calls)
			{
				call.plannedArrives = call.arrives = ToUtc(call.arrives);
				call.plannedLeaves = call.leaves = ToUtc(call.leaves);
			}
			return c;
		}

		bool VehicleOnRails(Vehicle by) { return by <= Vehicle::Subway; } // and not in the street: both have a number 1

		long long Since(std::chrono::steady_clock::time_point start) { return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start).count(); }
	}

	// Transitous asks for the app's name, version and a contact in each request, and for open source and no commerce.
	JsonObject Transport::Ask(std::wstring const& what, std::chrono::seconds patience)
	{
		if (!isLive || CostNow() == Cost::None) return nullptr;
		Windows::Web::Http::HttpClient client{ nullptr };
		{
			std::lock_guard const lock(m_lock);
			if (!m_client)
			{
				m_client = Windows::Web::Http::HttpClient();
				auto const v = Windows::ApplicationModel::Package::Current().Id().Version();
				wchar_t name[120];
				swprintf_s(name, L"Cartograph/%u.%u.%u (+https://github.com/Scharkenberg/Cartograph)", v.Major, v.Minor, v.Build);
				m_client.DefaultRequestHeaders().UserAgent().TryParseAdd(name);
			}
			client = m_client;
		}
		auto const start = std::chrono::steady_clock::now();
		auto const call = what.substr(0, what.find(L'?')); // what follows says where the user is
		try
		{
			// Not as a string: some devices take the letters for Latin-1 when the answer doesn't say that they are UTF-8.
			auto const asking = client.GetBufferAsync(Windows::Foundation::Uri(L"https://api.transitous.org/api/" + what));
			if (asking.wait_for(patience) != Windows::Foundation::AsyncStatus::Completed)
			{
				asking.Cancel();
				Log(L"Transitous: %ls: no answer, %lld ms", call.c_str(), Since(start));
				return nullptr;
			}
			auto const data = asking.GetResults();
			auto const json = JsonObject::Parse(to_hstring(std::string_view(reinterpret_cast<char const*>(data.data()), data.Length())));
			Log(L"Transitous: %ls: %u KB, %lld ms", call.c_str(), data.Length() >> 10, Since(start));
			return json;
		}
		catch (hresult_error const& e) { Log(L"Transitous: %ls: error 0x%08X, %lld ms", call.c_str(), static_cast<uint32_t>(e.code()), Since(start)); }
		return nullptr;
	}

	bool Transport::IsOpen(std::function<void()> then)
	{
		if (!m_isOpen && !m_opening.exchange(true))
			Windows::System::Threading::ThreadPool::RunAsync([self = shared_from_this(), then = std::move(then)](auto&&) {
				self->Timetables();
				self->m_isOpen = true;
				then();
			});
		return m_isOpen;
	}

	std::vector<std::shared_ptr<Transit const>> Transport::Timetables()
	{
		std::lock_guard const lock(m_lock);
		if (m_listed == m_changes + 1) return m_list;
		auto& all = m_list;
		all.clear();
		m_listed = m_changes + 1;
		WIN32_FIND_DATAW found;
		HANDLE const search = FindFirstFileExW((m_folder + L"\\*.transit").c_str(), FindExInfoBasic, &found, FindExSearchNameMatch, nullptr, 0);
		if (search == INVALID_HANDLE_VALUE) return all;
		do
		{
			std::wstring const name = found.cFileName;
			auto& open = m_open[name];
			if (!open)
			{
				auto const start = std::chrono::steady_clock::now();
				try
				{
					file_handle const file{ CreateFile2((m_folder + L"\\" + name).c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, OPEN_EXISTING, nullptr) };
					std::vector<uint8_t> data(found.nFileSizeLow);
					DWORD done = 0;
					if (!file || !ReadFile(file.get(), data.data(), DWORD(data.size()), &done, nullptr) || done != data.size()) throw std::runtime_error("cannot be read");
					open = std::make_shared<Transit const>(data);
					Log(L"timetable: %ls opened, %lld ms", name.c_str(), Since(start));
				}
				catch (std::exception const& e) { Log(L"timetable: %ls: %hs", name.c_str(), e.what()); }
			}
			if (open) all.push_back(open);
		} while (FindNextFileW(search, &found));
		FindClose(search);
		return all;
	}

	std::pair<Transport::Stop, std::vector<Platform>> Transport::Platforms(Point at, std::string const& name, std::string const& kind)
	{
		auto const stop = StopOf(name);
		for (auto const& t : Timetables())
			if (auto const station = t->Find(at, stop, kind)) return { { t->PlaceOf(*station), t->ShortName(*station), std::string(t->KindOf(*station)) }, t->PlatformsOf(*station) };
		return { { at, stop, kind }, {} };
	}

	std::vector<Departure> Transport::Departures(Point at, std::string const& full, std::string const& kind, int64_t from, size_t most, bool live)
	{
		std::vector<Departure> all;
		auto const name = StopOf(full);
		bool const one = name.size() < full.size(); // just a platform
		auto const wanted = StopKey(name);
		auto const closestOf = [&](std::vector<Platform> const& platforms) {
			auto const it = std::min_element(platforms.begin(), platforms.end(), [&](Platform const& a, Platform const& b) { return Meters(a.at, at) < Meters(b.at, at); });
			return it != platforms.end() && Meters(it->at, at) < 10 ? &*it : nullptr;
		};
		auto const platforms = one ? Platforms(at, name, "tram_stop").second : std::vector<Platform>();
		auto const* const own = closestOf(platforms);
		try
		{
			if (auto const answer = !live ? nullptr : Ask(L"v6/stoptimes?center=" + Coordinates(at) + (one ? L"&radius=60" : L"&radius=250") + L"&withAlerts=false&n=" + std::to_wstring(most * (one ? 4 : 2)) + L"&time=" + Iso(from), std::chrono::seconds(8)))
			{
				struct Found { Departure d; std::string stop; double away; int match; };
				std::vector<Found> found;
				for (auto const& value : answer.GetNamedArray(L"stopTimes"))
				{
					auto const o = value.GetObject();
					auto const place = o.GetNamedObject(L"place");
					auto const call = CallOf(place);
					if (TextOf(o, L"pickupDropoffType") == "NOT_ALLOWED" || TextOf(place, L"pickupType") == "NOT_ALLOWED") continue;
					Departure d;
					d.at = call.leaves;
					d.planned = call.plannedLeaves;
					d.by = VehicleOf(TextOf(o, L"mode"));
					d.line = LineOf(o);
					d.toward = WholeName(TextOf(o, L"headsign"));
					if (d.toward == "Fahrt endet hier") continue; // Dresden's way to say that nobody gets on
					d.platform = call.platform;
					d.moved = call.moved;
					if (d.platform.empty()) d.platform = CodeAt(call);
					// The other side of the road is not where someone waits who asks for this one.
					if (one && !(Meters(at, call.at) < 3 || (own && !d.platform.empty() && ("/" + own->code + "/").find("/" + d.platform + "/") != std::string::npos && VehicleOnRails(d.by) == VehicleOnRails(own->by)))) continue;
					d.live = o.GetNamedBoolean(L"realTime", false);
					d.cancelled = o.GetNamedBoolean(L"cancelled", false) || o.GetNamedBoolean(L"tripCancelled", false);
					d.id = TextOf(o, L"tripId");
					auto const key = StopKey(call.stop);
					auto const city = key.find(' ');
					int const match = MatchStop(wanted, key, city == key.npos ? key : key.substr(city + 1));
					double const away = Meters(at, call.at);
					if (one ? !match && away >= 3 : !Transit::IsSame(kind, match, away, 1u << int(d.by))) continue;
					found.push_back({ std::move(d), call.stop, away, match });
				}
				// The same choice as in Transit::StationsAt.
				int best = 0;
				for (auto const& f : found) best = std::max(best, f.match);
				auto const closest = std::min_element(found.begin(), found.end(), [](Found const& a, Found const& b) { return std::tuple(-a.match, a.away) < std::tuple(-b.match, b.away); });
				for (auto& f : found) if (f.match == best && (best == 2 || f.stop == closest->stop)) all.push_back(f.d);
			}
		}
		catch (hresult_error const& e) { Log(L"Transitous: an answer that makes no sense, 0x%08X", static_cast<uint32_t>(e.code())); }
		try
		{
			if (all.empty()) for (auto const& t : Timetables())
			{
				if (!t->Knows(ToLocal(from))) continue;
				for (auto const station : t->StationsAt(at, name, kind))
				{
					auto const places = one ? t->PlatformsOf(station) : std::vector<Platform>();
					auto const* const only = closestOf(places);
					if (one && !only) continue;
					// Where nothing leaves for a whole day, people want to know when the next one does.
					std::vector<Departure> next;
					for (int day = 0; next.empty() && day < (live ? 8 : 1); ++day) next = t->Departures(station, ToLocal(from) + day * 1440, most, only);
					for (auto& d : next) { d.at = d.planned = ToUtc(d.at); all.push_back(std::move(d)); }
				}
			}
		}
		catch (std::exception const& e) { Log(L"timetable: %hs", e.what()); }
		std::stable_sort(all.begin(), all.end(), [](Departure const& a, Departure const& b) { return a.at < b.at; });
		// Several countries and companies tell of the same train.
		for (size_t i = 0; i < all.size(); ++i)
			all.erase(std::remove_if(all.begin() + ptrdiff_t(i) + 1, all.end(), [&, goal = StopKey(all[i].toward)](Departure const& d) {
				return d.planned == all[i].planned && d.line == all[i].line && d.by == all[i].by && (d.platform == all[i].platform || d.platform.empty() || all[i].platform.empty()) && MatchStop(StopKey(d.toward), goal, goal); }), all.end());
		if (all.size() > most) all.resize(most);
		for (auto& d : all) if (VehicleOnRails(d.by)) d.toward = TrainStop(d.toward);
		return all;
	}

	std::optional<Transport::Stop> Transport::Find(Point at, std::string const& name, std::string const& kind)
	{
		if (!IsStop(kind)) return {};
		for (auto const& t : Timetables())
			if (auto const station = t->Find(at, name, kind)) return Stop{ t->PlaceOf(*station), t->ShortName(*station), std::string(t->KindOf(*station)) };
		return {};
	}

	void Transport::ReplaceStops(TileId tile, TileMesh& places)
	{
		auto const all = Timetables();
		if (all.empty()) return;
		double const side = std::exp2(-tile.z);
		std::erase_if(places.pois, [&](Poi const& p) {
			if (places.KindOf(p) == "railway") return true; // OpenStreetMap's historic=railway: a monument or an old line, no station
			bool const old = places.KindOf(p) == "railway_station"; // its building may still be in use
			return (p.category == Category::Stops || old) && Find({ (tile.x + p.x / double(TileExtent)) * side, (tile.y + p.y / double(TileExtent)) * side }, std::string(places.NameOf(p)), old ? "station" : std::string(places.KindOf(p)));
		});
		places.fromRegion = true;
		for (auto const& t : all) t->AddStops(tile, places);
	}

	std::optional<Connection> Transport::Ride(Departure const& d)
	{
		auto ride = FindRide(d);
		if (ride) NameStops(*ride);
		return ride;
	}

	std::string Transport::CodeAt(Halt const& call)
	{
		for (auto const& t : Timetables()) if (auto const& code = t->CodeAt(call.at, call.stop); !code.empty()) return code;
		return {};
	}

	void Transport::NameStops(Connection& c)
	{
		auto const all = Timetables();
		for (auto& leg : c.legs) for (auto& call : leg.calls)
		{
			if (leg.by != Vehicle::Walk && call.platform.empty()) call.platform = CodeAt(call);
			call.shortName = call.stop;
			for (auto const& t : all) if (auto name = t->WithoutCity(call.stop); name.size() < call.shortName.size()) call.shortName = std::move(name);
			if (leg.by == Vehicle::Walk || !VehicleOnRails(leg.by)) continue;
			auto const city = call.stop.substr(0, call.stop.size() - call.shortName.size());
			call.stop = TrainStop(call.stop);
			call.shortName = !city.empty() && call.stop.starts_with(city) ? call.stop.substr(city.size()) : call.stop;
		}
		for (auto& leg : c.legs) if (leg.by != Vehicle::Walk && VehicleOnRails(leg.by)) leg.toward = TrainStop(leg.toward);
	}

	std::optional<Connection> Transport::FindRide(Departure const& d)
	{
		try
		{
			if (d.id.empty())
			{
				// Trips have numbers in their timetable, so another one may answer with something else: the time tells.
				for (auto const& t : Timetables())
				{
					if (!t->Knows(ToLocal(d.planned))) continue;
					try
					{
						Connection c;
						c.legs.push_back(t->Ride(d));
						c = OnClock(std::move(c));
						if (c.Leaves() == d.planned && c.legs[0].line == d.line && TrainStop(c.legs[0].toward) == TrainStop(d.toward)) return c;
					}
					catch (std::exception const&) {}
				}
				return {};
			}
			auto const answer = Ask(L"v6/trip?tripId=" + std::wstring(Windows::Foundation::Uri::EscapeComponent(to_hstring(d.id))), std::chrono::seconds(8));
			if (!answer) return {};
			auto c = ConnectionOf(answer);
			for (auto& leg : c.legs)
			{
				auto const on = std::find_if(leg.calls.begin(), leg.calls.end(), [&](Halt const& call) { return call.plannedLeaves == d.planned; });
				if (leg.by == Vehicle::Walk || on == leg.calls.end() || on + 1 == leg.calls.end()) continue;
				// What lies behind is of no use.
				auto const closest = std::min_element(leg.way.begin(), leg.way.end(), [&](Point a, Point b) { return std::hypot(a.x - on->at.x, a.y - on->at.y) < std::hypot(b.x - on->at.x, b.y - on->at.y); });
				if (leg.way.end() - closest > 1) leg.way.erase(leg.way.begin(), closest);
				leg.calls.erase(leg.calls.begin(), on);
				Connection ride;
				ride.legs.push_back(std::move(leg));
				return ride;
			}
		}
		catch (hresult_error const& e) { Log(L"Transitous: an answer that makes no sense, 0x%08X", static_cast<uint32_t>(e.code())); }
		return {};
	}

	std::vector<Connection> Transport::Connect(Point from, Point to, int64_t when, bool arrive)
	{
		uint32_t const mine = ++m_searches;
		std::vector<Connection> all;
		try
		{
			if (auto const answer = Ask(L"v6/plan?fromPlace=" + Coordinates(from) + L"&toPlace=" + Coordinates(to) + L"&time=" + Iso(when) + L"&arriveBy=" + (arrive ? L"true" : L"false") + L"&numItineraries=5&withFares=false", std::chrono::seconds(12)))
				for (auto const& value : answer.GetNamedArray(L"itineraries"))
				{
					auto c = ConnectionOf(value.GetObject());
					if (std::any_of(c.legs.begin(), c.legs.end(), [](Leg const& l) { return l.by != Vehicle::Walk; })) all.push_back(std::move(c));
				}
		}
		catch (hresult_error const& e) { Log(L"Transitous: an answer that makes no sense, 0x%08X", static_cast<uint32_t>(e.code())); all.clear(); }
		if (mine != m_searches) return {};
		if (all.empty()) all = Offline(from, to, when, arrive, mine);
		if (mine != m_searches) return {};
		std::stable_sort(all.begin(), all.end(), [](Connection const& a, Connection const& b) { return a.Leaves() < b.Leaves(); });
		if (arrive && all.size() > 6) all.erase(all.begin(), all.end() - 6);
		if (all.size() > 6) all.resize(6);
		for (auto& c : all) NameStops(c);
		return all;
	}

	std::vector<Connection> Transport::Offline(Point from, Point to, int64_t when, bool arrive, uint32_t mine)
	{
		auto const start = std::chrono::steady_clock::now();
		std::vector<Connection> all;
		try
		{
			for (auto const& t : Timetables())
				if (t->Knows(ToLocal(when)))
					for (auto& c : t->Connect(from, to, ToLocal(when), arrive, 5, [&] { return mine != m_searches; })) all.push_back(OnClock(std::move(c)));
			// The timetable only guesses the walks. Here are real ones, for those at both ends.
			std::map<std::pair<double, double>, std::optional<Route>> known;
			auto const walk = [&](Leg& leg, bool first) {
				if (leg.by != Vehicle::Walk || mine != m_searches) return;
				auto const& stop = first ? leg.calls.back().at : leg.calls.front().at;
				auto [it, isNew] = known.try_emplace({ stop.x + (first ? 0 : 1), stop.y });
				if (isNew) it->second = m_regions->Way({ leg.calls.front().at, leg.calls.back().at }, Travel::Foot);
				if (!it->second) return;
				leg.way = it->second->line;
				leg.meters = it->second->meters;
				auto const takes = std::max<int64_t>(1, std::llround(std::ceil(it->second->seconds / 60)));
				auto& a = leg.calls.front();
				auto& b = leg.calls.back();
				if (first) a.leaves = a.arrives = a.plannedLeaves = a.plannedArrives = b.arrives - takes;
				else b.leaves = b.arrives = b.plannedLeaves = b.plannedArrives = a.leaves + takes;
			};
			for (auto& c : all)
			{
				walk(c.legs.front(), true);
				walk(c.legs.back(), false);
				for (auto& leg : c.legs) if (leg.by == Vehicle::Walk && !leg.meters) leg.meters = Meters(leg.calls.front().at, leg.calls.back().at) * 1.3;
			}
			// A walk that is longer than thought misses the ride.
			if (std::any_of(all.begin(), all.end(), [&](Connection const& c) { return arrive ? c.Arrives() <= when : c.Leaves() >= when; }))
				all.erase(std::remove_if(all.begin(), all.end(), [&](Connection const& c) { return arrive ? c.Arrives() > when : c.Leaves() < when; }), all.end());
		}
		catch (std::exception const& e) { Log(L"timetable: %hs", e.what()); }
		Log(L"timetable: %zu connections, %lld ms", all.size(), Since(start));
		return all;
	}

	fire_and_forget Transport::Renew()
	{
		auto const self = shared_from_this();
		co_await resume_background();
		m_regions->Open();
		std::string sources;
		for (auto const& r : m_regions->List()) if (!r.source.empty()) sources += r.source + ";";
		{
			std::lock_guard const lock(m_lock);
			auto const now = std::chrono::steady_clock::now();
			if (m_renewing || (sources == m_askedFor && m_asked.time_since_epoch().count() && now - m_asked < std::chrono::hours(6))) co_return;
			if (!sources.empty() && CostNow() != Cost::Free) co_return;
			m_renewing = true;
			m_asked = now;
			m_askedFor = sources;
		}
		struct Done { Transport& t; ~Done() { std::lock_guard const lock(t.m_lock); t.m_renewing = false; } } const done{ *this };
		try
		{
			std::vector<std::wstring> wanted;
			if (!sources.empty())
			{
				auto const data = co_await GetPublished(L"transit.json");
				for (auto const& value : Windows::Data::Json::JsonArray::Parse(to_hstring(std::string_view(reinterpret_cast<char const*>(data.data()), data.Length()))))
				{
					auto const o = value.GetObject();
					bool needed = false;
					for (auto const& region : o.GetNamedArray(L"regions")) needed = needed || (";" + sources).find(";" + to_string(region.GetString()) + ";") != std::string::npos;
					if (!needed) continue;
					std::wstring const file = std::wstring(o.GetNamedString(L"id")) + L".transit", path = m_folder + L"\\" + file;
					wanted.push_back(file);
					TransitHead head{};
					{
						file_handle const old{ CreateFile2(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, OPEN_EXISTING, nullptr) };
						DWORD read = 0;
						if (!old || !ReadFile(old.get(), &head, sizeof head, &read, nullptr) || read != sizeof head) head = {};
					}
					if (head.mark == TransitHead::Mark && head.day == uint32_t(o.GetNamedNumber(L"day")) && head.size + sizeof head == uint32_t(o.GetNamedNumber(L"bytes"))) continue;
					auto const fresh = co_await GetPublished(hstring(file));
					auto const open = std::make_shared<Transit const>(std::vector<uint8_t>(fresh.data(), fresh.data() + fresh.Length())); // throws when it is damaged
					file_handle out{ CreateFile2((path + L".new").c_str(), GENERIC_WRITE, 0, CREATE_ALWAYS, nullptr) };
					DWORD written = 0;
					bool const whole = out && WriteFile(out.get(), fresh.data(), fresh.Length(), &written, nullptr) && written == fresh.Length();
					out.close();
					std::lock_guard const lock(m_lock);
					if (!whole || !MoveFileExW((path + L".new").c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING)) throw_last_error();
					m_open[file] = open;
					++m_changes;
					Log(L"timetable: %ls is here, %u KB, %u days", file.c_str(), fresh.Length() >> 10, open->Days());
				}
			}
			std::lock_guard const lock(m_lock);
			WIN32_FIND_DATAW found;
			HANDLE const search = FindFirstFileExW((m_folder + L"\\*.transit").c_str(), FindExInfoBasic, &found, FindExSearchNameMatch, nullptr, 0);
			if (search == INVALID_HANDLE_VALUE) co_return;
			do
			{
				if (std::find(wanted.begin(), wanted.end(), found.cFileName) != wanted.end()) continue;
				DeleteFileW((m_folder + L"\\" + found.cFileName).c_str());
				m_open.erase(found.cFileName);
				++m_changes;
			} while (FindNextFileW(search, &found));
			FindClose(search);
		}
		catch (hresult_error const& e)
		{
			Log(L"timetable: error 0x%08X", static_cast<uint32_t>(e.code()));
			std::lock_guard const lock(m_lock);
			m_asked = {}; // again when the network changes
		}
		catch (std::exception const& e) { Log(L"timetable: %hs", e.what()); }
	}
}
