#include "Scene.hpp"

#include "Paths.hpp"

#include <algorithm>
#include <map>
#include <tuple>

namespace ESMiniView
{
namespace
{

const int kShapeAirport = 0;
const int kShapeNdb = 1;
const int kShapeVor = 2;
const int kShapeFix = 3;

// Blank pixels in front of airport and fix names. The other names have none.
const int kAirportLead = 3;
const int kFixLead = 2;

class SceneBuilder
{
public:
	explicit SceneBuilder(Scene& scene) : m_Scene(scene), m_Sector(*scene.sector), m_Symbology(scene.symbology) {}

	void Build();

private:
	typedef std::tuple<Color, int, int> PenKey;

	std::vector<SceneLine>& Batch(Color color, const Style& style);
	void AddLines(const NameMap<LineGroup>& groups, const std::string& name, const Style& style);
	void AddPoint(const NameMap<NamedPoint>& points, const AsrItem& item, const std::string& type, int shape, int lead = 0);
	void AddAirwayNames(const NameMap<LineGroup>& groups, const std::string& name, const Style& style);
	void AddRunway(const AsrItem& item);
	void AddCenterline(const Runway& runway, int end, const std::string& part);
	void AddFreeText(const std::string& name);
	void AddRegions(const std::string& name, std::vector<std::size_t>& chosen);
	void AddText(const GeoPoint& at, const std::string& text, const Style& style, Color color, int lead = 0);

