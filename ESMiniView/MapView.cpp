#include "MapView.hpp"

#include "Places.hpp"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <unordered_set>

namespace ESMiniView
{
namespace
{

// From a whole continent in a small window to a few metres per pixel.
const double kSmallestScale = 0.02;
const double kLargestScale = 50000.0;

const std::string kGround = "vSMR ";

} // namespace

MapView::~MapView()
{
	Release();
}

void MapView::Release()
{
	if (m_Bitmap != NULL)
		DeleteObject(m_Bitmap);
	m_Bitmap = NULL;
}

void MapView::SetScene(std::shared_ptr<const Scene> scene, const MapPosition& position)
{
	m_Scene = std::move(scene);
	m_Stale = true;
	ChooseMaps();
	m_Fitted = true;
	if (m_Scene == nullptr)
	{
		Release();
		return;
	}

	m_Turned = position.turned;
	SetRotation(position.turned ? position.rotation : m_Scene->asr.rotation);
	Fit();
	if (!position.fitted && position.scale > 0.0)
	{
		m_Fitted = false;
		m_Projection.center = m_Scene->ToWorld(position.center);
		m_Projection.scale = std::max(kSmallestScale, std::min(kLargestScale, position.scale));
	}
}

// An aircraft that has gone may come back as another flight, so its tag is forgotten.
void MapView::SetTraffic(std::shared_ptr<const Traffic> traffic)
{
	m_Traffic = std::move(traffic);
	if (m_Tags.moved.empty() || m_Traffic == nullptr)
		return;
	std::unordered_set<std::string> present;
	for (const Target& target : m_Traffic->targets)
		present.insert(target.callsign);
	for (auto tag = m_Tags.moved.begin(); tag != m_Tags.moved.end();)
		tag = present.count(tag->first) != 0 ? std::next(tag) : m_Tags.moved.erase(tag);
}

bool MapView::ChooseMaps()
{
	TopSkyPicture picture;
	if (NeedsSession())
		picture = PictureOf(*m_Scene->topSky, m_Session, m_Now != 0 ? m_Now : std::time(nullptr), m_MapChoices);
	if (picture == m_TopSky)
		return false;
	m_TopSky = std::move(picture);
	m_Stale = true;
	return true;
}

// Called every second, but the rules know nothing shorter than a minute.
bool MapView::SetSession(const Session& session, std::time_t now)
{
	if (session == m_Session && now / 60 == m_Now / 60)
		return false;
	m_Session = session;
	m_Now = now;
	return ChooseMaps();
}

// A pack may have several maps of one name with a rule each. Those count as one.
bool MapView::IsMapShown(std::size_t map) const
{
	return std::any_of(m_TopSky.maps.begin(), m_TopSky.maps.end(), [&](std::size_t shown)
	{
		const std::vector<TopSkyMap>& maps = m_Scene->topSky->maps;
		return shown == map || (map < maps.size() && maps[shown].name == maps[map].name && maps[shown].folder == maps[map].folder);
	});
}

// What TopSky does by itself at the moment needs no choice, so that it can change.
void MapView::ShowMap(std::size_t map, bool show)
{
	if (!NeedsSession() || map >= m_Scene->topSky->maps.size())
		return;
	const std::string key = m_Scene->topSky->maps[map].Key();
	m_MapChoices.erase(key);
	ChooseMaps();
	if (IsMapShown(map) == show)
		return;
	m_MapChoices[key] = show;
	ChooseMaps();
}

void MapView::SetChosenMaps(const MapChoices& choices)
{
	m_MapChoices = choices;
	ChooseMaps();
}

std::string MapView::TagAt(int x, int y) const
{
	const auto found = std::find_if(m_Tags.drawn.rbegin(), m_Tags.drawn.rend(),
		[&](const DrawnTag& tag) { return PtInRect(&tag.box, { x, y }) != FALSE; });
	return found == m_Tags.drawn.rend() ? std::string() : found->callsign;
}

// From where it is on the screen, which for a ground label is not always its usual place.
void MapView::MoveTag(const std::string& callsign, int dx, int dy)
{
	auto moved = m_Tags.moved.find(callsign);
	if (moved == m_Tags.moved.end())
	{
		const auto drawn = std::find_if(m_Tags.drawn.begin(), m_Tags.drawn.end(),
			[&](const DrawnTag& tag) { return tag.callsign == callsign; });
		if (drawn == m_Tags.drawn.end())
			return;
		moved = m_Tags.moved.emplace(callsign, drawn->offset).first;
	}
	moved->second.x += dx;
	moved->second.y += dy;
}

void MapView::Resize(int width, int height)
{
	width = std::max(1, width);
	height = std::max(1, height);
	if (width == m_Projection.width && height == m_Projection.height)
		return;
	m_Projection.width = width;
	m_Projection.height = height;
	m_Stale = true;
	if (m_Fitted)
		Fit();
}

void MapView::Fit()
{
	m_Fitted = true;
	m_Stale = true;
	if (m_Scene != nullptr)
		m_Projection.Fit(m_Scene->southWest, m_Scene->northEast);
}

void MapView::SetRotation(double degrees)
{
	m_Rotation = WholeTurn(degrees);
	m_Projection.SetRotation(m_Rotation);
	m_Stale = true;
}

// About the middle of the window, which stays where it is.
void MapView::Rotate(double degrees)
{
	m_Turned = true;
	SetRotation(degrees);
}

void MapView::RotateAsView()
{
	m_Turned = false;
	SetRotation(m_Scene == nullptr ? 0.0 : m_Scene->asr.rotation);
}

// Null when it is not the name of ground labels, or this profile does not have them.
const GroundProfile* MapView::Ground(const std::string& name) const
{
	if (m_Scene == nullptr || name.compare(0, kGround.size(), kGround) != 0)
		return nullptr;
	return m_Scene->ground.Find(name.substr(kGround.size()));
}

std::vector<std::string> MapView::TagChoices() const
{
	if (m_Scene == nullptr)
		return std::vector<std::string>();
	std::vector<std::string> names = m_Scene->tags.Names();
	for (const std::string& name : m_Scene->ground.Names())
		names.push_back(kGround + name);
	return names;
}

// vSMR starts with the first of its profiles where the view does not name one.
std::string MapView::GroundLabelsOfView() const
{
	const std::vector<std::string> names = m_Scene == nullptr ? std::vector<std::string>() : m_Scene->ground.Names();
	if (names.empty())
		return std::string();
	const std::string& wanted = m_Scene->groundOptions.profile;
	return kGround + (m_Scene->ground.Find(wanted) != nullptr ? wanted : names.front());
}

// The views of vSMR's own display have no EuroScope tags.
std::string MapView::TagsOfView() const
{
	if (m_Scene == nullptr)
		return std::string();
	const std::string ground = m_Scene->asr.displayType.compare(0, 3, "SMR") == 0 ? GroundLabelsOfView() : std::string();
	return ground.empty() ? m_Scene->asr.tagFamily : ground;
}

std::string MapView::TagsInUse() const
{
	if (m_Scene != nullptr && (m_Scene->tags.Find(tagFamily) != nullptr || Ground(tagFamily) != nullptr))
		return tagFamily;
	return TagsOfView();
}

TrafficNeeds MapView::Needs() const
{
	TrafficNeeds needs;
	if (m_Scene == nullptr)
		return needs;
	needs.ground = Ground(TagsInUse()) != nullptr;
	needs.history = needs.ground ? GroundRenderer::HistoryOf(m_Scene->groundOptions) : m_Scene->asr.historyDots;
	return needs;
}

void MapView::Pan(int dx, int dy)
{
	if (m_Scene == nullptr || (dx == 0 && dy == 0))
		return;
	const WorldPoint from = m_Projection.ToWorld(0.0, 0.0);
	const WorldPoint to = m_Projection.ToWorld(dx, dy);
	m_Projection.center.x -= to.x - from.x;
	m_Projection.center.y -= to.y - from.y;
	m_Fitted = false;
	m_Stale = true;
}

void MapView::Zoom(int x, int y, double steps)
{
	if (m_Scene == nullptr)
		return;
	if (!m_Scene->symbology.zoomUnderMouse)
	{
		x = m_Projection.width / 2;
		y = m_Projection.height / 2;
	}
	const WorldPoint before = m_Projection.ToWorld(x, y);
	m_Projection.scale = std::max(kSmallestScale, std::min(kLargestScale, m_Projection.scale * std::pow(1.2, steps)));
	const WorldPoint after = m_Projection.ToWorld(x, y);
	m_Projection.center.x += before.x - after.x;
	m_Projection.center.y += before.y - after.y;
	m_Fitted = false;
	m_Stale = true;
}

MapPosition MapView::Position() const
{
	MapPosition position;
	position.turned = m_Turned;
	position.rotation = m_Turned ? m_Rotation : 0.0;
	if (m_Scene == nullptr || m_Fitted)
		return position;
	position.fitted = false;
	position.center = Middle();
	position.scale = m_Projection.scale;
	return position;
}

GeoPoint MapView::Middle() const
{
	GeoPoint middle;
	if (m_Scene != nullptr)
	{
		middle.lat = m_Projection.center.y / m_Scene->sector->nmPerLat;
		middle.lon = m_Projection.center.x / m_Scene->sector->nmPerLon;
	}
	return middle;
}

void MapView::Center(const GeoPoint& point)
{
	if (m_Scene == nullptr)
		return;
	m_Projection.center = m_Scene->ToWorld(point);
	m_Fitted = false;
	m_Stale = true;
}

MapArea MapView::Area() const
{
	MapArea area;
	area.center = Middle();
	area.width = std::max(1, m_Projection.width - 1) / m_Projection.scale;
	area.height = std::max(1, m_Projection.height - 1) / m_Projection.scale;
	area.turned = m_Turned;
	area.rotation = m_Turned ? m_Rotation : 0.0;
	return area;
}

// All of the area fits, as with the one saved in a view.
Projection MapView::For(const MapArea& area) const
{
	Projection projection = m_Projection;
	const WorldPoint center = m_Scene->ToWorld(area.center);
	projection.Fit({ center.x - area.width / 2.0, center.y - area.height / 2.0 }, { center.x + area.width / 2.0, center.y + area.height / 2.0 });
	projection.scale = std::max(kSmallestScale, std::min(kLargestScale, projection.scale));
	return projection;
}

void MapView::Show(const MapArea& area)
{
	if (m_Scene == nullptr)
		return;
	m_Projection = For(area);
	m_Turned = area.turned;
	SetRotation(area.turned ? area.rotation : m_Scene->asr.rotation);
	m_Fitted = false;
	m_Stale = true;
}

bool MapView::IsAt(const MapArea& area) const
{
	if (m_Scene == nullptr)
		return false;
	const Projection there = For(area);
	const double turn = WholeTurn((area.turned ? area.rotation : m_Scene->asr.rotation) - m_Rotation + 180.0) - 180.0;
	return std::fabs(there.center.x - m_Projection.center.x) * m_Projection.scale < 1.5
		&& std::fabs(there.center.y - m_Projection.center.y) * m_Projection.scale < 1.5
		&& std::fabs(there.scale / m_Projection.scale - 1.0) < 0.005 && std::fabs(turn) < 0.05;
}

std::string MapView::GroundAirport() const
{
	if (m_Scene == nullptr || m_Scene->groundOptions.airport.empty())
		return std::string();
	return AirportInView(*m_Scene->sector, m_Scene->groundOptions.airport, Middle(),
		std::min(m_Projection.width, m_Projection.height) / 2.0 / m_Projection.scale);
}

void MapView::Draw(HDC dc, int left, int top)
{
	m_Tags.drawn.clear();
	if (m_Scene == nullptr)
		return;

	const int width = m_Projection.width;
	const int height = m_Projection.height;
	if (m_Bitmap == NULL || m_BitmapWidth != width || m_BitmapHeight != height)
	{
		Release();
		m_Bitmap = CreateCompatibleBitmap(dc, width, height);
		m_BitmapWidth = width;
		m_BitmapHeight = height;
		m_Stale = true;
	}

	const HDC map = CreateCompatibleDC(dc);
	const HGDIOBJ old = SelectObject(map, m_Bitmap);
	if (m_Stale && m_Bitmap != NULL)
	{
		m_Renderer.DrawMap(map, *m_Scene, m_Projection, m_TopSky);
		m_Stale = false;
	}
	BitBlt(dc, left, top, width, height, map, 0, 0, SRCCOPY);
	SelectObject(map, old);
	DeleteDC(map);

	if (!aircraft || m_Traffic == nullptr)
		return;
	const int saved = SaveDC(dc);
	IntersectClipRect(dc, left, top, left + width, top + height);
	const std::string inUse = TagsInUse();
	if (const GroundProfile* ground = Ground(inUse))
	{
		GroundOptions options = m_Scene->groundOptions;
		options.airport = GroundAirport();
		m_GroundRenderer.Draw(dc, left, top, *m_Scene, m_Projection, *m_Traffic, *ground, options, tags, m_Tags);
	}
	else
	{
		OffsetViewportOrgEx(dc, left, top, NULL);
		static const TagFamily builtIn;	// without settings it draws EuroScope's own tag
		const TagFamily* family = m_Scene->tags.Find(inUse);
		m_Renderer.DrawTraffic(dc, *m_Scene, m_Projection, *m_Traffic, !tags ? nullptr : family != nullptr ? family : &builtIn, m_Tags, m_TopSky);
	}
	RestoreDC(dc, saved);
}

} // namespace ESMiniView
