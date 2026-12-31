#include "TopSky.hpp"

#include "Paths.hpp"
#include "TextLines.hpp"

#include <algorithm>
#include <cmath>
#include <mutex>

namespace ESMiniView
{
namespace
{

const int kFontSize = 11;			// TopSky's own default
const int kMinutesPerDay = 24 * 60;

Color Rgb(int red, int green, int blue)
{
	return static_cast<Color>((red & 0xFF) | (green & 0xFF) << 8 | (blue & 0xFF) << 16);
}

// The colours a map may name without defining them, as TopSky has them when the settings do
// not say. It has two sets, chosen by Setup_COOPANS.
struct DefaultColor
{
	const char* name;
	Color normal;
	Color coopans;
};

const DefaultColor kDefaultColors[] = {
	{ "active_map", Rgb(70, 90, 135), Rgb(198, 174, 58) },
	{ "active_map_type_1", Rgb(1, 1, 1), Rgb(87, 87, 164) },
	{ "active_map_type_2", Rgb(90, 90, 90), Rgb(80, 162, 74) },
	{ "active_map_type_3", Rgb(220, 205, 121), Rgb(179, 180, 180) },
	{ "active_map_type_4", Rgb(121, 66, 133), Rgb(200, 53, 18) },
	{ "active_map_type_5", Rgb(51, 102, 152), Rgb(198, 174, 58) },
	{ "active_map_type_6", Rgb(114, 69, 58), Rgb(114, 69, 58) },
	{ "active_map_type_7", Rgb(138, 20, 12), Rgb(138, 20, 12) },
	{ "active_map_type_8", Rgb(195, 186, 69), Rgb(195, 186, 69) },
	{ "active_map_type_9", Rgb(220, 125, 25), Rgb(220, 125, 25) },
	{ "active_map_type_10", Rgb(255, 255, 255), Rgb(255, 255, 255) },
	{ "active_map_type_11", Rgb(51, 134, 49), Rgb(51, 134, 49) },
	{ "active_map_type_12", Rgb(41, 102, 255), Rgb(41, 102, 255) },
	{ "active_map_type_13", Rgb(100, 160, 100), Rgb(100, 160, 100) },
	{ "active_map_type_14", Rgb(141, 184, 236), Rgb(141, 184, 236) },
	{ "active_map_type_15", Rgb(227, 213, 29), Rgb(227, 213, 29) },
	{ "active_map_type_16", Rgb(60, 60, 60), Rgb(60, 60, 60) },
	{ "active_map_type_17", Rgb(155, 155, 155), Rgb(155, 155, 155) },
	{ "active_map_type_18", Rgb(183, 26, 19), Rgb(183, 26, 19) },
	{ "active_map_type_19", Rgb(120, 91, 65), Rgb(120, 91, 65) },
	{ "active_map_type_20", Rgb(138, 69, 58), Rgb(138, 69, 58) },
	{ "active_rd_infill_map", Rgb(165, 160, 160), Rgb(90, 90, 90) },
	{ "active_rd_map", Rgb(124, 20, 13), Rgb(150, 41, 43) },
	{ "active_sector", Rgb(153, 154, 149), Rgb(52, 58, 62) },
	{ "active_text_map", Rgb(210, 211, 211), Rgb(190, 190, 190) },
	{ "map_1", Rgb(121, 66, 133), Rgb(80, 95, 95) },
	{ "map_2", Rgb(115, 115, 112), Rgb(44, 44, 44) },
	{ "map_3", Rgb(213, 241, 155), Rgb(100, 108, 111) },
	{ "map_4", Rgb(164, 164, 157), Rgb(52, 58, 62) },
	{ "map_border", Rgb(117, 117, 117), Rgb(134, 134, 135) },
	{ "map_hotspot", Rgb(72, 72, 70), Rgb(87, 139, 200) },
	{ "map_info", Rgb(217, 217, 216), Rgb(150, 150, 150) },
	{ "map_land", Rgb(133, 133, 138), Rgb(140, 140, 0) },
	{ "map_symbol", Rgb(55, 55, 55), Rgb(110, 130, 140) },
	{ "preactive_map", Rgb(116, 115, 112), Rgb(154, 138, 128) },
	{ "preactive_text_map", Rgb(210, 211, 212), Rgb(149, 208, 146) },
	{ "predisplay_map", Rgb(190, 190, 190), Rgb(175, 130, 130) },
	{ "rwy_app_line_inuse", Rgb(220, 220, 220), Rgb(82, 190, 115) },
	{ "rwy_app_line_not_inuse", Rgb(220, 205, 121), Rgb(135, 135, 70) },
};

// By TrackColor.
const char* const kTrackColors[] = { "Unconcerned", "Concerned", "Coordination", "Assumed", "Redundant" };

const int kCoasting = 30;	// seconds without an update until an aircraft is marked for it
const std::size_t kLongestPiece = 400;
const int kHatched = 25;		// percent

std::string Text(std::string_view text)
{
	return Trim(std::string(text));
}

// "A,B" or "A;B". An asterisk stands for anything, which is the same as asking nothing.
std::vector<std::string> List(std::string_view text)
{
	std::string whole(text);
	std::replace(whole.begin(), whole.end(), ';', ',');
	std::vector<std::string_view> fields;
	Split(whole, ',', fields);
	std::vector<std::string> list;
	for (const std::string_view field : fields)
	{
		const std::string entry = Text(field);
		if (!entry.empty() && entry != "*")
			list.push_back(entry);
	}
	return list;
}

// Whether any of an entry's alternatives, "A|B", is there.
bool Matches(const std::string& entry, const std::vector<std::string>& present)
{
	std::vector<std::string_view> names;
	Split(entry, '|', names);
	return std::any_of(names.begin(), names.end(),
		[&](std::string_view name) { return std::find(present.begin(), present.end(), name) != present.end(); });
}

bool MatchesAll(const std::vector<std::string>& entries, const std::vector<std::string>& present)
{
	return std::all_of(entries.begin(), entries.end(), [&](const std::string& entry) { return Matches(entry, present); });
}

bool MatchesAny(const std::vector<std::string>& entries, const std::vector<std::string>& present)
{
	return std::any_of(entries.begin(), entries.end(), [&](const std::string& entry) { return Matches(entry, present); });
}

bool IsNumber(std::string_view text)
{
	return !text.empty() && std::all_of(text.begin(), text.end(), [](char character) { return character >= '0' && character <= '9'; });
}

// "0930" to minutes after midnight.
int Minutes(std::string_view text)
{
	const int time = ToInt(text);
	return time / 100 * 60 + time % 100;
}

std::tm Utc(std::time_t time)
{
	std::tm parts = {};
	gmtime_s(&parts, &time);
	return parts;
}

// Dates are compared as numbers: 1231 of any year, or 20261231.
int DateOf(const std::tm& day, bool everyYear)
{
	const int date = (day.tm_mon + 1) * 100 + day.tm_mday;
	return everyYear ? date : (day.tm_year + 1900) * 10000 + date;
}

bool HoldsNow(const MapCondition& schedule, std::time_t now)
{
	const std::tm today = Utc(now);
	const int time = today.tm_hour * 60 + today.tm_min;
	const bool everyYear = schedule.firstDate < 10000;
	const auto between = [](long long value, long long first, long long last)
	{
		return first <= last ? value >= first && value <= last : value >= first || value <= last;	// over new year
	};

	if (schedule.weekdays == "0")
	{
		const long long moment = DateOf(today, everyYear) * 10000LL + time;
		return between(moment, schedule.firstDate * 10000LL + schedule.start, schedule.lastDate * 10000LL + schedule.end - 1);
	}

	// The dates and weekdays are about the day on which the window starts.
	const auto starts = [&](const std::tm& day)
	{
		const char weekday = static_cast<char>('0' + (day.tm_wday == 0 ? 7 : day.tm_wday));
		return between(DateOf(day, everyYear), schedule.firstDate, schedule.lastDate)
			&& schedule.weekdays.find(weekday) != std::string::npos;
	};
	if (schedule.start < schedule.end)
		return time >= schedule.start && time < schedule.end && starts(today);
	return (time >= schedule.start && starts(today))
		|| (time < schedule.end && starts(Utc(now - static_cast<std::time_t>(kMinutesPerDay) * 60)));
}

// ACTIVE and AND_ACTIVE lines. fields[0] is the keyword.
MapCondition ParseCondition(const std::vector<std::string_view>& fields)
{
	MapCondition condition;
	condition.also = fields[0] == "AND_ACTIVE";
	const auto field = [&](std::size_t number) { return number < fields.size() ? fields[number] : std::string_view("*"); };
	const std::string_view kind = field(1);

	if (kind == "1")
		condition.kind = MapCondition::Kind::Always;
	else if (kind == "RWY")
	{
		// ARR:list:DEP:list, where each list may be followed by one of runways not in use.
		int into = -1;
		int most = 0;
		for (std::size_t i = 2; i < fields.size(); ++i)
		{
			if (fields[i] == "ARR" || fields[i] == "DEP")
			{
				into = fields[i] == "ARR" ? 0 : 2;
				most = into + 2;
				condition.kind = MapCondition::Kind::Runways;
			}
			else if (into >= 0 && into < most)
				condition.lists[into++] = List(fields[i]);
		}
	}
	else if (kind == "ID")
	{
		condition.kind = MapCondition::Kind::Positions;
		for (int i = 0; i < 4; ++i)
			condition.lists[i] = List(field(2 + i));
	}
	else if (kind == "AREA")
	{
		// Which areas are active is something only TopSky knows. Take none to be.
		condition.kind = List(field(2)).empty() ? MapCondition::Kind::Always : MapCondition::Kind::Never;
	}
	else if (IsNumber(kind) && fields.size() >= 6)
	{
		// Dates are MMDD, or YYMMDD for one year only.
		const auto date = [](std::string_view text) { return ToInt(text) + (text.size() == 6 ? 20000000 : 0); };
		condition.kind = MapCondition::Kind::Schedule;
		condition.firstDate = date(kind);
		condition.lastDate = date(fields[2]);
		condition.weekdays = Text(fields[3]);
		condition.start = Minutes(fields[4]);
		condition.end = Minutes(fields[5]);
		if (condition.end == kMinutesPerDay - 1)
			condition.end = kMinutesPerDay;		// up to and including 23:59
	}
	return condition;
}

// Visual flights are, until they are assumed. Without a flight plan nothing says otherwise.
bool IsUncontrolled(const Target& target)
{
	return !target.correlated || (target.rules == "V" && target.state != TargetState::Assumed && target.state != TargetState::TransferFromMe);
}

// Reads the maps and symbols files. What several maps share comes first in the file, but is
// read in a round of its own so that the order does not matter.
class TopSkyParser
{
public:
	explicit TopSkyParser(TopSkyData& data);

