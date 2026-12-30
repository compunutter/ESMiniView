#include "GroundRenderer.hpp"

#include <objidl.h>

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

namespace Gdiplus
{
using std::max;
using std::min;
}
#include <gdiplus.h>

namespace ESMiniView
{
namespace
{

const double kRadians = 3.14159265358979323846 / 180.0;
const double kFeetPerMile = 6076.12;
const double kMargin = 300.0;			// pixels around the window an aircraft can still show from
const double kStandSize = 12.0 / 1852.0;	// nautical miles from the middle of the stand symbol to its corner
const double kSmallest = 5.0;			// pixels, for the wing span
const double kClearance = 5.0;			// pixels between an aircraft and its label
const int kTurns = 12;					// directions tried for a label
const double kReaches[] = { 1.0, 1.8 };	// and how far out, as a part of the usual distance

// One half of an aircraft seen from above: along it as a part of the length, forwards from
// the middle, and across as a part of the wing span.
const double kOutline[][2] = {
	{ 0.50, 0.05 }, { 0.28, 0.12 }, { 0.09, 0.31 }, { -0.04, 0.50 }, { -0.18, 0.50 }, { -0.11, 0.14 }, { -0.48, 0.06 }
};

struct Spot
{
	const Target* target = nullptr;
	WorldPoint at;		// pixels
	GroundLabel label;
};

std::wstring Wide(const std::string& text, UINT codePage)
{
	const int size = MultiByteToWideChar(codePage, 0, text.data(), static_cast<int>(text.size()), NULL, 0);
	std::wstring wide(static_cast<std::size_t>(std::max(0, size)), L' ');
	if (size > 0)
		MultiByteToWideChar(codePage, 0, text.data(), static_cast<int>(text.size()), &wide[0], size);
	return wide;
}

Gdiplus::Color ColorOf(const Shade& shade)
{
	return Gdiplus::Color(shade.alpha, shade.red, shade.green, shade.blue);
}

Gdiplus::PointF PointOf(double x, double y)
{
	return Gdiplus::PointF(static_cast<Gdiplus::REAL>(x), static_cast<Gdiplus::REAL>(y));
}

class Painter
{
public:
	Painter(Gdiplus::Graphics& graphics, const Scene& scene, const Projection& projection, const GroundLabels& rules)
		: m_Graphics(graphics), m_Scene(scene), m_Projection(projection), m_Rules(rules)
	{
	}

	// Whole pixels, so that everything drawn for one aircraft has the same middle.
	WorldPoint At(const GeoPoint& position) const
	{
		const Pixel at = m_Projection.ToPixel(m_Scene.ToWorld(position));
		return { static_cast<double>(at.x), static_cast<double>(at.y) };
	}

	// On a stand only a square marks the place. What is parked there does not matter.
	void Aircraft(const GeoPoint& position, double heading, const AircraftSize& size, const Shade& color, const Shade& onStand)
	{
		const WorldPoint at = At(position);
		if (m_Rules.OnStand(position))
		{
			const WorldPoint north = Direction(position, 0.0);
			const double x = north.x * kStandSize;
			const double y = north.y * kStandSize;
			const Gdiplus::PointF corners[] = { PointOf(at.x + x, at.y + y), PointOf(at.x - y, at.y + x), PointOf(at.x - x, at.y - y), PointOf(at.x + y, at.y - x) };
			const double thickness = std::max(1.0, m_Projection.scale * 1.5 / 1852.0);
			const Gdiplus::Pen pen(ColorOf(onStand), static_cast<Gdiplus::REAL>(thickness));
			m_Graphics.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
			m_Graphics.DrawPolygon(&pen, corners, 4);
			return;
		}

		const WorldPoint ahead = Direction(position, heading);
		const double grown = std::max(1.0, kSmallest / std::max(0.001, size.span / kFeetPerMile * m_Projection.scale));
		const double along = size.length / kFeetPerMile * grown;
		const double across = size.span / kFeetPerMile * grown;
		const int half = static_cast<int>(sizeof(kOutline) / sizeof(kOutline[0]));
		Gdiplus::PointF points[2 * sizeof(kOutline) / sizeof(kOutline[0])];
		for (int i = 0; i < half; ++i)
		{
			const double forwards = kOutline[i][0] * along;
			const double sideways = kOutline[i][1] * across;
			points[i] = PointOf(at.x + ahead.x * forwards - ahead.y * sideways, at.y + ahead.y * forwards + ahead.x * sideways);
			points[2 * half - 1 - i] = PointOf(at.x + ahead.x * forwards + ahead.y * sideways, at.y + ahead.y * forwards - ahead.x * sideways);
		}
		const Gdiplus::SolidBrush brush(ColorOf(color));
		m_Graphics.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
		m_Graphics.FillPolygon(&brush, points, 2 * half);
	}

