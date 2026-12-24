#include "GroundLabels.hpp"

#include "Json.hpp"
#include "Paths.hpp"
#include "TextLines.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace ESMiniView
{
namespace
{

const int kAirborneSpeed = 50;	// knots, above it an aircraft counts as flying
const int kRollingSpeed = 25;	// above it some items give the speed instead
const int kParkedSpeed = 2;		// up to it an unidentified aircraft gets no label
const std::size_t kLongestStand = 4;	// letters of the scratch pad that are shown for the stand
const double kRunwayHalfWidth = 0.0162;	// nautical miles, 30 metres
const double kRadians = 3.14159265358979323846 / 180.0;

Shade ReadShade(const Json& value, const Shade& fallback = Shade())
{
	if (value.GetKind() != Json::Kind::Object)
		return fallback;
	const auto part = [&](const char* name, int missing)
		{ return static_cast<unsigned char>(std::max(0, std::min(255, value[name].Whole(missing)))); };
	return { part("r", 0), part("g", 0), part("b", 0), part("a", 255) };
}

GroundStyle ReadStyle(const Json& value)
{
	GroundStyle style;
	for (const Json& line : value["definition"].Items())
	{
		style.lines.emplace_back();
		if (line.GetKind() == Json::Kind::Text)
			style.lines.back().push_back(Lower(line.Text()));
		for (const Json& item : line.Items())
			style.lines.back().push_back(Lower(item.Text()));
	}
	style.background = ReadShade(value["background_color"]);
	style.backgroundOnRunway = ReadShade(value["background_color_on_runway"], style.background);
	style.text = ReadShade(value["text_color"], { 255, 255, 255, 255 });
	return style;
}

// Pairs of latitude and longitude, the way sector files write them.
GroundArea ReadArea(const Json& value)
{
	GroundArea area;
	for (const Json& pair : value.Items())
	{
		GeoPoint point;
		if (pair.Items().size() == 2 && ParseCoordinate(pair.Items()[0].Text(), point.lat) && ParseCoordinate(pair.Items()[1].Text(), point.lon))
			area.push_back(point);
	}
	if (area.size() < 3)
		area.clear();
	return area;
}

GroundAirport ReadAirport(const Json& value)
{
	GroundAirport airport;
	for (const Json& entry : value["runways"].Items())
	{
		GroundRunway runway;
		const std::string name = entry["runway_name"].Text();
		const std::size_t slash = name.find('/');
		runway.name[0] = name.substr(0, slash);
		if (slash != std::string::npos)
			runway.name[1] = name.substr(slash + 1);
		runway.area = ReadArea(entry["path"]);
		if (!runway.area.empty())
			airport.runways.push_back(runway);
	}
	for (const Json& entry : value["georeference_correlation_areas"].Items())
	{
		const GroundArea area = ReadArea(entry);
		if (!area.empty())
			airport.stands.push_back(area);
	}
	return airport;
}

GroundProfile ReadProfile(const Json& value)
{
	GroundProfile profile;
	profile.name = value["name"].Text();

	const Json& font = value["font"];
	profile.font = font["font_name"].Text(profile.font);
	const std::string weight = Lower(font["weight"].Text());
	profile.bold = weight == "bold";
	profile.italic = weight == "italic";
	static const char* const sizes[] = { "one", "two", "three", "four", "five" };
	for (std::size_t i = 0; i < profile.sizes.size(); ++i)
		profile.sizes[i] = std::max(6, std::min(60, font["sizes"][sizes[i]].Whole(profile.sizes[i])));

	const Json& filters = value["filters"];
	profile.highest = filters["hide_above_alt"].Whole(0);
	profile.fastest = filters["hide_above_spd"].Whole(0);
	profile.range = filters["radar_range_nm"].Number(0.0);
	profile.identified = filters["pro_mode"]["enable"].Boolean(false);
	profile.anySquawk = filters["pro_mode"]["accept_pilot_squawk"].Boolean(false);
	for (const Json& squawk : filters["pro_mode"]["do_not_autocorrelate_squawks"].Items())
		profile.sharedSquawks.push_back(squawk.Text());

	const Json& labels = value["labels"];
	profile.apart = labels["auto_deconfliction"].Boolean(true);
	profile.leader = std::max(0, std::min(500, labels["leader_line_length"].Whole(profile.leader)));
	profile.speedForGate = labels["use_aspeed_for_gate"].Boolean(false);
	profile.squawkError = ReadShade(labels["squawk_error_color"], { 255, 255, 0, 255 });
	static const char* const kinds[] = { "departure", "arrival", "airborne", "uncorrelated" };
	for (std::size_t i = 0; i < profile.styles.size(); ++i)
		profile.styles[i] = ReadStyle(labels[kinds[i]]);
	profile.airborneByRoute = labels["airborne"]["use_departure_arrival_coloring"].Boolean(false);

	const Json& targets = value["targets"];
	profile.shapes = targets["show_primary_target"].Boolean(true);
	profile.target = ReadShade(targets["target_color"], { 255, 242, 73, 255 });
	profile.history[0] = ReadShade(targets["history_one_color"], { 0, 255, 255, 255 });
	profile.history[1] = ReadShade(targets["history_two_color"], { 0, 219, 219, 255 });
	profile.history[2] = ReadShade(targets["history_three_color"], { 0, 183, 183, 255 });

	for (const auto& airport : value["maps"].Members())
		profile.airports[airport.first] = ReadAirport(airport.second);
	return profile;
}

bool Inside(const GroundArea& area, const GeoPoint& point)
{
	bool inside = false;
	for (std::size_t i = 0, last = area.size() - 1; i < area.size(); last = i++)
	{
		const GeoPoint& a = area[i];
		const GeoPoint& b = area[last];
		if ((a.lat > point.lat) != (b.lat > point.lat)
			&& point.lon < (b.lon - a.lon) * (point.lat - a.lat) / (b.lat - a.lat) + a.lon)
			inside = !inside;
	}
	return inside;
}

// A strip around the centreline.
GroundArea AreaOf(const Runway& runway)
{
	const GeoPoint& a = runway.threshold[0];
	const GeoPoint& b = runway.threshold[1];
	const double perLon = 60.0 * std::max(0.01, std::cos(a.lat * kRadians));
	const double north = (b.lat - a.lat) * 60.0;
	const double east = (b.lon - a.lon) * perLon;
	const double length = std::sqrt(north * north + east * east);
	if (length < 0.01)
		return GroundArea();
	const double lat = east / length * kRunwayHalfWidth / 60.0;
	const double lon = -north / length * kRunwayHalfWidth / perLon;
	return { { a.lat + lat, a.lon + lon }, { b.lat + lat, b.lon + lon }, { b.lat - lat, b.lon - lon }, { a.lat - lat, a.lon - lon } };
}

bool Contains(const std::vector<std::string>& list, const std::string& text)
{
	return std::find(list.begin(), list.end(), text) != list.end();
}

std::string Or(const std::string& text, const char* missing)
{
	return text.empty() ? missing : text;
}

// The first three letters, the number and the letter: MIMFO1M is MIM1M.
std::string ShortSid(const std::string& sid)
{
	return sid.size() <= 5 ? sid : sid.substr(0, 3) + sid.substr(sid.size() - 2);
}

} // namespace

// ---- settings --------------------------------------------------------------------------

bool GroundSettings::Load(const std::string& path)
{
	m_Profiles.clear();
	m_Sizes.clear();

	std::string text;
	Json file;
	if (!ReadWholeFile(path, text) || !Json::Parse(text, file))
		return false;
	for (const Json& entry : file.Items())
		if (!entry["name"].Text().empty() && Find(entry["name"].Text()) == nullptr)
			m_Profiles.push_back(ReadProfile(entry));

	// Type, wing span, length and tail span in feet.
	if (ReadWholeFile(DirectoryOf(path) + "\\aircraft-data.csv", text))
	{
		LineReader lines(text);
		std::string_view line;
		std::vector<std::string_view> fields;
		while (lines.Next(line))
		{
			if (line.substr(0, 3) == "\xEF\xBB\xBF")
				line.remove_prefix(3);
			Split(line, ',', fields);
			if (fields.size() < 3)
				continue;
			const AircraftSize size = { ToDouble(fields[1]), ToDouble(fields[2]) };
			if (size.span > 0.0 && size.length > 0.0)
				m_Sizes[Trim(std::string(fields[0]))] = size;
		}
	}
	return !m_Profiles.empty();
}

std::vector<std::string> GroundSettings::Names() const
{
	std::vector<std::string> names;
	for (const GroundProfile& profile : m_Profiles)
		names.push_back(profile.name);
	return names;
}

const GroundProfile* GroundSettings::Find(const std::string& name) const
{
	for (const GroundProfile& profile : m_Profiles)
		if (profile.name == name)
			return &profile;
	return nullptr;
}

AircraftSize GroundSettings::SizeOf(const Target& target) const
{
	const auto found = m_Sizes.find(target.type);
	if (found != m_Sizes.end())
		return found->second;
	switch (target.wake)
	{
	case 'L': return { 36.0, 28.0 };
	case 'H': return { 200.0, 210.0 };
	case 'J': return { 261.0, 238.0 };
	default: return { 117.0, 123.0 };
	}
}

GroundOptions GroundOptions::Of(const AsrFile& asr)
{
	GroundOptions options;
	const auto text = [&](const char* key)
	{
		const auto found = asr.ground.find(key);
		return found == asr.ground.end() ? std::string() : found->second;
	};
	const auto number = [&](const char* key, int fallback) { return ToInt(text(key), fallback); };
	options.profile = text("ActiveProfile");
	options.airport = text("Airport");
	options.fontSize = std::max(1, std::min(5, number("FontSize", options.fontSize)));
	options.type = number("ShowAircraftType", 1) != 0;
	options.sid = number("ShowSID", 1) != 0;
	options.wake = number("ShowWakeTurb", 1) != 0;
	options.afterglow = number("Afterglow", 1) != 0;
	options.groundTrail = number("GndTrailsDots", options.groundTrail);
	options.airborneTrail = number("AppTrailsDots", options.airborneTrail);
	return options;
}

// ---- the rules -------------------------------------------------------------------------

namespace
{

double Miles(const GeoPoint& a, const GeoPoint& b)
{
	const double north = (a.lat - b.lat) * 60.0;
	const double east = (a.lon - b.lon) * 60.0 * std::cos(a.lat * kRadians);
	return std::sqrt(north * north + east * east);
}

} // namespace

GroundLabels::GroundLabels(const GroundProfile& profile, const GroundOptions& options, const SectorData& sector,
	const std::vector<std::string>& activeRunways, int transitionAltitude)
	: m_Profile(profile)
	, m_Options(options)
	, m_Sector(sector)
	, m_TransitionAltitude(transitionAltitude)
{
	const auto known = profile.airports.find(options.airport);
	if (known != profile.airports.end())
		m_Airport = &known->second;
	if (options.airport.empty())
		return;
	m_Position = sector.airports.Find(options.airport);

	const auto active = [&](const std::string& name) { return !name.empty() && Contains(activeRunways, options.airport + " " + name); };
	if (m_Airport != nullptr && !m_Airport->runways.empty())
	{
		for (const GroundRunway& runway : m_Airport->runways)
			if (active(runway.name[0]) || active(runway.name[1]))
				m_Runways.push_back(runway.area);
		return;
	}
	for (const auto& runway : sector.runways.All())
	{
		if (runway.first.compare(0, options.airport.size(), options.airport) != 0
			|| !(active(runway.second.ident[0]) || active(runway.second.ident[1])))
			continue;
		const GroundArea area = AreaOf(runway.second);
		if (!area.empty())
			m_Runways.push_back(area);
	}
}

bool GroundLabels::OnStand(const GeoPoint& point) const
{
	return m_Airport != nullptr && std::any_of(m_Airport->stands.begin(), m_Airport->stands.end(),
		[&](const GroundArea& area) { return Inside(area, point); });
}

bool GroundLabels::OnRunway(const GeoPoint& point) const
{
	return std::any_of(m_Runways.begin(), m_Runways.end(), [&](const GroundArea& area) { return Inside(area, point); });
}

bool GroundLabels::Identified(const Target& target) const
{
	if (!m_Profile.identified)
		return true;
	if (!target.planned)
		return false;
	return (!target.assignedSquawk.empty() && target.squawk == target.assignedSquawk)
		|| (m_Profile.anySquawk && !Contains(m_Profile.sharedSquawks, target.squawk));
}

// A view that is not made for vSMR does not say which airport it is about. There an
// aircraft is arriving when it is nearer to where it is going than to where it came from.
bool GroundLabels::Arriving(const Target& target) const
{
	if (!m_Options.airport.empty())
		return target.destination == m_Options.airport && target.origin != m_Options.airport;
	const NamedPoint* const to = m_Sector.airports.Find(target.destination);
	const NamedPoint* const from = m_Sector.airports.Find(target.origin);
	return to != nullptr && (from == nullptr || Miles(target.position, to->position) < Miles(target.position, from->position));
}

GroundLabel GroundLabels::Describe(const Target& target) const
{
	GroundLabel label;
	if ((m_Profile.highest > 0 && target.altitude > m_Profile.highest) || (m_Profile.fastest > 0 && target.groundSpeed > m_Profile.fastest))
		return label;
	if (m_Position != nullptr && m_Profile.range > 0.0 && Miles(target.position, m_Position->position) > m_Profile.range)
		return label;
	label.shown = true;

	const bool identified = Identified(target);
	label.airborne = target.groundSpeed > kAirborneSpeed;
	label.labelled = !OnStand(target.position) && (identified || target.groundSpeed > kParkedSpeed);
	if (!label.labelled)
		return label;

	const GroundKind route = Arriving(target) ? GroundKind::Arrival : GroundKind::Departure;
	const GroundKind kind = !identified ? GroundKind::Uncorrelated : label.airborne ? GroundKind::Airborne : route;
	const GroundStyle& style = m_Profile.styles[static_cast<std::size_t>(kind)];
	const GroundStyle& colors = kind == GroundKind::Airborne && m_Profile.airborneByRoute
		? m_Profile.styles[static_cast<std::size_t>(route)] : style;
	label.background = OnRunway(target.position) ? colors.backgroundOnRunway : colors.background;
	label.text = colors.text;

	for (const std::vector<std::string>& items : style.lines)
	{
		std::vector<GroundWord> line;
		for (const std::string& item : items)
			for (GroundWord& word : Words(item, target, identified))
				line.push_back(std::move(word));
		if (!line.empty())
			label.lines.push_back(std::move(line));
	}
	label.labelled = !label.lines.empty();
	return label;
}

// What an item says, which may be nothing. An aircraft that is not identified keeps what
// its flight plan says to itself.
std::vector<GroundWord> GroundLabels::Words(const std::string& item, const Target& target, bool identified) const
{
	const auto word = [](const std::string& text)
		{ return text.empty() ? std::vector<GroundWord>() : std::vector<GroundWord>(1, GroundWord{ text, false }); };
	const auto speedOr = [&](const std::string& text)
		{ return target.groundSpeed > kRollingSpeed ? std::to_string(target.groundSpeed) : text; };
	const auto type = [&] { return word(!m_Options.type ? "" : identified && target.planned ? target.type : "NoFPL"); };
	const auto gate = [&]() -> std::string
	{
		if (!identified)
			return "NoGate";
		if (m_Profile.speedForGate)
			return target.assignedSpeed > 0 ? std::to_string(target.assignedSpeed) : "NoGate";
		return Or(target.scratch.substr(0, kLongestStand), "NoGate");
	};
	const bool wrong = target.planned && !target.assignedSquawk.empty() && target.squawk != target.assignedSquawk;
	const std::vector<GroundWord> error(wrong ? 1 : 0, GroundWord{ "A" + target.assignedSquawk, true });
	char text[32];

	if (item == "callsign")
	{
		const char* const way = target.communication == 'T' || target.communication == 't' ? "/t"
			: target.communication == 'R' || target.communication == 'r' ? "/r" : "";
		return word(target.callsign + way);
	}
	if (item == "groundstatus")
		return word(Or(target.groundState, "STS"));
	if (item == "actype")
		return type();
	if (item == "sctype")
		return wrong ? error : type();
	if (item == "sqerror")
		return error;
	if (item == "deprwy")
		return word(Or(target.departureRunway, "RWY"));
	if (item == "seprwy")
		return word(speedOr(Or(target.departureRunway, "RWY")));
	if (item == "arvrwy")
		return word(Or(target.runway, "RWY"));
	if (item == "srvrwy")
		return word(speedOr(Or(target.runway, "RWY")));
	if (item == "origin")
		return word(identified ? Or(target.origin, "????") : "????");
	if (item == "dest")
		return word(identified ? Or(target.destination, "????") : "????");
	if (item == "gate")
		return word(gate());
	if (item == "sate")
		return word(speedOr(gate()));
	if (item == "uk_stand")
		return word(Or(target.stand, "NoGate"));
	if (item == "flightlevel")
	{
		if (target.altitude <= m_TransitionAltitude)
			snprintf(text, sizeof(text), "A%02d", std::max(0, target.altitude) / 100);
		else
			snprintf(text, sizeof(text), "%03d", target.flightLevel / 100);
		return word(text);
	}
	if (item == "gs")
		return word(std::to_string(target.groundSpeed));
	if (item == "tendency")
		return word(target.verticalSpeed > 200 ? "^" : target.verticalSpeed < -200 ? "|" : "-");
	if (item == "wake")
		return word(!m_Options.wake ? "" : identified && target.wake > ' ' ? std::string(1, target.wake) : "?");
	if (item == "ssr")
		return word(target.squawk);
	if (item == "systemid")
		return word("T:" + target.systemId.substr(0, 6));
	if (item == "asid")
		return word(!m_Options.sid ? "" : identified ? target.sid : "SID");
	if (item == "ssid")
		return word(!m_Options.sid ? "" : identified ? ShortSid(target.sid) : "SID");
	return {};
}

} // namespace ESMiniView
