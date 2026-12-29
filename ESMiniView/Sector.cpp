#include "Sector.hpp"

#include "Paths.hpp"
#include "TextLines.hpp"

#include <algorithm>
#include <cmath>
#include <map>
#include <mutex>

namespace ESMiniView
{
namespace
{

enum class Section
{
	None, Info, Airport, Runway, Vor, Ndb, Fixes, Geo, LowAirway, HighAirway,
	Artcc, ArtccHigh, ArtccLow, Sid, Star, Labels, Regions
};

Section SectionOf(std::string_view header)
{
	static const std::unordered_map<std::string, Section> sections = {
		{ "[info]", Section::Info }, { "[airport]", Section::Airport }, { "[runway]", Section::Runway },
		{ "[vor]", Section::Vor }, { "[ndb]", Section::Ndb }, { "[fixes]", Section::Fixes },
		{ "[geo]", Section::Geo }, { "[low airway]", Section::LowAirway }, { "[high airway]", Section::HighAirway },
		{ "[artcc]", Section::Artcc }, { "[artcc high]", Section::ArtccHigh }, { "[artcc low]", Section::ArtccLow },
		{ "[sid]", Section::Sid }, { "[star]", Section::Star }, { "[labels]", Section::Labels },
		{ "[regions]", Section::Regions }
	};
	const auto found = sections.find(Lower(Trim(std::string(header))));
	return found == sections.end() ? Section::None : found->second;
}

bool IsBlank(char character)
{
	return character == ' ' || character == '\t';
}

struct Token
{
	std::string_view text;
	std::size_t offset;		// where it starts in its line
};

void Tokenise(std::string_view line, std::vector<Token>& tokens)
{
	tokens.clear();
	std::size_t at = 0;
	while (at < line.size())
	{
		while (at < line.size() && IsBlank(line[at]))
			++at;
		const std::size_t begin = at;
		while (at < line.size() && !IsBlank(line[at]))
			++at;
		if (at > begin)
			tokens.push_back({ line.substr(begin, at - begin), begin });
	}
}

std::string_view TrimRight(std::string_view text)
{
	while (!text.empty() && IsBlank(text.back()))
		text.remove_suffix(1);
	return text;
}

std::string_view TrimBoth(std::string_view text)
{
	while (!text.empty() && IsBlank(text.front()))
		text.remove_prefix(1);
	return TrimRight(text);
}

// Files use S999.00.00.000 E999.00.00.000 for "no point here".
bool IsReal(const GeoPoint& point)
{
	return std::fabs(point.lat) <= 90.0 && std::fabs(point.lon) <= 180.0;
}

class SectorParser
{
public:
	explicit SectorParser(SectorData& data) : m_Data(data) {}

	void ParseSct(const std::string& text);
	void ParseEse(const std::string& text);

private:
	bool PointFrom(const Token& lat, const Token& lon, GeoPoint& point, bool& pending);
	bool Navaid(std::string_view name, GeoPoint& point) const;
	bool ColorFrom(std::string_view text, Color& color) const;

	void InfoLine(std::string_view line);
	void PointLine(NameMap<NamedPoint>& target, bool frequency);
	void RunwayLine(std::string_view line);
	void SegmentLine(std::string_view line, NameMap<LineGroup>& target);
	void LabelLine(std::string_view line);
	void RegionLine(std::string_view line);
	void DeferLine(std::string_view line, Section section);

	NameMap<LineGroup>* GroupFor(Section section);

	struct Deferred
	{
		Section section;
		std::string group;
		std::string_view line;
	};