	void Dot(const GeoPoint& position)
	{
		const WorldPoint at = At(position);
		const Gdiplus::SolidBrush brush(Gdiplus::Color(255, 255, 255));
		m_Graphics.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
		m_Graphics.FillEllipse(&brush, static_cast<Gdiplus::REAL>(at.x - 1.5), static_cast<Gdiplus::REAL>(at.y - 1.5), 3.0f, 3.0f);
	}

	// Where the aircraft is exactly: a cross on the ground, a diamond in the air.
	void Mark(const WorldPoint& at, bool airborne)
	{
		const Gdiplus::Pen pen(Gdiplus::Color(255, 255, 255));
		const int x = static_cast<int>(at.x);
		const int y = static_cast<int>(at.y);
		m_Graphics.SetSmoothingMode(Gdiplus::SmoothingModeNone);
		if (airborne)
		{
			const Gdiplus::Point corners[] = { Gdiplus::Point(x, y - 6), Gdiplus::Point(x + 6, y), Gdiplus::Point(x, y + 6), Gdiplus::Point(x - 6, y) };
			m_Graphics.DrawPolygon(&pen, corners, 4);
			return;
		}
		m_Graphics.DrawLine(&pen, x - 3, y - 3, x + 3, y + 3);
		m_Graphics.DrawLine(&pen, x - 3, y + 3, x + 3, y - 3);
	}

private:
	// Pixels per nautical mile in a direction over the ground.
	WorldPoint Direction(const GeoPoint& position, double heading) const
	{
		WorldPoint world = m_Scene.ToWorld(position);
		const WorldPoint from = m_Projection.ToScreen(world);
		const WorldPoint offset = m_Scene.Displacement(position, std::sin(heading * kRadians), std::cos(heading * kRadians));
		world.x += offset.x;
		world.y += offset.y;
		const WorldPoint to = m_Projection.ToScreen(world);
		return { to.x - from.x, to.y - from.y };
	}

	Gdiplus::Graphics& m_Graphics;
	const Scene& m_Scene;
	const Projection& m_Projection;
	const GroundLabels& m_Rules;
};

// The text of labels, in the font of the settings.
class Writer
{
public:
	Writer(Gdiplus::Graphics& graphics, const GroundProfile& profile, int fontSize)
		: m_Graphics(graphics)
		, m_Profile(profile)
		, m_Font(Wide(profile.font, CP_UTF8).c_str(), static_cast<Gdiplus::REAL>(profile.sizes[fontSize - 1]),
			profile.bold ? Gdiplus::FontStyleBold : profile.italic ? Gdiplus::FontStyleItalic : Gdiplus::FontStyleRegular, Gdiplus::UnitPixel)
		, m_Pitch(static_cast<int>(std::ceil(m_Font.GetHeight(96.0f))))
		, m_Blank(static_cast<int>(profile.sizes[fontSize - 1] * 0.278))
	{
	}

	// Finds a place for a label, clear of those that have one already. One that the user has
	// moved goes there regardless.
	void Place(const Spot& spot, const POINT* moved, std::vector<RECT>& taken)
	{
		Written label;
		label.spot = &spot;
		std::vector<std::vector<Word>>& lines = label.lines;
		double width = 0.0;
		for (const std::vector<GroundWord>& words : spot.label.lines)
		{
			lines.emplace_back();
			double x = 0.0;
			for (const GroundWord& word : words)
			{
				Word placed = { Wide(word.text, CP_ACP), x, word.error };
				Gdiplus::RectF box;
				m_Graphics.MeasureString(placed.text.c_str(), static_cast<INT>(placed.text.size()), &m_Font, Gdiplus::PointF(0.0f, 0.0f), &box);
				x += std::floor(box.Width);
				width = std::max(width, x);
				x += m_Blank;
				lines.back().push_back(std::move(placed));
			}
		}
		const double height = static_cast<double>(m_Pitch) * lines.size();

		static const std::vector<RECT> none;
		const LabelPlace usual = PlaceLabel(spot.at.x, spot.at.y, width, height, m_Profile.leader, none);
		LabelPlace place = usual;
		if (moved != nullptr)
		{
			place.left += moved->x;
			place.top += moved->y;
		}
		else if (m_Profile.apart)
			place = PlaceLabel(spot.at.x, spot.at.y, width, height, m_Profile.leader, taken);
		const RECT box = { static_cast<LONG>(place.left), static_cast<LONG>(place.top), static_cast<LONG>(place.left + width), static_cast<LONG>(place.top + height) };
		if (moved != nullptr)
		{
			const POINT end = NearestIn(box, static_cast<LONG>(spot.at.x), static_cast<LONG>(spot.at.y));
			place.lineX = end.x;
			place.lineY = end.y;
		}
		taken.push_back(box);

		label.line = { place.lineX, place.lineY };
		label.tag = { spot.target->callsign, box, { static_cast<LONG>(place.left - usual.left), static_cast<LONG>(place.top - usual.top) } };
		m_Labels.push_back(std::move(label));
	}