	Scene& m_Scene;
	const SectorData& m_Sector;
	const Symbology& m_Symbology;
	std::map<PenKey, std::size_t> m_Batches;
};

std::vector<SceneLine>& SceneBuilder::Batch(Color color, const Style& style)
{
	const PenKey key(color, style.lineStyle, style.lineWidth);
	const auto found = m_Batches.find(key);
	if (found != m_Batches.end())
		return m_Scene.lines[found->second].lines;
	m_Batches[key] = m_Scene.lines.size();
	m_Scene.lines.push_back({ color, style.lineStyle, style.lineWidth, {} });
	return m_Scene.lines.back().lines;
}

void SceneBuilder::AddLines(const NameMap<LineGroup>& groups, const std::string& name, const Style& style)
{
	const LineGroup* group = groups.Find(name);
	if (group == NULL)
	{
		++m_Scene.missing;
		return;
	}
	for (const Segment& segment : *group)
	{
		const Color color = segment.color == kNoColor ? style.color : segment.color;
		Batch(color, style).push_back({ m_Scene.ToWorld(segment.from), m_Scene.ToWorld(segment.to) });
	}
}

void SceneBuilder::AddText(const GeoPoint& at, const std::string& text, const Style& style, Color color, int lead)
{
	m_Scene.texts.push_back({ m_Scene.ToWorld(at), text, color, style.size, style.align, lead });
}

void SceneBuilder::AddPoint(const NameMap<NamedPoint>& points, const AsrItem& item, const std::string& type, int shape, int lead)
{
	const NamedPoint* point = points.Find(item.name);
	if (point == NULL)
	{
		++m_Scene.missing;
		return;
	}
	const Style& style = m_Symbology.Get(type + ":" + item.attribute);
	if (item.attribute == "symbol")
		m_Scene.symbols.push_back({ m_Scene.ToWorld(point->position), shape, style.color });
	else if (item.attribute == "name")
		AddText(point->position, item.name, style, style.color, lead);
	else if (item.attribute == "frequency")
		AddText(point->position, point->frequency, style, style.color, lead);
}

void SceneBuilder::AddAirwayNames(const NameMap<LineGroup>& groups, const std::string& name, const Style& style)
{
	const LineGroup* group = groups.Find(name);
	if (group == NULL)
	{
		++m_Scene.missing;
		return;
	}
	for (const Segment& segment : *group)
	{
		const GeoPoint middle = { (segment.from.lat + segment.to.lat) / 2.0, (segment.from.lon + segment.to.lon) / 2.0 };
		AddText(middle, name, style, style.color);
	}
}

// part is what follows "extended centerline 1": "", "left ticks", "right base", ...
void SceneBuilder::AddCenterline(const Runway& runway, int end, const std::string& part)
{
	const Style& style = m_Symbology.Get("Runways:extended centerline");
	const CenterlineSetup& setup = m_Symbology.centerline;
	const GeoPoint& origin = runway.threshold[end];
	const GeoPoint& far = runway.threshold[1 - end];
	const WorldPoint threshold = m_Scene.ToWorld(origin);
	const double east = (origin.lon - far.lon) * 60.0 * std::cos(origin.lat * 3.14159265358979323846 / 180.0);
	const double north = (origin.lat - far.lat) * 60.0;
	const double length = std::hypot(east, north);
	if (length <= 0.0)
		return;

	// Out along the approach, and to the left of an aircraft flying it.
	const WorldPoint out = { east / length, north / length };
	const WorldPoint left = { out.y, -out.x };
	const auto at = [&](double distance, double side)
	{
		const WorldPoint offset = m_Scene.Displacement(origin, out.x * distance + left.x * side, out.y * distance + left.y * side);
		return WorldPoint{ threshold.x + offset.x, threshold.y + offset.y };
	};

	std::vector<SceneLine>& lines = Batch(style.color, style);
	const double last = setup.start + setup.length;
	if (part.empty())
	{
		lines.push_back({ at(setup.start, 0.0), at(last, 0.0) });
		return;
	}

	const double side = part.compare(0, 4, "left") == 0 ? 1.0 : -1.0;
	const double tolerance = 1e-6;
	if (part.find("ticks") != std::string::npos)
	{
		if (setup.tickInterval > 0.0)
			for (double distance = setup.tickStart; distance <= last + tolerance; distance += setup.tickInterval)
				lines.push_back({ at(distance, 0.0), at(distance, side * setup.tickLength) });
		if (setup.markerInterval > 0.0)
			for (double distance = setup.markerInterval; distance <= last + tolerance; distance += setup.markerInterval)
				if (distance >= setup.tickStart - tolerance)
					lines.push_back({ at(distance, 0.0), at(distance, side * setup.markerLength) });
	}
	else if (setup.vectorLength > 0.0)
	{
		// The intercept leg meets the centreline at the vector distance, and the base leg
		// carries on from its outer end.
		const double angle = setup.vectorAngle * 3.14159265358979323846 / 180.0;
		const double turnOut = setup.vectorStart + setup.vectorLength * std::cos(angle);
		const double turnSide = side * setup.vectorLength * std::sin(angle);
		if (part.find("vectoring") != std::string::npos)
			lines.push_back({ at(setup.vectorStart, 0.0), at(turnOut, turnSide) });
		else if (part.find("base") != std::string::npos)
			lines.push_back({ at(turnOut, turnSide), at(turnOut, turnSide + side * setup.vectorBase) });
	}
}

void SceneBuilder::AddRunway(const AsrItem& item)
{
	const Runway* runway = m_Sector.runways.Find(item.name);
	if (runway == NULL)
	{
		++m_Scene.missing;
		return;
	}

	const std::string extended = "extended centerline ";
	if (item.attribute == "centerline")
	{
		const Style& style = m_Symbology.Get("Runways:centerline");
		Batch(style.color, style).push_back({ m_Scene.ToWorld(runway->threshold[0]), m_Scene.ToWorld(runway->threshold[1]) });
	}
	else if (item.attribute == "name")
	{
		const Style& style = m_Symbology.Get("Runways:name");
		for (int end = 0; end < 2; ++end)
			AddText(runway->threshold[end], runway->ident[end], style, style.color);
	}
	else if (item.attribute.compare(0, extended.size(), extended) == 0 && item.attribute.size() > extended.size())
	{
		const int end = item.attribute[extended.size()] == '2' ? 1 : 0;
		AddCenterline(*runway, end, Trim(item.attribute.substr(extended.size() + 1)));
	}
}

void SceneBuilder::AddFreeText(const std::string& name)
{
	const Style& style = m_Symbology.Get("Other:freetext");
	const std::size_t slash = name.find('\\');
	if (slash == std::string::npos)
		return;

	// Labels from the .sct are filed under a made up group called SCT2.
	const std::string text = name.substr(slash + 1);
	const bool fromSct = name.compare(0, slash, "SCT2") == 0;
	const auto& source = fromSct ? m_Sector.labels : m_Sector.freeText;
	const auto found = source.find(fromSct ? text : name);
	if (found == source.end())
	{
		++m_Scene.missing;
		return;
	}
	for (const Label& label : found->second)
		AddText(label.position, text, style, label.color == kNoColor ? style.color : label.color);
}

void SceneBuilder::AddRegions(const std::string& name, std::vector<std::size_t>& chosen)
{
	const std::vector<std::size_t>* polygons = m_Sector.regions.Find(name);
	if (polygons == NULL)
		++m_Scene.missing;
	else
		chosen.insert(chosen.end(), polygons->begin(), polygons->end());
}

void SceneBuilder::Build()
{
	std::vector<std::size_t> chosen;
	for (const AsrItem& item : m_Scene.asr.items)
	{
		if (item.type == "Regions")
			AddRegions(item.name, chosen);
		else if (item.type == "Geo")
			AddLines(m_Sector.geo, item.name, m_Symbology.Get("Geo:line"));
		else if (item.type == "ARTCC boundary")
			AddLines(m_Sector.artcc, item.name, m_Symbology.Get("ARTCC boundary:line"));
		else if (item.type == "ARTCC high boundary")
			AddLines(m_Sector.artccHigh, item.name, m_Symbology.Get("ARTCC high boundary:line"));
		else if (item.type == "ARTCC low boundary")
			AddLines(m_Sector.artccLow, item.name, m_Symbology.Get("ARTCC low boundary:line"));
		else if (item.type == "Sids")
			AddLines(m_Sector.sids, item.name, m_Symbology.Get("Sids:line"));
		else if (item.type == "Stars")
			AddLines(m_Sector.stars, item.name, m_Symbology.Get("Stars:line"));
		else if (item.type == "Low airways" || item.type == "High airways")
		{
			const NameMap<LineGroup>& airways = item.type[0] == 'L' ? m_Sector.lowAirways : m_Sector.highAirways;
			const Style& style = m_Symbology.Get(item.type + ":" + item.attribute);
			if (item.attribute == "name")
				AddAirwayNames(airways, item.name, style);
			else
				AddLines(airways, item.name, style);
		}
		else if (item.type == "Runways")
			AddRunway(item);
		else if (item.type == "Airports")
			AddPoint(m_Sector.airports, item, item.type, kShapeAirport, kAirportLead);
		else if (item.type == "VORs")
			AddPoint(m_Sector.vors, item, item.type, kShapeVor);
		else if (item.type == "NDBs")
			AddPoint(m_Sector.ndbs, item, item.type, kShapeNdb);
		else if (item.type == "Fixes")
			AddPoint(m_Sector.fixes, item, item.type, kShapeFix, kFixLead);
		else if (item.type == "Free Text")
			AddFreeText(item.name);
	}

	// Regions paint in the order of the sector file, whatever the order of the view.
	std::sort(chosen.begin(), chosen.end());
	chosen.erase(std::unique(chosen.begin(), chosen.end()), chosen.end());
	for (const std::size_t index : chosen)
	{
		const Polygon& source = m_Sector.polygons[index];
		if (source.points.size() < 3)
			continue;
		ScenePolygon polygon;
		polygon.color = source.color;
		polygon.points.reserve(source.points.size());
		for (const GeoPoint& point : source.points)
			polygon.points.push_back(m_Scene.ToWorld(point));
		polygon.low = polygon.high = polygon.points.front();
		for (const WorldPoint& point : polygon.points)
		{
			polygon.low.x = std::min(polygon.low.x, point.x);
			polygon.low.y = std::min(polygon.low.y, point.y);
			polygon.high.x = std::max(polygon.high.x, point.x);
			polygon.high.y = std::max(polygon.high.y, point.y);
		}
		m_Scene.polygons.push_back(std::move(polygon));
	}
}

std::string FindSector(const Profile& profile, const AsrFile& asr, std::string& note)
{
	// A view may name its own sector file. Views saved in an earlier cycle name one that is
	// gone, so fall back to the profile's, and then to the current cycle of the same name.
	std::vector<std::string> wanted;
	if (!asr.sectorFile.empty())
		wanted.push_back(ResolveReference(DirectoryOf(profile.path), asr.sectorFile));
	if (!profile.sector.empty())
		wanted.push_back(profile.sector);

	for (const std::string& path : wanted)
		if (FileExists(path))
			return path;
	for (const std::string& path : wanted)
	{
		const std::string newest = NewestSectorLike(path);
		if (!newest.empty())
		{
			note = FileName(path) + " is missing, using " + FileName(newest);
			return newest;
		}
	}
	return std::string();
}

} // namespace

std::shared_ptr<const Scene> BuildScene(const std::string& profilePath, const std::string& asrPath, std::string& failure)
{
	failure.clear();
	Profile profile;
	if (!LoadProfile(profilePath, profile))
	{
		failure = "Could not read " + FileName(profilePath);
		return nullptr;
	}

	const std::shared_ptr<Scene> scene = std::make_shared<Scene>();
	scene->name = StemOf(asrPath);
	if (!LoadAsr(asrPath, scene->asr))
	{
		failure = "Could not read " + FileName(asrPath);
		return nullptr;
	}

	const std::string sector = FindSector(profile, scene->asr, scene->note);
	if (sector.empty())
	{
		failure = profile.sector.empty() ? "The profile names no sector file" : "Sector file not found: " + FileName(profile.sector);
		return nullptr;
	}
	scene->sector = SharedSector(sector);
	if (scene->sector == nullptr)
	{
		failure = "Could not read " + FileName(sector);
		return nullptr;
	}

	if (!scene->symbology.Load(profile.symbology))
		scene->note += std::string(scene->note.empty() ? "" : ". ") + "Symbology settings not found, using plain colours";
	scene->symbology.LoadGeneral(profile.general);
	scene->tags.Load(profile.tags);
	const bool groundRadar = scene->asr.displayType.compare(0, 3, "SMR") == 0;
	if (!profile.ground.empty() && !scene->ground.Load(profile.ground) && groundRadar)
		scene->note += std::string(scene->note.empty() ? "" : ". ") + "vSMR's settings could not be read, so there are no ground labels";
	scene->groundOptions = GroundOptions::Of(scene->asr);

	// EuroScope lets a plugin draw only on the display types that the profile lists for it.
	const std::vector<std::string>& displays = profile.topSkyDisplays;
	if (std::find(displays.begin(), displays.end(), scene->asr.displayType) != displays.end())
	{
		scene->topSky = SharedTopSky(profile.topSky, scene->sector);
		if (scene->topSky != nullptr)
			scene->topSkyFilters = scene->topSky->FiltersOf(scene->asr.topSky);
		else
			scene->note += std::string(scene->note.empty() ? "" : ". ") + "TopSky's files could not be read, so its maps are not there";
	}

	if (scene->asr.hasArea)
	{
		scene->southWest = scene->ToWorld({ scene->asr.south, scene->asr.west });
		scene->northEast = scene->ToWorld({ scene->asr.north, scene->asr.east });
	}
	else
	{
		scene->southWest = scene->ToWorld({ scene->sector->center.lat - 1.0, scene->sector->center.lon - 1.0 });
		scene->northEast = scene->ToWorld({ scene->sector->center.lat + 1.0, scene->sector->center.lon + 1.0 });
	}

	SceneBuilder(*scene).Build();
	return scene;
}

} // namespace ESMiniView