	void ReadSymbols(const std::string& text);
	void ReadDefinitions(const std::string& text);
	void ReadMaps(const std::string& text, const std::string& folder);

private:
	typedef std::vector<std::string_view> Fields;
	struct LineStyle
	{
		int style = 0;
		std::vector<unsigned long> dashes;
	};

	bool Next(LineReader& lines, std::string_view& line);
	bool Point(std::size_t& field, GeoPoint& point) const;
	bool Named(const std::string& name, GeoPoint& point) const;
	std::string_view Field(std::size_t number) const { return number < m_Fields.size() ? m_Fields[number] : std::string_view(); }

	void Start(const std::string& name);
	void Finish(const std::string& folder);
	void MapLine();
	void SetColors();
	void SetStyle();
	void SetFontSize();
	void AddLine(const GeoPoint* points, std::size_t count);
	void AddArea();
	void AddText(MapDrawing drawing, std::size_t field);
	void AddSymbol();
	void AddSectorData();

	int ColorNumber(std::string_view name);
	int FilterNumber(std::string_view list);
	std::size_t ShapeNumber(const std::string& name);
	std::size_t Look(MapLook look);

	TopSkyData& m_Data;
	std::unordered_map<std::string, int> m_Colors;
	std::unordered_map<std::string, std::size_t> m_Shapes;
	std::unordered_map<std::string, LineStyle> m_Styles;
	std::unordered_map<std::string, SymbolShape> m_Symbols;	// defined in the maps file
	Fields m_Fields;