	// Those that were placed first, by hand, go on top.
	void Draw(std::vector<DrawnTag>& drawn) const
	{
		for (auto label = m_Labels.rbegin(); label != m_Labels.rend(); ++label)
		{
			Draw(*label);
			drawn.push_back(label->tag);
		}
	}

private:
	struct Word
	{
		std::wstring text;
		double left;
		bool error;
	};

	struct Written
	{
		const Spot* spot = nullptr;
		std::vector<std::vector<Word>> lines;
		WorldPoint line;	// where the leader line meets the box
		DrawnTag tag;
	};

	void Draw(const Written& label) const
	{
		const Spot& spot = *label.spot;
		const RECT& box = label.tag.box;
		m_Graphics.SetSmoothingMode(Gdiplus::SmoothingModeNone);
		const Gdiplus::Pen pen(Gdiplus::Color(255, 255, 255));
		m_Graphics.DrawLine(&pen, PointOf(spot.at.x, spot.at.y), PointOf(label.line.x, label.line.y));
		if (spot.label.background.alpha > 0)
		{
			const Gdiplus::SolidBrush background(ColorOf(spot.label.background));
			m_Graphics.FillRectangle(&background, static_cast<INT>(box.left), static_cast<INT>(box.top), static_cast<INT>(box.right - box.left), static_cast<INT>(box.bottom - box.top));
		}

		const Gdiplus::SolidBrush plain(ColorOf(spot.label.text));
		const Gdiplus::SolidBrush error(ColorOf(m_Profile.squawkError));
		double top = box.top;
		for (const std::vector<Word>& words : label.lines)
		{
			for (const Word& word : words)
				m_Graphics.DrawString(word.text.c_str(), static_cast<INT>(word.text.size()), &m_Font, PointOf(box.left + word.left, top), word.error ? &error : &plain);
			top += m_Pitch;
		}
	}

	Gdiplus::Graphics& m_Graphics;
	const GroundProfile& m_Profile;
	const Gdiplus::Font m_Font;
	const int m_Pitch;		// pixels from line to line
	const int m_Blank;		// pixels between two items
	std::vector<Written> m_Labels;
};

} // namespace

struct GroundRenderer::Session
{
	ULONG_PTR token = 0;

	Session()
	{
		const Gdiplus::GdiplusStartupInput input;
		if (Gdiplus::GdiplusStartup(&token, &input, NULL) != Gdiplus::Ok)
			token = 0;
	}
	~Session()
	{
		if (token != 0)
			Gdiplus::GdiplusShutdown(token);
	}
	Session(const Session&) = delete;
	Session& operator=(const Session&) = delete;