	SectorData& m_Data;
	std::unordered_map<std::string, Color> m_Colors;
	std::vector<Token> m_Tokens;
	std::vector<Deferred> m_Deferred;
	std::string m_Group;
	std::string m_Region;
	Section m_Section = Section::None;
	int m_InfoLine = 0;
	bool m_PolygonOpen = false;
};

bool SectorParser::Navaid(std::string_view name, GeoPoint& point) const
{
	const std::string key(name);
	for (const NameMap<NamedPoint>* map : { &m_Data.vors, &m_Data.ndbs, &m_Data.fixes, &m_Data.airports })
	{
		const auto found = map->All().find(key);
		if (found != map->All().end())
		{
			point = found->second.position;
			return true;
		}
	}
	return false;
}

// A point is a latitude and a longitude, or the name of a navaid written twice.
bool SectorParser::PointFrom(const Token& lat, const Token& lon, GeoPoint& point, bool& pending)
{
	if (ParseCoordinate(lat.text, point.lat) && ParseCoordinate(lon.text, point.lon))
		return true;
	if (lat.text != lon.text)
		return false;
	if (Navaid(lat.text, point))
		return true;
	pending = true;
	return false;
}

bool SectorParser::ColorFrom(std::string_view text, Color& color) const
{
	const auto found = m_Colors.find(Lower(std::string(text)));
	if (found != m_Colors.end())
	{
		color = found->second;
		return true;
	}
	if (text.empty() || !std::all_of(text.begin(), text.end(), [](char c) { return c >= '0' && c <= '9'; }))
		return false;
	color = static_cast<Color>(ToInt(text)) & 0x00FFFFFF;
	return true;
}

void SectorParser::InfoLine(std::string_view line)
{
	// Name, callsign, airport, latitude, longitude, NM per degree of latitude, NM per degree
	// of longitude, magnetic variation, scale.
	switch (m_InfoLine++)
	{
	case 3:
		ParseCoordinate(TrimBoth(line), m_Data.center.lat);
		break;
	case 4:
		ParseCoordinate(TrimBoth(line), m_Data.center.lon);
		break;
	case 5:
		m_Data.nmPerLat = ToDouble(line, 60.0);
		break;
	case 6:
		m_Data.nmPerLon = ToDouble(line, 36.0);
		break;
	default:
		break;
	}
}

void SectorParser::PointLine(NameMap<NamedPoint>& target, bool frequency)
{
	const std::size_t first = frequency ? 2 : 1;
	if (m_Tokens.size() < first + 2)
		return;
	NamedPoint point;
	if (!ParseCoordinate(m_Tokens[first].text, point.position.lat)
		|| !ParseCoordinate(m_Tokens[first + 1].text, point.position.lon)
		|| !IsReal(point.position))
		return;
	if (frequency)
		point.frequency = std::string(m_Tokens[1].text);
	target[std::string(m_Tokens[0].text)] = point;
}

void SectorParser::RunwayLine(std::string_view line)
{
	// 07 25 066 246 lat lon lat lon EGAA Belfast Aldergrove
	if (m_Tokens.size() < 9)
		return;
	Runway runway;
	for (int end = 0; end < 2; ++end)
	{
		runway.ident[end] = std::string(m_Tokens[end].text);
		if (!ParseCoordinate(m_Tokens[4 + end * 2].text, runway.threshold[end].lat)
			|| !ParseCoordinate(m_Tokens[5 + end * 2].text, runway.threshold[end].lon)
			|| !IsReal(runway.threshold[end]))
			return;
	}
	const std::string airport(TrimRight(line.substr(m_Tokens[8].offset)));
	m_Data.runways[airport + " " + runway.ident[0] + "-" + runway.ident[1]] = runway;
	const std::string ident(m_Tokens[8].text);
	m_Data.airportNames[ident] = std::string(TrimBoth(std::string_view(airport).substr(ident.size())));
}

NameMap<LineGroup>* SectorParser::GroupFor(Section section)
{
	switch (section)
	{
	case Section::Geo: return &m_Data.geo;
	case Section::Sid: return &m_Data.sids;
	case Section::Star: return &m_Data.stars;
	case Section::Artcc: return &m_Data.artcc;
	case Section::ArtccHigh: return &m_Data.artccHigh;
	case Section::ArtccLow: return &m_Data.artccLow;
	case Section::LowAirway: return &m_Data.lowAirways;
	case Section::HighAirway: return &m_Data.highAirways;
	default: return NULL;
	}
}

// Columns are not reliable, so the two points are found from the end of the line, before
// an optional colour. Anything in front of them names a new group; nothing in front of them
// carries the last one on.
void SectorParser::SegmentLine(std::string_view line, NameMap<LineGroup>& target)
{
	const std::size_t count = m_Tokens.size();
	for (std::size_t trailing = 0; trailing < 2; ++trailing)
	{
		if (count < 4 + trailing)
			break;
		const std::size_t first = count - 4 - trailing;

		Segment segment;
		if (trailing == 1 && !ColorFrom(m_Tokens.back().text, segment.color))
			break;

		bool pending = false;
		const bool from = PointFrom(m_Tokens[first], m_Tokens[first + 1], segment.from, pending);
		const bool to = PointFrom(m_Tokens[first + 2], m_Tokens[first + 3], segment.to, pending);
		if (!from || !to)
		{
			// The navaid sections may come later in the file. Keep the line for a second pass.
			if (pending && m_Section != Section::None && (trailing == 1 || !ColorFrom(m_Tokens.back().text, segment.color)))
			{
				if (first > 0)
					m_Group = std::string(TrimBoth(line.substr(0, m_Tokens[first].offset)));
				DeferLine(line, m_Section);
				return;
			}
			continue;
		}

		if (first > 0)
			m_Group = std::string(TrimBoth(line.substr(0, m_Tokens[first].offset)));
		LineGroup& group = target[m_Group];
		if (IsReal(segment.from) && IsReal(segment.to))
			group.push_back(segment);
		return;
	}
}

void SectorParser::DeferLine(std::string_view line, Section section)
{
	m_Deferred.push_back({ section, m_Group, line });
}

void SectorParser::LabelLine(std::string_view line)
{
	// "A1" N054.39.47.986 W006.11.50.773 smrStandHold
	const std::size_t open = line.find('"');
	const std::size_t close = line.rfind('"');
	if (open == std::string_view::npos || close == open)
		return;
	Tokenise(line.substr(close + 1), m_Tokens);
	if (m_Tokens.size() < 2)
		return;
	Label label;
	if (!ParseCoordinate(m_Tokens[0].text, label.position.lat)
		|| !ParseCoordinate(m_Tokens[1].text, label.position.lon)
		|| !IsReal(label.position))
		return;
	if (m_Tokens.size() > 2)
		ColorFrom(m_Tokens[2].text, label.color);
	m_Data.labels[std::string(line.substr(open + 1, close - open - 1))].push_back(label);
}

void SectorParser::RegionLine(std::string_view line)
{
	if (m_Tokens[0].text == "REGIONNAME")
	{
		m_Region = m_Tokens.size() > 1 ? std::string(TrimRight(line.substr(m_Tokens[1].offset))) : std::string();
		m_PolygonOpen = false;
		return;
	}

	GeoPoint point;
	bool pending = false;
	if (m_Tokens.size() >= 3 && PointFrom(m_Tokens[1], m_Tokens[2], point, pending))
	{
		// A colour in front of the point starts a polygon.
		Polygon polygon;
		ColorFrom(m_Tokens[0].text, polygon.color);
		m_Data.regions[m_Region].push_back(m_Data.polygons.size());
		m_Data.polygons.push_back(polygon);
		m_PolygonOpen = true;
	}
	else if (m_Tokens.size() < 2 || !PointFrom(m_Tokens[0], m_Tokens[1], point, pending))
		return;

	if (m_PolygonOpen && IsReal(point))
		m_Data.polygons.back().points.push_back(point);
}

void SectorParser::ParseSct(const std::string& text)
{
	LineReader lines(text);
	std::string_view line;
	while (lines.Next(line))
	{
		if (m_Section != Section::Labels || line.find('"') == std::string_view::npos)
			line = line.substr(0, line.find(';'));
		line = TrimRight(line);
		if (line.empty())
			continue;

		if (line[0] == '[')
		{
			m_Section = SectionOf(line);
			m_Group.clear();
			m_InfoLine = 0;
			continue;
		}
		if (line[0] == '#')
		{
			Tokenise(line, m_Tokens);
			if (m_Tokens.size() >= 3 && Lower(std::string(m_Tokens[0].text)) == "#define")
				m_Colors[Lower(std::string(m_Tokens[1].text))] = static_cast<Color>(ToInt(m_Tokens[2].text)) & 0x00FFFFFF;
			continue;
		}
		if (m_Section == Section::Info)
		{
			InfoLine(line);
			continue;
		}
		if (m_Section == Section::None)
			continue;

		Tokenise(line, m_Tokens);
		if (m_Tokens.empty())
			continue;
		switch (m_Section)
		{
		case Section::Airport: PointLine(m_Data.airports, true); break;
		case Section::Vor: PointLine(m_Data.vors, true); break;
		case Section::Ndb: PointLine(m_Data.ndbs, true); break;
		case Section::Fixes: PointLine(m_Data.fixes, false); break;
		case Section::Runway: RunwayLine(line); break;
		case Section::Labels: LabelLine(line); break;
		case Section::Regions: RegionLine(line); break;
		default: SegmentLine(line, *GroupFor(m_Section)); break;
		}
	}

	m_Section = Section::None;
	for (const Deferred& deferred : m_Deferred)
	{
		m_Group = deferred.group;
		Tokenise(deferred.line, m_Tokens);
		SegmentLine(deferred.line, *GroupFor(deferred.section));
	}
	m_Deferred.clear();
}

void SectorParser::ParseEse(const std::string& text)
{
	bool freeText = false;
	LineReader lines(text);
	std::string_view line;
	while (lines.Next(line))
	{
		if (line.empty() || line[0] == ';')
			continue;
		if (line[0] == '[')
		{
			freeText = Lower(Trim(std::string(line))) == "[freetext]";
			continue;
		}
		if (!freeText)
			continue;

		// latitude:longitude:group:text
		std::string_view lat, lon, rest;
		if (!SplitThree(line, ':', lat, lon, rest))
			continue;
		const std::size_t colon = rest.find(':');
		if (colon == std::string_view::npos)
			continue;
		Label label;
		if (!ParseCoordinate(TrimBoth(lat), label.position.lat)
			|| !ParseCoordinate(TrimBoth(lon), label.position.lon)
			|| !IsReal(label.position))
			continue;
		const std::string key = std::string(rest.substr(0, colon)) + "\\" + std::string(rest.substr(colon + 1));
		m_Data.freeText[key].push_back(label);
	}
}

} // namespace

bool ParseCoordinate(std::string_view text, double& degrees)
{
	if (text.size() < 2)
		return false;
	double sign = 0.0;
	switch (text[0])
	{
	case 'N': case 'n': case 'E': case 'e': sign = 1.0; break;
	case 'S': case 's': case 'W': case 'w': sign = -1.0; break;
	default: return false;
	}

	// Degrees, minutes, seconds, and a decimal part of the seconds of any width. Some files
	// have a stray non ASCII dot, so any non digit separates.
	double part[4] = { 0.0, 0.0, 0.0, 0.0 };
	double decimals = 1.0;
	int index = 0;
	bool digit = false;
	for (std::size_t i = 1; i < text.size(); ++i)
	{
		const char character = text[i];
		if (character >= '0' && character <= '9')
		{
			part[index] = part[index] * 10.0 + (character - '0');
			if (index == 3)
				decimals *= 10.0;
			digit = true;
		}
		else if (character == '.' || (character & 0x80) != 0)
		{
			if (digit && ++index > 3)
				return false;
			digit = false;
		}
		else
			return false;
	}
	if (index == 0)
		return false;
	degrees = sign * (part[0] + part[1] / 60.0 + (part[2] + part[3] / decimals) / 3600.0);
	return true;
}

std::shared_ptr<const SectorData> LoadSector(const std::string& path)
{
	std::string text;
	if (!ReadWholeFile(path, text) || text.empty())
		return nullptr;

	std::shared_ptr<SectorData> data = std::make_shared<SectorData>();
	data->path = path;
	SectorParser parser(*data);
	parser.ParseSct(text);

	const std::size_t dot = path.find_last_of('.');
	std::string ese;
	if (dot != std::string::npos && ReadWholeFile(path.substr(0, dot) + ".ese", ese))
		parser.ParseEse(ese);

	data->airports.BuildIndex();
	data->vors.BuildIndex();
	data->ndbs.BuildIndex();
	data->fixes.BuildIndex();
	data->runways.BuildIndex();
	data->geo.BuildIndex();
	data->sids.BuildIndex();
	data->stars.BuildIndex();
	data->artcc.BuildIndex();
	data->artccHigh.BuildIndex();
	data->artccLow.BuildIndex();
	data->lowAirways.BuildIndex();
	data->highAirways.BuildIndex();
	data->regions.BuildIndex();
	return data;
}

std::shared_ptr<const SectorData> SharedSector(const std::string& path)
{
	struct Entry
	{
		unsigned long long stamp = 0;
		std::weak_ptr<const SectorData> data;
	};
	static std::mutex mutex;
	static std::map<std::string, Entry> cache;

	// Held while parsing on purpose: a second window that wants the same file should wait
	// for the first copy, not build its own.
	const std::lock_guard<std::mutex> lock(mutex);
	const unsigned long long stamp = FileStamp(path);
	Entry& entry = cache[Lower(FullPath(path))];
	std::shared_ptr<const SectorData> data = entry.data.lock();
	if (data == nullptr || entry.stamp != stamp)
	{
		data = LoadSector(path);
		entry.data = data;
		entry.stamp = stamp;
	}
	return data;
}

} // namespace ESMiniView