	// The map being read, and what its next drawing looks like.
	bool m_InMap = false;
	TopSkyMap m_Map;
	MapLook m_Default;
	MapLook m_Look;
	std::vector<GeoPoint> m_Points;
	bool m_PointsUsed = false;
};

TopSkyParser::TopSkyParser(TopSkyData& data) : m_Data(data)
{
	static const char* const names[] = { "solid", "dash", "dot", "dashdot", "dashdotdot" };	// GDI's order
	for (int style = 0; style < 5; ++style)
		m_Styles[names[style]].style = style;

	m_Data.font = m_Data.settings.Get("Maps_Font", std::string());
	if (m_Data.font.empty())
		m_Data.font = "EuroScope";
	const int size = ToInt(m_Data.settings.Get("Maps_FontSize", std::string()));
	m_Default.fontSize = size > 0 ? size : kFontSize;
	const std::string style = m_Data.settings.Get("Maps_FontStyle", std::string());
	Split(style, ',', m_Fields);
	m_Default.fontWeight = ToInt(Field(0));
	m_Default.italic = ToInt(Field(1)) != 0;
}

// The next line with something in it, split into fields. A remark may follow after a blank.
bool TopSkyParser::Next(LineReader& lines, std::string_view& line)
{
	while (lines.Next(line))
	{
		for (std::size_t at = line.find("//"); at != std::string_view::npos; at = line.find("//", at + 1))
		{
			if (at == 0 || line[at - 1] == ' ' || line[at - 1] == '\t')
			{
				line = line.substr(0, at);
				break;
			}
		}
		while (!line.empty() && (line.back() == ' ' || line.back() == '\t'))
			line.remove_suffix(1);
		if (line.empty())
			continue;
		Split(line, ':', m_Fields);
		return true;
	}
	return false;
}

// One line of a symbol, which is any that starts with a drawing command.
bool AddStep(std::string_view line, SymbolShape& shape)
{
	if (line.compare(0, 8, "ELLIPSE:") == 0)
	{
		std::vector<std::string_view> fields;
		Split(line, ':', fields);
		if (fields.size() < 4)
			return false;
		SymbolStep circle;
		circle.kind = SymbolStep::Arc;
		circle.values = { ToInt(fields[1]), ToInt(fields[2]), ToInt(fields[3]), 0, 360 };
		shape.push_back(circle);
		return true;
	}

	SymbolStep step;
	if (!ParseStep(line, ':', step))
		return false;
	if (step.kind == SymbolStep::Arc && step.values.size() >= 6)
		step.values.erase(step.values.begin() + 3);	// a second radius
	shape.push_back(step);
	return true;
}

void TopSkyParser::ReadSymbols(const std::string& text)
{
	SymbolShape* shape = nullptr;
	LineReader lines(text);
	std::string_view line;
	while (Next(lines, line))
	{
		if (m_Fields[0] == "SYMBOL")
		{
			shape = &m_Data.symbols[Text(Field(1))];
			shape->clear();
		}
		else if (shape != nullptr)
			AddStep(line, *shape);
	}
}

void TopSkyParser::ReadDefinitions(const std::string& text)
{
	SymbolShape* shape = nullptr;
	LineReader lines(text);
	std::string_view line;
	while (Next(lines, line))
	{
		if (shape != nullptr && AddStep(line, *shape))
			continue;
		shape = nullptr;
		const std::string name = Lower(Text(Field(1)));
		if (m_Fields[0] == "SYMBOLDEF")
		{
			shape = &m_Symbols[name];
			shape->clear();
		}
		else if (m_Fields[0] == "COLORDEF" && m_Fields.size() >= 5)
			m_Data.defined[name] = Rgb(ToInt(m_Fields[2]), ToInt(m_Fields[3]), ToInt(m_Fields[4]));
		else if (m_Fields[0] == "LINESTYLEDEF")
		{
			LineStyle style;
			Split(line.substr(line.rfind(':') + 1), ',', m_Fields);
			for (const std::string_view length : m_Fields)
				if (ToInt(length) > 0)
					style.dashes.push_back(static_cast<unsigned long>(ToInt(length)));
			if (style.dashes.size() > 16)	// more than GDI takes
				style.dashes.clear();
			m_Styles[name] = style;
		}
	}
}

void TopSkyParser::ReadMaps(const std::string& text, const std::string& folder)
{
	LineReader lines(text);
	std::string_view line;
	while (Next(lines, line))
	{
		if (m_Fields[0] == "MAP")
		{
			Finish(folder);
			Start(Text(line.substr(std::min<std::size_t>(4, line.size()))));
		}
		else if (m_InMap)
			MapLine();
	}
	Finish(folder);
}

void TopSkyParser::Start(const std::string& name)
{
	m_InMap = true;
	m_Map = TopSkyMap();
	m_Map.name = name;
	m_Look = m_Default;
	m_Points.clear();
	m_PointsUsed = false;
}

void TopSkyParser::Finish(const std::string& folder)
{
	if (!m_InMap)
		return;
	m_InMap = false;
	if (m_Map.folder.empty())
		m_Map.folder = folder;
	if (!m_Map.name.empty())
		m_Data.maps.push_back(std::move(m_Map));
}

void TopSkyParser::MapLine()
{
	const std::string_view keyword = m_Fields[0];
	if (keyword == "LINE")
	{
		GeoPoint points[2];
		std::size_t field = 1;
		if (Point(field, points[0]) && Point(field, points[1]))
			AddLine(points, 2);
	}
	else if (keyword == "COORD")
	{
		// The points stay for another drawing until there are new ones.
		if (m_PointsUsed)
			m_Points.clear();
		m_PointsUsed = false;
		GeoPoint point;
		std::size_t field = 1;
		if (Point(field, point))
			m_Points.push_back(point);
	}
	else if (keyword == "COORDLINE")
	{
		AddLine(m_Points.data(), m_Points.size());
		m_PointsUsed = true;
	}
	else if (keyword == "COORDPOLY")
	{
		AddArea();
		m_PointsUsed = true;
	}
	else if (keyword == "TEXT")
	{
		MapDrawing text;
		text.kind = MapDrawing::Kind::Text;
		text.points.resize(1);
		std::size_t field = 1;
		if (Point(field, text.points[0]))
			AddText(std::move(text), field);
	}
	else if (keyword == "SYMBOL")
		AddSymbol();
	else if (keyword == "SCTFILEDATA" || keyword == "SCTDATA")
		AddSectorData();
	else if (keyword == "COLOR")
		SetColors();
	else if (keyword == "STYLE")
		SetStyle();
	else if (keyword == "ZOOM")
		m_Look.zoom = std::max(m_Look.zoom, ToDouble(Field(1)));	// it ends the map there, so the most counts
	else if (keyword == "ASRDATA" || keyword == "FILTER_ASR")
		m_Look.filter = FilterNumber(Field(1));
	else if (keyword == "FILTER_ASR_OFF" || keyword == "FILTERS_OFF")
		m_Look.filter = -1;
	else if (keyword == "FOLDER")
		m_Map.folder = Text(Field(1));
	else if (keyword == "LAYER")
		m_Map.layer = ToInt(Field(1));
	else if (keyword == "ACTIVE" || keyword == "AND_ACTIVE")
		m_Map.active.push_back(ParseCondition(m_Fields));
	else if (keyword == "FONTSIZE")
		SetFontSize();
	else if (keyword == "FONTSTYLE")
	{
		const bool reset = m_Fields.size() < 3;
		m_Look.fontWeight = reset ? m_Default.fontWeight : ToInt(Field(1));
		m_Look.italic = reset ? m_Default.italic : ToInt(Field(2)) != 0;
	}
	else if (keyword == "TEXTALIGN")
	{
		m_Look.column = m_Look.row = 1;
		for (const char flag : Field(1))
		{
			if (flag == 'L' || flag == 'R')
				m_Look.column = flag == 'L' ? 0 : 2;
			else if (flag == 'T' || flag == 'B')
				m_Look.row = flag == 'T' ? 0 : 2;
		}
	}
}

// A latitude and a longitude, or the name of a place. Moves on to the field after it.
bool TopSkyParser::Point(std::size_t& field, GeoPoint& point) const
{
	if (ParseCoordinate(Field(field), point.lat) && ParseCoordinate(Field(field + 1), point.lon))
	{
		field += 2;
		return std::fabs(point.lat) <= 90.0 && std::fabs(point.lon) <= 180.0;
	}
	return Named(Text(Field(field++)), point);
}

bool TopSkyParser::Named(const std::string& name, GeoPoint& point) const
{
	if (name.empty() || m_Data.sector == nullptr)
		return false;
	const SectorData& sector = *m_Data.sector;
	const std::size_t slash = name.find('/');
	if (slash != std::string::npos)
	{
		const std::string airport = name.substr(0, slash) + " ";
		const std::string ident = name.substr(slash + 1);
		for (const auto& runway : sector.runways.All())
			for (int end = 0; end < 2; ++end)
				if (runway.first.compare(0, airport.size(), airport) == 0 && runway.second.ident[end] == ident)
				{
					point = runway.second.threshold[end];
					return true;
				}
		return false;
	}
	for (const NameMap<NamedPoint>* const points : { &sector.fixes, &sector.vors, &sector.ndbs, &sector.airports })
	{
		if (const NamedPoint* const found = points->Find(name))
		{
			point = found->position;
			return true;
		}
	}
	return false;
}

// COLOR:Line:Fill:Behind. A name left empty changes nothing, and without a second one the
// first is for filling too.
void TopSkyParser::SetColors()
{
	if (!Field(1).empty())
		m_Look.line = ColorNumber(Field(1));
	if (m_Fields.size() < 3)
		m_Look.fill = m_Look.line;
	else if (!Field(2).empty())
		m_Look.fill = ColorNumber(Field(2));
	if (!Field(3).empty())
		m_Look.back = ColorNumber(Field(3));
}

void TopSkyParser::SetStyle()
{
	const auto found = m_Styles.find(Lower(Text(Field(1))));
	const LineStyle style = found == m_Styles.end() ? LineStyle() : found->second;
	m_Look.style = style.style;
	m_Look.dashes = style.dashes;
	m_Look.width = std::max(1, std::min(100, ToInt(Field(2), 1)));
}

// Sizes are by themselves, or go by the default: "FONTSIZE:*:1.5".
void TopSkyParser::SetFontSize()
{
	const std::string_view how = Field(1);
	const double size = ToDouble(Field(2));
	double pixels = m_Default.fontSize;
	if (how == "=")
		pixels = size;
	else if (how == "+")
		pixels += size;
	else if (how == "-")
		pixels -= size;
	else if (how == "*")
		pixels *= size;
	m_Look.fontSize = static_cast<int>(std::max(1.0, std::min(99.0, pixels)) + 0.5);
}

void TopSkyParser::AddLine(const GeoPoint* points, std::size_t count)
{
	if (count < 2)
		return;
	const std::size_t look = Look(m_Look);
	if (m_Map.drawings.empty() || m_Map.drawings.back().kind != MapDrawing::Kind::Lines || m_Map.drawings.back().look != look)
	{
		m_Map.drawings.emplace_back();
		m_Map.drawings.back().look = look;
	}
	MapDrawing& drawing = m_Map.drawings.back();
	drawing.points.insert(drawing.points.end(), points, points + count);
	drawing.counts.push_back(count);
}

void TopSkyParser::AddArea()
{
	if (m_Points.size() < 3)
		return;
	MapDrawing area;
	area.kind = MapDrawing::Kind::Area;
	area.points = m_Points;
	// One of the hatches, "E1" to "E52", becomes a light fill of its own kind.
	area.percent = Field(1).compare(0, 1, "E") == 0 ? kHatched : std::max(0, std::min(100, ToInt(Field(1), 100)));

	// Some maps name only the colour behind the fill, to blot out what is below them.
	MapLook look = m_Look;
	if (look.fill < 0)
		look.fill = look.line >= 0 ? look.line : look.back >= 0 ? look.back : ColorNumber("Active_Map");
	if (look.line < 0)
	{
		look.line = look.fill;
		look.style = 0;
		look.dashes.clear();
		look.width = 1;
	}
	area.look = Look(look);
	m_Map.drawings.push_back(std::move(area));
}

// The rest of a line, from the given field: the text and how far from the point it is.
void TopSkyParser::AddText(MapDrawing drawing, std::size_t field)
{
	drawing.look = Look(m_Look);
	drawing.text = Text(Field(field));
	drawing.dx = ToInt(Field(field + 1));
	drawing.dy = ToInt(Field(field + 2));
	if (drawing.kind == MapDrawing::Kind::Symbol || !drawing.text.empty())
		m_Map.drawings.push_back(std::move(drawing));
}

void TopSkyParser::AddSymbol()
{
	MapDrawing symbol;
	symbol.kind = MapDrawing::Kind::Symbol;
	symbol.points.resize(1);
	std::size_t field = 2;
	if (!Point(field, symbol.points[0]))
		return;
	symbol.shape = ShapeNumber(Text(m_Fields[1]));
	AddText(std::move(symbol), field);
}

// SCTFILEDATA:GEO\name draws something of the sector file in the colour of the map.
void TopSkyParser::AddSectorData()
{
	const std::string_view what = Field(1);
	const std::size_t slash = what.find('\\');
	if (slash == std::string_view::npos || m_Data.sector == nullptr)
		return;
	const std::string type = Text(what.substr(0, slash));
	const std::string name = Text(what.substr(slash + 1));
	const SectorData& sector = *m_Data.sector;

	if (type == "FREETEXT")
	{
		// Every text of a group. They are kept in no order, so put them in one.
		const std::string group = name + "\\";
		std::map<std::string, const std::vector<Label>*> texts;
		for (const auto& text : sector.freeText)
			if (text.first.compare(0, group.size(), group) == 0)
				texts[text.first] = &text.second;
		for (const auto& entry : texts)
			for (const Label& label : *entry.second)
			{
				MapDrawing text;
				text.kind = MapDrawing::Kind::Text;
				text.look = Look(m_Look);
				text.points.push_back(label.position);
				text.text = entry.first.substr(group.size());
				m_Map.drawings.push_back(std::move(text));
			}
		return;
	}

	const NameMap<LineGroup>* const groups = type == "GEO" ? &sector.geo : type == "SID" ? &sector.sids : type == "STAR" ? &sector.stars
		: type == "ARTCC" ? &sector.artcc : type == "ARTCC HIGH" ? &sector.artccHigh : type == "ARTCC LOW" ? &sector.artccLow
		: type == "LOW AIRWAY" ? &sector.lowAirways : type == "HIGH AIRWAY" ? &sector.highAirways : nullptr;
	const LineGroup* const group = groups == nullptr ? nullptr : groups->Find(name);
	if (group == nullptr)
		return;
	for (const Segment& segment : *group)
	{
		const GeoPoint points[2] = { segment.from, segment.to };
		AddLine(points, 2);
	}
}

int TopSkyParser::ColorNumber(std::string_view name)
{
	const std::string text = Text(name);
	const auto added = m_Colors.emplace(Lower(text), static_cast<int>(m_Data.colors.size()));
	if (added.second)
		m_Data.colors.push_back(text);
	return added.first->second;
}

int TopSkyParser::FilterNumber(std::string_view list)
{
	const std::vector<std::string> filter = List(list);
	if (filter.empty())
		return -1;
	const auto found = std::find(m_Data.filters.begin(), m_Data.filters.end(), filter);
	if (found != m_Data.filters.end())
		return static_cast<int>(found - m_Data.filters.begin());
	m_Data.filters.push_back(filter);
	return static_cast<int>(m_Data.filters.size()) - 1;
}

// A symbol the maps file defines, or one of TopSky's own by its name there.
std::size_t TopSkyParser::ShapeNumber(const std::string& name)
{
	const auto added = m_Shapes.emplace(Lower(name), m_Data.shapes.size());
	if (added.second)
	{
		const auto defined = m_Symbols.find(Lower(name));
		const auto own = m_Data.symbols.find(name);
		m_Data.shapes.push_back(defined != m_Symbols.end() ? defined->second : own != m_Data.symbols.end() ? own->second : SymbolShape());
	}
	return added.first->second;
}

std::size_t TopSkyParser::Look(MapLook look)
{
	if (look.line < 0)
		look.line = ColorNumber("Active_Map");
	// The same few come back all the time, the last one most of all.
	const auto found = std::find(m_Data.looks.rbegin(), m_Data.looks.rend(), look);
	if (found != m_Data.looks.rend())
		return static_cast<std::size_t>(m_Data.looks.rend() - found) - 1;
	m_Data.looks.push_back(std::move(look));
	return m_Data.looks.size() - 1;
}

} // namespace

// ---- conditions ------------------------------------------------------------------------

bool MapLook::operator==(const MapLook& other) const
{
	return line == other.line && fill == other.fill && back == other.back && style == other.style && width == other.width
		&& dashes == other.dashes && zoom == other.zoom && filter == other.filter && fontSize == other.fontSize
		&& fontWeight == other.fontWeight && italic == other.italic && column == other.column && row == other.row;
}

bool MapCondition::Holds(const Session& session, std::time_t now) const
{
	switch (kind)
	{
	case Kind::Always:
		return true;
	case Kind::Schedule:
		return HoldsNow(*this, now);
	case Kind::Runways:
		return MatchesAll(lists[0], session.arrivals) && !MatchesAny(lists[1], session.arrivals)
			&& MatchesAll(lists[2], session.departures) && !MatchesAny(lists[3], session.departures);
	case Kind::Positions:
	{
		const std::vector<std::string> mine(1, session.position);
		return (lists[0].empty() || MatchesAny(lists[0], mine)) && !MatchesAny(lists[1], mine)
			&& MatchesAll(lists[2], session.online) && !MatchesAny(lists[3], session.online);
	}
	default:
		return false;
	}
}

// Each ACTIVE line will do, together with the AND_ACTIVE lines that follow it.
bool TopSkyMap::IsActive(const Session& session, std::time_t now) const
{
	bool holds = false;
	for (const MapCondition& condition : active)
	{
		if (!condition.also && holds)
			return true;
		holds = (!condition.also || holds) && condition.Holds(session, now);
	}
	return holds;
}

std::vector<std::string> TextOf(const MapChoices& choices)
{
	std::vector<std::string> pieces;
	for (const auto& choice : choices)
	{
		const std::string entry = (choice.second ? "+" : "-") + choice.first;
		if (pieces.empty() || pieces.back().size() + entry.size() > kLongestPiece)
			pieces.push_back(entry);
		else
			pieces.back() += ";" + entry;
	}
	return pieces;
}

void AddChoices(const std::string& text, MapChoices& choices)
{
	std::vector<std::string_view> entries;
	Split(text, ';', entries);
	for (const std::string_view entry : entries)
		if (entry.size() > 1 && (entry[0] == '+' || entry[0] == '-'))
			choices[std::string(entry.substr(1))] = entry[0] == '+';
}

TopSkyPicture PictureOf(const TopSkyData& data, const Session& session, std::time_t now, const MapChoices& choices)
{
	TopSkyPicture shown;
	shown.colors = data.Colors(session.callsign);
	for (const char* const name : kTrackColors)
	{
		Color color = kNoColor;
		data.settings.FindColor(name, session.callsign, color);
		shown.tracks.push_back(color);
	}
	for (std::size_t i = 0; i < data.maps.size(); ++i)
	{
		const auto choice = choices.find(data.maps[i].Key());
		if (choice != choices.end() ? choice->second : data.maps[i].IsActive(session, now))
			shown.maps.push_back(i);
	}
	std::stable_sort(shown.maps.begin(), shown.maps.end(),
		[&](std::size_t left, std::size_t right) { return data.maps[left].layer < data.maps[right].layer; });
	return shown;
}

// ---- settings --------------------------------------------------------------------------

bool TopSkySettings::Load(const std::string& path)
{
	std::string text;
	if (!ReadWholeFile(path, text))
		return false;

	std::string login;
	bool known = true;	// whether the section is one for a callsign, or for everybody
	LineReader lines(text);
	std::string_view line;
	while (lines.Next(line))
	{
		if (line.empty() || line.compare(0, 2, "//") == 0)
			continue;
		if (line[0] == '[' || line[0] == '{')
		{
			login = Text(line.substr(1, line.find(line[0] == '[' ? ']' : '}') - 1));
			known = line[0] == '[' && !login.empty();
			continue;
		}
		const std::size_t equals = line.find('=');
		if (equals == std::string_view::npos || !known)
			continue;
		const std::string name = Lower(Text(line.substr(0, equals)));
		if (name.compare(0, 6, "color_") == 0 || name.compare(0, 5, "maps_") == 0 || name == "setup_coopans")
		{
			const std::string_view value = line.substr(equals + 1);
			m_Entries[name].push_back({ login, Text(value.substr(0, value.find("//"))) });
		}
	}
	return true;
}

std::string TopSkySettings::Get(const std::string& name, const std::string& callsign) const
{
	const auto found = m_Entries.find(Lower(name));
	if (found != m_Entries.end())
		for (auto entry = found->second.rbegin(); entry != found->second.rend(); ++entry)
			if (entry->login.empty() || callsign.find(entry->login) != std::string::npos)
				return entry->value;
	return std::string();
}

bool TopSkySettings::FindColor(const std::string& name, const std::string& callsign, Color& color) const
{
	const std::string value = Get("Color_" + name, callsign);
	std::vector<std::string_view> parts;
	Split(value, ',', parts);
	if (parts.size() < 3)
		return false;
	color = Rgb(ToInt(parts[0]), ToInt(parts[1]), ToInt(parts[2]));
	return true;
}

Color TopSkySettings::MapColor(const std::string& name, const std::string& callsign) const
{
	Color color;
	if (FindColor(name, callsign, color))
		return color;

	const std::string wanted = Lower(name);
	const DefaultColor* const end = kDefaultColors + sizeof(kDefaultColors) / sizeof(kDefaultColors[0]);
	const DefaultColor* found = std::find_if(kDefaultColors, end, [&](const DefaultColor& color) { return wanted == color.name; });
	if (found == end)
		found = kDefaultColors;
	return Get("Setup_COOPANS", callsign) == "1" ? found->coopans : found->normal;
}

// ---- the files -------------------------------------------------------------------------

std::vector<Color> TopSkyData::Colors(const std::string& callsign) const
{
	std::vector<Color> values;
	for (const std::string& name : colors)
	{
		const auto found = defined.find(Lower(name));
		values.push_back(found != defined.end() ? found->second : settings.MapColor(name, callsign));
	}
	return values;
}

std::vector<bool> TopSkyData::FiltersOf(const std::map<std::string, std::string>& options) const
{
	const auto list = [&](const char* option)
	{
		const auto found = options.find(option);
		return found == options.end() ? std::vector<std::string>() : List(found->second);
	};
	const std::vector<std::string> show = list("ShowMapData");
	const std::vector<std::string> hide = list("HideMapData");
	std::vector<bool> shown;
	for (const std::vector<std::string>& filter : filters)
		shown.push_back((show.empty() || MatchesAny(filter, show)) && !MatchesAny(filter, hide));
	return shown;
}

TrackColor TrackColorOf(const Target& target)
{
	switch (target.state)
	{
	case TargetState::Assumed:
	case TargetState::TransferFromMe: return TrackColor::Assumed;
	default: break;
	}
	if (IsUncontrolled(target))
		return TrackColor::Unconcerned;
	switch (target.state)
	{
	case TargetState::Notified: return TrackColor::Concerned;
	case TargetState::Coordinated:
	case TargetState::TransferToMe: return TrackColor::Coordination;
	case TargetState::Redundant: return TrackColor::Redundant;
	default: return TrackColor::Unconcerned;
	}
}

// Packs that leave the aircraft to EuroScope have symbols here that only move the pen.
const SymbolShape* TopSkyData::SymbolOf(const Target& target) const
{
	std::string name = !target.secondary ? "PRIMARY" : IsUncontrolled(target) ? "UNCONTROLLED" : target.modeS ? "DAPS" : "NODAPS";
	if (target.age > kCoasting)
		name = "COASTED";
	else if (name != "UNCONTROLLED" && target.ident && target.secondary)
		name += "_SPI";
	else if (name != "UNCONTROLLED" && (target.ram || target.clam))
		name += "_DIV";

	const auto found = symbols.find(name);
	if (found == symbols.end())
		return nullptr;
	const bool draws = std::any_of(found->second.begin(), found->second.end(),
		[](const SymbolStep& step) { return step.kind != SymbolStep::MoveTo; });
	return draws ? &found->second : nullptr;
}

std::shared_ptr<const TopSkyData> LoadTopSky(const std::string& folder, const std::shared_ptr<const SectorData>& sector)
{
	const std::shared_ptr<TopSkyData> data = std::make_shared<TopSkyData>();
	data->sector = sector;
	data->settings.Load(folder + "\\TopSkySettings.txt");
	data->settings.Load(folder + "\\TopSkySettingsLocal.txt");

	std::string symbols, maps, local;
	const bool hasSymbols = ReadWholeFile(folder + "\\TopSkySymbols.txt", symbols);
	const bool hasMaps = ReadWholeFile(folder + "\\TopSkyMaps.txt", maps);
	const bool hasLocal = ReadWholeFile(folder + "\\TopSkyMapsLocal.txt", local);
	if (!hasSymbols && !hasMaps && !hasLocal)
		return nullptr;

	// Maps that name no folder go where TopSky puts them.
	TopSkyParser parser(*data);
	parser.ReadSymbols(symbols);
	parser.ReadDefinitions(maps);
	parser.ReadDefinitions(local);
	parser.ReadMaps(maps, "AUTO");
	parser.ReadMaps(local, "LMAPS");
	return data;
}

std::shared_ptr<const TopSkyData> SharedTopSky(const std::string& folder, const std::shared_ptr<const SectorData>& sector)
{
	struct Entry
	{
		std::vector<unsigned long long> stamps;
		std::weak_ptr<const TopSkyData> data;
	};
	static std::mutex mutex;
	static std::map<std::pair<std::string, const SectorData*>, Entry> cache;

	std::vector<unsigned long long> stamps;
	for (const char* const name : { "TopSkyMaps.txt", "TopSkyMapsLocal.txt", "TopSkySymbols.txt", "TopSkySettings.txt", "TopSkySettingsLocal.txt" })
		stamps.push_back(FileStamp(folder + "\\" + name));

	// Held while reading, for the same reason as with sector files.
	const std::lock_guard<std::mutex> lock(mutex);
	for (auto entry = cache.begin(); entry != cache.end();)
		entry = entry->second.data.expired() ? cache.erase(entry) : std::next(entry);
	Entry& entry = cache[std::make_pair(Lower(FullPath(folder)), sector.get())];
	std::shared_ptr<const TopSkyData> data = entry.data.lock();
	if (data == nullptr || entry.stamps != stamps)
	{
		data = LoadTopSky(folder, sector);
		entry.data = data;
		entry.stamps = stamps;
	}
	return data;
}

} // namespace ESMiniView