	static std::shared_ptr<Session> Get()
	{
		static std::weak_ptr<Session> s_Current;
		std::shared_ptr<Session> session = s_Current.lock();
		if (session == nullptr)
			s_Current = session = std::make_shared<Session>();
		return session;
	}
};

int GroundRenderer::HistoryOf(const GroundOptions& options)
{
	return std::max(options.afterglow ? 3 : 0, std::max(options.groundTrail, options.airborneTrail));
}

LabelPlace PlaceLabel(double x, double y, double width, double height, double leader, const std::vector<RECT>& taken)
{
	LabelPlace best;
	double least = -1.0;
	for (int attempt = 0; attempt < kTurns * 2 && least != 0.0; ++attempt)
	{
		// 0, 1, -1, 2, -2 and so on, and straight below last.
		const int turn = attempt % kTurns;
		const double angle = (turn % 2 == 1 ? (turn + 1) / 2 : -turn / 2) * 360.0 / kTurns * kRadians;
		const double right = std::fabs(std::sin(angle)) < 1e-9 ? 0.0 : std::sin(angle);
		const double down = std::fabs(std::cos(angle)) < 1e-9 ? 0.0 : -std::cos(angle);

		// How far the middle of the box must be away for its edge to be this far off.
		const auto reach = [&](double gap)
		{
			const double sideways = right == 0.0 ? 1e9 : (width / 2.0 + gap) / std::fabs(right);
			const double upright = down == 0.0 ? 1e9 : (height / 2.0 + gap) / std::fabs(down);
			return std::min(sideways, upright);
		};
		const double distance = std::max(leader, reach(kClearance)) * kReaches[attempt / kTurns];
		LabelPlace place;
		place.left = std::floor(x + right * distance - width / 2.0);
		place.top = std::floor(y + down * distance - height / 2.0);
		const double line = distance - reach(0.0);
		place.lineX = std::floor(x + right * line);
		place.lineY = std::floor(y + down * line);

		double covered = 0.0;
		for (const RECT& other : taken)
		{
			const double wide = std::min<double>(place.left + width, other.right) - std::max<double>(place.left, other.left);
			const double high = std::min<double>(place.top + height, other.bottom) - std::max<double>(place.top, other.top);
			if (wide > 0.0 && high > 0.0)
				covered += wide * high;
		}
		if (least < 0.0 || covered < least)
		{
			least = covered;
			best = place;
		}
	}
	return best;
}

void GroundRenderer::Draw(HDC dc, int left, int top, const Scene& scene, const Projection& projection,
	const Traffic& traffic, const GroundProfile& profile, const GroundOptions& options, bool labels, TagPlaces& places)
{
	if (m_Session == nullptr)
		m_Session = Session::Get();
	if (m_Session->token == 0)
		return;

	const GroundLabels rules(profile, options, *scene.sector, traffic.activeRunways, scene.symbology.transitionAltitude);
	Gdiplus::Graphics graphics(dc);
	graphics.TranslateTransform(static_cast<Gdiplus::REAL>(left), static_cast<Gdiplus::REAL>(top));
	Painter painter(graphics, scene, projection, rules);

	std::vector<Spot> spots;
	for (const Target& target : traffic.targets)
	{
		Spot spot;
		spot.target = &target;
		spot.at = painter.At(target.position);
		if ((spot.at.x < -kMargin || spot.at.y < -kMargin || spot.at.x > projection.width + kMargin || spot.at.y > projection.height + kMargin)
			&& places.OffsetOf(target.callsign) == nullptr)
			continue;	// a label that was moved can be anywhere
		spot.label = rules.Describe(target);
		if (spot.label.shown)
			spots.push_back(std::move(spot));
	}

	// Always in the same order, so that labels which make room for each other stay put.
	std::sort(spots.begin(), spots.end(), [](const Spot& a, const Spot& b) { return a.target->callsign < b.target->callsign; });

	if (profile.shapes)
	{
		for (const Spot& spot : spots)
		{
			const std::vector<PastPosition>& history = spot.target->history;
			const AircraftSize size = scene.ground.SizeOf(*spot.target);
			for (std::size_t i = options.afterglow ? std::min(history.size(), profile.history.size()) : 0; i-- > 0;)
			{
				// Standing still it would only blur the edges.
				const WorldPoint past = painter.At(history[i].position);
				if (past.x != spot.at.x || past.y != spot.at.y)
					painter.Aircraft(history[i].position, history[i].heading, size, profile.history[i], profile.history[i]);
			}
			painter.Aircraft(spot.target->position, spot.target->heading, size, profile.target, { 255, 255, 255, 255 });
		}
	}
	for (const Spot& spot : spots)
	{
		const std::vector<PastPosition>& history = spot.target->history;
		const int trail = std::max(0, spot.label.airborne ? options.airborneTrail : options.groundTrail);
		for (std::size_t i = 0; i < std::min(history.size(), static_cast<std::size_t>(trail)); ++i)
			painter.Dot(history[i].position);
		if (spot.label.labelled)
			painter.Mark(spot.at, spot.label.airborne);
	}
	if (!labels)
		return;

	Writer writer(graphics, profile, options.fontSize);
	std::vector<RECT> taken;
	for (const bool byHand : { true, false })
	{
		for (const Spot& spot : spots)
		{
			const POINT* const moved = places.OffsetOf(spot.target->callsign);
			if (spot.label.labelled && byHand == (moved != nullptr))
				writer.Place(spot, moved, taken);
		}
	}
	writer.Draw(places.drawn);
}

} // namespace ESMiniView
