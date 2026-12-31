#include "Renderer.hpp"

#include <algorithm>
#include <cmath>

namespace ESMiniView
{
namespace
{

const int kShapeHistory = 14;
const int kClearance = 15;	// pixels around an aircraft that only its symbol may use
const int kLineGap = 2;		// between a tag that was moved and the line to it

// Keeps a GDI object selected for a scope, and deletes it afterwards when it owns it.
class Selected
{
public:
	Selected(HDC dc, HGDIOBJ object, bool own) : m_Dc(dc), m_Object(object), m_Own(own)
	{
		m_Old = SelectObject(dc, object);
	}
	~Selected()
	{
		SelectObject(m_Dc, m_Old);
		if (m_Own)
			DeleteObject(m_Object);
	}
	Selected(const Selected&) = delete;
	Selected& operator=(const Selected&) = delete;

private:
	HDC m_Dc;
	HGDIOBJ m_Object;
	HGDIOBJ m_Old;
	bool m_Own;
};

bool Visible(const RECT& bounds, long left, long top, long right, long bottom)
{
	return right >= bounds.left && left < bounds.right && bottom >= bounds.top && top < bounds.bottom;
}

RECT Bounds(const Projection& projection)
{
	const RECT bounds = { 0, 0, projection.width, projection.height };
	return bounds;
}

// The alignment number is 6 * column + row. The columns put the point at the left, centre
// or right of the text; the rows put the text below, level with or above the point. Numbers
// in between do not occur in the dialog and EuroScope draws them centred.
//
// The offsets were measured from EuroScope's own output at sizes 2 to 8, where they
// reproduce every label to the pixel. The point keeps its fraction until the end. Names of
// points have a lead: blank pixels in front that keep them off the symbol.
POINT PlaceText(const WorldPoint& anchor, const SIZE& size, int lead, int align)
{
	const bool known = align >= 0 && align < 18 && align % 6 < 3;
	const int column = known ? align / 6 : 1;
	const int row = known ? align % 6 : 1;
	const double left = column * (size.cx + lead) / 2.0 - lead;
	const double up = (row == 0 ? 0.0 : row == 1 ? 0.6 : 1.0) * size.cy - size.cy / 9;
	POINT at;
	at.x = static_cast<LONG>(std::floor(anchor.x - left));
	at.y = static_cast<LONG>(std::floor(anchor.y - up));
	return at;
}

// A pattern in which this part of the pixels are 0, for a brush. They are spread by the usual
// matrix for that, in which each number is put as far as possible from the ones before it.
HBITMAP Dots(int percent)
{
	static const int order[8][8] = {
		{ 0, 32, 8, 40, 2, 34, 10, 42 }, { 48, 16, 56, 24, 50, 18, 58, 26 },
		{ 12, 44, 4, 36, 14, 46, 6, 38 }, { 60, 28, 52, 20, 62, 30, 54, 22 },
		{ 3, 35, 11, 43, 1, 33, 9, 41 }, { 51, 19, 59, 27, 49, 17, 57, 25 },
		{ 15, 47, 7, 39, 13, 45, 5, 37 }, { 63, 31, 55, 23, 61, 29, 53, 21 } };
	WORD rows[8] = {};
	for (int y = 0; y < 8; ++y)
		for (int x = 0; x < 8; ++x)
			if (order[y][x] * 100 >= percent * 64)
				rows[y] |= static_cast<WORD>(0x80 >> x);
	return CreateBitmap(8, 8, 1, 1, rows);
}

const char* StateStyle(TargetState state)
{
	switch (state)
	{
	case TargetState::Notified:
	case TargetState::Coordinated: return "Datablock:notified";
	case TargetState::TransferToMe: return "Datablock:transfer to me initiated";
	case TargetState::TransferFromMe:
	case TargetState::Assumed: return "Datablock:assumed";
	case TargetState::Redundant: return "Datablock:redundant";
	default: return "Datablock:non concerned";
	}
}

} // namespace

void DrawShape(HDC dc, const SymbolShape& shape, int x, int y, Color color)
{
	for (const SymbolStep& step : shape)
	{
		const std::vector<int>& v = step.values;
		switch (step.kind)
		{
		case SymbolStep::MoveTo:
			MoveToEx(dc, x + v[0], y + v[1], NULL);
			break;
		case SymbolStep::LineTo:
			LineTo(dc, x + v[0], y + v[1]);
			break;
		case SymbolStep::SetPixel:
			SetPixelV(dc, x + v[0], y + v[1], color);
			break;
		case SymbolStep::Arc:
			MoveToEx(dc, x + v[0] + static_cast<int>(std::lround(v[2] * std::cos(v[3] * 3.14159265358979 / 180.0))),
				y + v[1] - static_cast<int>(std::lround(v[2] * std::sin(v[3] * 3.14159265358979 / 180.0))), NULL);
			AngleArc(dc, x + v[0], y + v[1], static_cast<DWORD>(std::abs(v[2])),
				static_cast<FLOAT>(v[3]), static_cast<FLOAT>(v[4] - v[3]));
			break;
		case SymbolStep::FillArc:
		{
			const Selected brush(dc, CreateSolidBrush(color), true);
			Ellipse(dc, x + v[0] - v[2], y + v[1] - v[2], x + v[0] + v[2] + 1, y + v[1] + v[2] + 1);
			break;
		}
		case SymbolStep::Polygon:
		{
			std::vector<POINT> points;
			for (std::size_t i = 0; i + 1 < v.size(); i += 2)
				points.push_back({ x + v[i], y + v[i + 1] });
			const Selected brush(dc, CreateSolidBrush(color), true);
			::Polygon(dc, points.data(), static_cast<int>(points.size()));
			break;
		}
		}
	}
}

Renderer::~Renderer()
{
	for (const auto& font : m_Fonts)
		DeleteObject(font.second);
}

int Renderer::FontHeight(double size)
{
	// Sizes are millimetres at 96 dpi, cut to whole pixels.
	return std::max(1, static_cast<int>(size * 96.0 / 25.4 + 1e-6));
}

HFONT Renderer::Font(const std::string& face, int height, int weight, bool italic)
{
	HFONT& font = m_Fonts[std::make_tuple(face, height, weight, italic)];
	if (font == NULL)
		font = CreateFontA(height, 0, 0, 0, weight, italic, FALSE, FALSE, ANSI_CHARSET,
			OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, DEFAULT_QUALITY, DEFAULT_PITCH | FF_DONTCARE, face.c_str());
	return font;
}

// EuroScope labels the map in Arial but writes tags in the font it brings along.
HFONT Renderer::MapFont(double size)
{
	return Font("Arial", FontHeight(size));
}

HFONT Renderer::TagFont(double size)
{
	return Font("EuroScope", FontHeight(size));
}

void Renderer::DrawPolygons(HDC dc, const Scene& scene, const Projection& projection)
{
	const double reach = projection.Reach();
	const RECT bounds = Bounds(projection);
	Color color = kNoColor;
	HBRUSH brush = NULL;
	HPEN pen = NULL;
	const HGDIOBJ oldPen = SelectObject(dc, GetStockObject(NULL_PEN));
	const HGDIOBJ oldBrush = SelectObject(dc, GetStockObject(NULL_BRUSH));

	for (const ScenePolygon& polygon : scene.polygons)
	{
		if (polygon.low.x > projection.center.x + reach || polygon.high.x < projection.center.x - reach
			|| polygon.low.y > projection.center.y + reach || polygon.high.y < projection.center.y - reach)
			continue;

		// Consecutive points on one pixel add nothing but time.
		m_Points.clear();
		POINT low = { LONG_MAX, LONG_MAX };
		POINT high = { LONG_MIN, LONG_MIN };
		for (const WorldPoint& point : polygon.points)
		{
			const Pixel pixel = projection.ToPixel(point);
			if (!m_Points.empty() && m_Points.back().x == pixel.x && m_Points.back().y == pixel.y)
				continue;
			m_Points.push_back({ pixel.x, pixel.y });
			low.x = std::min(low.x, pixel.x);
			low.y = std::min(low.y, pixel.y);
			high.x = std::max(high.x, pixel.x);
			high.y = std::max(high.y, pixel.y);
		}
		if (m_Points.size() < 3 || !Visible(bounds, low.x, low.y, high.x, high.y))
			continue;

		if (brush == NULL || polygon.color != color)
		{
			const HBRUSH nextBrush = CreateSolidBrush(polygon.color);
			const HPEN nextPen = CreatePen(PS_SOLID, 0, polygon.color);
			SelectObject(dc, nextBrush);
			SelectObject(dc, nextPen);
			if (brush != NULL)
				DeleteObject(brush);
			if (pen != NULL)
				DeleteObject(pen);
			brush = nextBrush;
			pen = nextPen;
			color = polygon.color;
		}
		::Polygon(dc, m_Points.data(), static_cast<int>(m_Points.size()));
	}

	SelectObject(dc, oldBrush);
	SelectObject(dc, oldPen);
	if (brush != NULL)
		DeleteObject(brush);
	if (pen != NULL)
		DeleteObject(pen);
}

void Renderer::DrawLines(HDC dc, const Scene& scene, const Projection& projection)
{
	const RECT bounds = Bounds(projection);
	for (const LineBatch& batch : scene.lines)
	{
		m_Points.clear();
		m_Counts.clear();
		for (const SceneLine& line : batch.lines)
		{
			const Pixel from = projection.ToPixel(line.from);
			const Pixel to = projection.ToPixel(line.to);
			if (!Visible(bounds, std::min(from.x, to.x), std::min(from.y, to.y), std::max(from.x, to.x), std::max(from.y, to.y)))
				continue;
			m_Points.push_back({ from.x, from.y });
			m_Points.push_back({ to.x, to.y });
			m_Counts.push_back(2);
		}
		if (m_Counts.empty())
			continue;
		const Selected pen(dc, CreatePen(batch.style, batch.width, batch.color), true);
		PolyPolyline(dc, m_Points.data(), m_Counts.data(), static_cast<DWORD>(m_Counts.size()));
	}
}

void Renderer::DrawTexts(HDC dc, const Scene& scene, const Projection& projection)
{
	const RECT bounds = Bounds(projection);
	const int margin = 200;
	const HGDIOBJ oldFont = GetCurrentObject(dc, OBJ_FONT);
	HFONT current = NULL;
	Color color = kNoColor;
	for (const SceneText& text : scene.texts)
	{
		const WorldPoint at = projection.ToScreen(text.at);
		if (at.x < -margin || at.y < -margin || at.x > bounds.right + margin || at.y > bounds.bottom + margin)
			continue;
		const HFONT font = MapFont(text.size);
		if (font != current)
		{
			SelectObject(dc, font);
			current = font;
		}
		if (text.color != color)
		{
			SetTextColor(dc, text.color);
			color = text.color;
		}
		SIZE size;
		GetTextExtentPoint32A(dc, text.text.c_str(), static_cast<int>(text.text.size()), &size);
		const POINT place = PlaceText(at, size, text.lead, text.align);
		TextOutA(dc, place.x, place.y, text.text.c_str(), static_cast<int>(text.text.size()));
	}
	SelectObject(dc, oldFont);
}

void Renderer::DrawMap(HDC dc, const Scene& scene, const Projection& projection, const TopSkyPicture& topSky)
{
	const RECT bounds = Bounds(projection);
	const HBRUSH background = CreateSolidBrush(scene.symbology.Get("Sector:inactive sector background").color);
	FillRect(dc, &bounds, background);
	DeleteObject(background);

	SetBkMode(dc, TRANSPARENT);
	SetTextAlign(dc, TA_LEFT | TA_TOP);
	SetPolyFillMode(dc, ALTERNATE);

	DrawPolygons(dc, scene, projection);
	DrawLines(dc, scene, projection);

	Color color = kNoColor;
	HPEN pen = NULL;
	const HGDIOBJ oldPen = GetCurrentObject(dc, OBJ_PEN);
	const HGDIOBJ oldBrush = SelectObject(dc, GetStockObject(NULL_BRUSH));
	for (const SceneSymbol& symbol : scene.symbols)
	{
		const Pixel at = projection.ToPixel(symbol.at);
		if (!Visible(bounds, at.x - 20, at.y - 20, at.x + 20, at.y + 20))
			continue;
		if (pen == NULL || symbol.color != color)
		{
			const HPEN next = CreatePen(PS_SOLID, 0, symbol.color);
			SelectObject(dc, next);
			if (pen != NULL)
				DeleteObject(pen);
			pen = next;
			color = symbol.color;
		}
		DrawShape(dc, scene.symbology.Shape(symbol.shape), at.x, at.y, symbol.color);
	}
	SelectObject(dc, oldBrush);
	SelectObject(dc, oldPen);
	if (pen != NULL)
		DeleteObject(pen);

	DrawTexts(dc, scene, projection);
	DrawTopSky(dc, scene, projection, topSky);
}

// ---- TopSky ----------------------------------------------------------------------------

void Renderer::DrawTopSky(HDC dc, const Scene& scene, const Projection& projection, const TopSkyPicture& topSky)
{
	if (scene.topSky == nullptr)
		return;
	const TopSkyData& data = *scene.topSky;
	const RECT bounds = Bounds(projection);
	const Selected font(dc, GetStockObject(SYSTEM_FONT), false);	// puts back what was there
	for (const std::size_t map : topSky.maps)
	{
		for (const MapDrawing& drawing : data.maps[map].drawings)
		{
			const MapLook& look = data.looks[drawing.look];
			if (projection.scale < look.zoom || (look.filter >= 0 && !scene.topSkyFilters[look.filter]))
				continue;

			// GDI takes a pen of its own pattern as a list of lengths, and only for one of this kind.
			const Color color = topSky.colors[look.line];
			const LOGBRUSH solid = { BS_SOLID, color, 0 };
			const HPEN made = look.dashes.empty()
				? CreatePen(look.style, look.style == PS_SOLID ? look.width : 1, color)
				: ExtCreatePen(PS_GEOMETRIC | PS_USERSTYLE | PS_ENDCAP_FLAT, look.width, &solid, static_cast<DWORD>(look.dashes.size()), look.dashes.data());
			const Selected pen(dc, made, true);
			const Selected brush(dc, GetStockObject(NULL_BRUSH), false);
			if (drawing.kind == MapDrawing::Kind::Lines)
				DrawMapLines(dc, scene, projection, drawing);
			else if (drawing.kind == MapDrawing::Kind::Area)
				DrawMapArea(dc, scene, projection, drawing, topSky);
			else
			{
				const Pixel at = projection.ToPixel(scene.ToWorld(drawing.points[0]));
				if (!Visible(bounds, at.x - 200, at.y - 200, at.x + 200, at.y + 200))
					continue;
				if (drawing.kind == MapDrawing::Kind::Symbol)
					DrawShape(dc, data.shapes[drawing.shape], at.x, at.y, color);
				SetTextColor(dc, color);
				if (!drawing.text.empty())
					DrawMapText(dc, scene, at, drawing);
			}
		}
	}
}

void Renderer::DrawMapLines(HDC dc, const Scene& scene, const Projection& projection, const MapDrawing& drawing)
{
	const RECT bounds = Bounds(projection);
	m_Points.clear();
	m_Counts.clear();
	std::size_t next = 0;
	for (const std::size_t count : drawing.counts)
	{
		const std::size_t first = m_Points.size();
		RECT box = { LONG_MAX, LONG_MAX, LONG_MIN, LONG_MIN };
		for (std::size_t i = 0; i < count; ++i)
		{
			const Pixel at = projection.ToPixel(scene.ToWorld(drawing.points[next++]));
			m_Points.push_back({ at.x, at.y });
			box = { std::min(box.left, at.x), std::min(box.top, at.y), std::max(box.right, at.x), std::max(box.bottom, at.y) };
		}
		if (Visible(bounds, box.left, box.top, box.right, box.bottom))
			m_Counts.push_back(static_cast<DWORD>(count));
		else
			m_Points.resize(first);
	}
	if (!m_Counts.empty())
		PolyPolyline(dc, m_Points.data(), m_Counts.data(), static_cast<DWORD>(m_Counts.size()));
}

// The outline is in the pen that is selected.
void Renderer::DrawMapArea(HDC dc, const Scene& scene, const Projection& projection, const MapDrawing& drawing, const TopSkyPicture& topSky)
{
	m_Points.clear();
	RECT box = { LONG_MAX, LONG_MAX, LONG_MIN, LONG_MIN };
	for (const GeoPoint& point : drawing.points)
	{
		const Pixel at = projection.ToPixel(scene.ToWorld(point));
		m_Points.push_back({ at.x, at.y });
		box = { std::min(box.left, at.x), std::min(box.top, at.y), std::max(box.right, at.x), std::max(box.bottom, at.y) };
	}
	if (!Visible(Bounds(projection), box.left, box.top, box.right, box.bottom))
		return;

	const MapLook& look = scene.topSky->looks[drawing.look];
	const int count = static_cast<int>(m_Points.size());
	const auto fill = [&](HBRUSH brush)
	{
		const Selected noPen(dc, GetStockObject(NULL_PEN), false);
		const Selected chosen(dc, brush, true);
		::Polygon(dc, m_Points.data(), count);
	};
	if (look.back >= 0 && drawing.percent < 100)
		fill(CreateSolidBrush(topSky.colors[look.back]));
	if (drawing.percent >= 100)
		fill(CreateSolidBrush(topSky.colors[look.fill]));
	else if (drawing.percent > 0)
	{
		// Part of the pixels, evenly spread. First these are made black, and then coloured.
		const HBITMAP dots = Dots(drawing.percent);
		const COLORREF oldText = SetTextColor(dc, RGB(0, 0, 0));
		const COLORREF oldBack = SetBkColor(dc, RGB(255, 255, 255));
		const int oldMode = SetROP2(dc, R2_MASKPEN);
		fill(CreatePatternBrush(dots));
		SetTextColor(dc, topSky.colors[look.fill]);
		SetBkColor(dc, RGB(0, 0, 0));
		SetROP2(dc, R2_MERGEPEN);
		fill(CreatePatternBrush(dots));
		SetROP2(dc, oldMode);
		SetBkColor(dc, oldBack);
		SetTextColor(dc, oldText);
		DeleteObject(dots);
	}
	::Polygon(dc, m_Points.data(), count);
}

void Renderer::DrawMapText(HDC dc, const Scene& scene, const Pixel& at, const MapDrawing& drawing)
{
	const MapLook& look = scene.topSky->looks[drawing.look];
	SelectObject(dc, Font(scene.topSky->font, -look.fontSize, look.fontWeight, look.italic));
	SIZE size;
	const int length = static_cast<int>(drawing.text.size());
	GetTextExtentPoint32A(dc, drawing.text.c_str(), length, &size);
	TextOutA(dc, at.x + drawing.dx - size.cx * look.column / 2, at.y + drawing.dy - size.cy * look.row / 2, drawing.text.c_str(), length);
}

// ---- aircraft --------------------------------------------------------------------------

void Renderer::DrawTraffic(HDC dc, const Scene& scene, const Projection& projection, const Traffic& traffic, const TagFamily* tags, TagPlaces& places,
	const TopSkyPicture& topSky)
{
	SetBkMode(dc, TRANSPARENT);
	SetTextAlign(dc, TA_LEFT | TA_TOP);
	for (const Target& target : traffic.targets)
	{
		const int altitude = target.altitude;
		if (scene.asr.below > 0 && target.modeC && altitude < scene.asr.below)
			continue;
		if (scene.asr.above > 0 && target.modeC && altitude > scene.asr.above)
			continue;
		if (!target.modeC && !scene.asr.showStandby)
			continue;
		DrawTarget(dc, scene, projection, target, tags, places, topSky);
	}
}

void Renderer::DrawTarget(HDC dc, const Scene& scene, const Projection& projection, const Target& target, const TagFamily* tags, TagPlaces& places,
	const TopSkyPicture& topSky)
{
	// A tag that was moved can be anywhere, so it shows even when its aircraft does not.
	const POINT* const moved = tags == nullptr ? nullptr : places.OffsetOf(target.callsign);
	const RECT bounds = Bounds(projection);
	const Pixel at = projection.ToPixel(scene.ToWorld(target.position));
	if (moved == nullptr && !Visible(bounds, at.x - 300, at.y - 300, at.x + 300, at.y + 300))
		return;

	const Style& style = scene.symbology.Get(StateStyle(target.state));
	const Selected pen(dc, CreatePen(PS_SOLID, 0, style.color), true);
	const Selected brush(dc, GetStockObject(NULL_BRUSH), false);

	const int saved = SaveDC(dc);
	ExcludeClipRect(dc, at.x - kClearance, at.y - kClearance, at.x + kClearance, at.y + kClearance);
	const SymbolShape& history = scene.symbology.Shape(kShapeHistory);
	const std::size_t dots = std::min<std::size_t>(target.history.size(), static_cast<std::size_t>(std::max(0, scene.asr.historyDots)));
	for (std::size_t i = 0; i < dots; ++i)
	{
		const Pixel dot = projection.ToPixel(scene.ToWorld(target.history[i].position));
		DrawShape(dc, history, dot.x, dot.y, style.color);
	}

	if (scene.asr.showLeader && scene.asr.leader > 0 && target.groundSpeed > 0)
	{
		const double radians = target.track * 3.14159265358979 / 180.0;
		WorldPoint ahead = scene.ToWorld(target.position);
		const WorldPoint offset = scene.Displacement(target.position, scene.asr.leader * std::sin(radians), scene.asr.leader * std::cos(radians));
		ahead.x += offset.x;
		ahead.y += offset.y;
		const Pixel end = projection.ToPixel(ahead);
		MoveToEx(dc, at.x, at.y, NULL);
		LineTo(dc, end.x, end.y);
	}
	RestoreDC(dc, saved);

	int shape = 6;
	if (!target.secondary)
		shape = 5;
	else if (target.ident)
		shape = 10;
	else if (target.primary)
		shape = 8;
	DrawShape(dc, scene.symbology.Shape(shape), at.x, at.y, style.color);

	// TopSky draws one over it. Packs leave one of the two blank.
	const SymbolShape* const symbol = scene.topSky == nullptr ? nullptr : scene.topSky->SymbolOf(target);
	if (symbol != nullptr)
	{
		const std::size_t number = static_cast<std::size_t>(TrackColorOf(target));
		const Color color = number < topSky.tracks.size() && topSky.tracks[number] != kNoColor ? topSky.tracks[number] : style.color;
		const Selected symbolPen(dc, CreatePen(PS_SOLID, 0, color), true);
		DrawShape(dc, *symbol, at.x, at.y, color);
	}

	// Most aircraft are outside a small window. Tags take the most time, so leave out theirs.
	if (tags == nullptr || (moved == nullptr && at.x + kClearance >= bounds.right))
		return;

	const Tag tag = tags->Build(target, scene.symbology.transitionAltitude);
	const Selected font(dc, TagFont(style.size), false);
	TEXTMETRICA metrics;
	GetTextMetricsA(dc, &metrics);

	// The line of the anchor item keeps its distance from the aircraft, others go around it.
	const int pitch = static_cast<int>(metrics.tmHeight - metrics.tmInternalLeading);
	const POINT offset = moved == nullptr ? POINT{ 0, 0 } : *moved;
	const int left = at.x + kClearance + offset.x;
	int top = at.y - pitch * (static_cast<int>(tag.anchor) + 1) + offset.y;
	RECT box = { left, top, left, top };
	for (const TagLine& line : tag.lines)
	{
		if (top + metrics.tmHeight > 0 && top < bounds.bottom)
			box.right = std::max<LONG>(box.right, DrawTagLine(dc, scene, line, left, top, style.color));
		box.bottom = top + metrics.tmHeight;
		top += pitch;
	}
	if (box.right == box.left)
		return;
	places.drawn.push_back({ target.callsign, box, offset });

	// Away from its usual place it takes a line to tell whose tag it is.
	if (moved == nullptr)
		return;
	InflateRect(&box, kLineGap, 0);
	const POINT end = NearestIn(box, at.x, at.y);
	const int unclipped = SaveDC(dc);
	ExcludeClipRect(dc, at.x - kClearance, at.y - kClearance, at.x + kClearance, at.y + kClearance);
	MoveToEx(dc, at.x, at.y, NULL);
	LineTo(dc, end.x, end.y);
	RestoreDC(dc, unclipped);
}

int Renderer::DrawTagLine(HDC dc, const Scene& scene, const TagLine& line, int left, int top, Color color)
{
	for (const TagRun& run : line)
	{
		SetTextColor(dc, run.style == nullptr ? color : scene.symbology.Get(run.style).color);
		SIZE size;
		GetTextExtentPoint32A(dc, run.text.c_str(), static_cast<int>(run.text.size()), &size);
		TextOutA(dc, left, top, run.text.c_str(), static_cast<int>(run.text.size()));
		left += size.cx;
	}
	return left;
}

} // namespace ESMiniView
