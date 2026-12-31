#include "MiniWindow.hpp"

#include "Layout.hpp"
#include "Paths.hpp"
#include "Theme.hpp"

#include <commdlg.h>
#include <windowsx.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <set>

namespace ESMiniView
{
namespace
{

const char kClassName[] = "ESMiniViewWindow";

const int kEdge = 4;		// frame, also what is grabbed to resize
const int kCorner = 14;		// how far a corner reaches along the frame
const int kBar = 22;
const int kButton = 22;
const int kStrip = 24;		// the row of buttons
const int kWidestButton = 130;
const int kMinWidth = 200;
const int kMinHeight = 140;

const UINT kMessageLoaded = WM_APP + 1;
const UINT kMessageKeyboard = WM_APP + 2;
const UINT_PTR kTimerTraffic = 1;

// Picker rows that are not a file. Files use their index.
const int kRowBrowse = -1;
const int kRowProfiles = -2;
const int kRowViews = -3;

// Buttons in the strip that are not a bookmark. Bookmarks use their index.
const int kButtonNone = -1;
const int kButtonGoTo = -2;
const int kButtonAdd = -3;
const int kButtonMore = -4;
const int kButtonAccept = -5;
const int kButtonCancel = -6;

enum MenuCommand
{
	kMenuFit = 1, kMenuPick, kMenuAircraft, kMenuTags, kMenuNew, kMenuRemove, kMenuCollapse, kMenuHide,
	kMenuRotationOfView, kMenuTagsOfView, kMenuTagsBack, kMenuGoTo, kMenuBookmark, kMenuButtons, kMenuMapsOfTopSky,
	kMenuWindow = 1000,		// and up, by number
	kMenuRotation = 2000,	// and up, by degrees
	kMenuFamily = 3000,		// and up, by place in the tag settings
	kMenuBookmarks = 5000,	// and up, by place in the list
	kMenuMaps = 10000		// and up, by number in TopSky's data
};

const double kTurnStep = 5.0;	// degrees for a notch of the wheel
const std::size_t kMostPlaces = 300;
const std::size_t kLongestList = 60;	// of maps, in a menu

// Every open window, for the hook that follows the main window. EuroScope calls plugins and
// dispatches messages on one thread, so this needs no lock.
std::vector<MiniWindow*> s_Windows;
HWINEVENTHOOK s_Hook = NULL;

HFONT MakeFont(int weight)
{
	return CreateFontA(-12, 0, 0, 0, weight, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
		CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, "Segoe UI");
}

// An ampersand in a menu underlines the letter after it unless there are two.
std::string MenuText(std::string text)
{
	for (std::size_t at = 0; (at = text.find('&', at)) != std::string::npos; at += 2)
		text.insert(at, 1, '&');
	return text;
}

std::string RotationText(double degrees)
{
	char text[32];
	snprintf(text, sizeof(text), "%.4g degrees", degrees);
	return degrees == 0.0 ? "north up" : text;
}

void Stroke(HDC dc, int x1, int y1, int x2, int y2)
{
	MoveToEx(dc, x1, y1, NULL);
	LineTo(dc, x2, y2);
}

// What a list says about a place, next to its name.
std::string PlaceNote(const Place& place)
{
	char distance[32];
	snprintf(distance, sizeof(distance), place.distance < 10.0 ? "%.1f nm" : "%.0f nm", place.distance);
	switch (place.kind)
	{
	case PlaceKind::Vor: return std::string("VOR   ") + distance;
	case PlaceKind::Ndb: return std::string("NDB   ") + distance;
	case PlaceKind::Fix: return std::string("fix   ") + distance;
	default: return distance;
	}
}

int Track(HWND window, HMENU menu, POINT point)
{
	ClientToScreen(window, &point);
	const int command = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_RIGHTBUTTON, point.x, point.y, 0, window, NULL);
	DestroyMenu(menu);
	return command;
}

} // namespace

HINSTANCE MiniWindow::Module()
{
	HMODULE module = NULL;
	GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
		reinterpret_cast<LPCSTR>(&MiniWindow::Procedure), &module);
	return module;
}

// The first window registers the class and the hook, the last one takes them away again. A
// class left behind would point into a DLL that EuroScope has unloaded.
void MiniWindow::Attach(MiniWindow* window)
{
	if (s_Windows.empty())
	{
		WNDCLASSEXA info = {};
		info.cbSize = sizeof(info);
		info.style = CS_DBLCLKS;
		info.lpfnWndProc = &MiniWindow::Procedure;
		info.hInstance = Module();
		info.hCursor = LoadCursorA(NULL, IDC_ARROW);
		info.lpszClassName = kClassName;
		RegisterClassExA(&info);

		s_Hook = SetWinEventHook(EVENT_OBJECT_LOCATIONCHANGE, EVENT_OBJECT_LOCATIONCHANGE, NULL,
			&MiniWindow::OwnerMoved, GetCurrentProcessId(), GetCurrentThreadId(), WINEVENT_OUTOFCONTEXT);
	}
	s_Windows.push_back(window);
}

void MiniWindow::Detach(MiniWindow* window)
{
	s_Windows.erase(std::remove(s_Windows.begin(), s_Windows.end(), window), s_Windows.end());
	if (!s_Windows.empty())
		return;
	if (s_Hook != NULL)
		UnhookWinEvent(s_Hook);
	s_Hook = NULL;
	UnregisterClassA(kClassName, Module());
}

void CALLBACK MiniWindow::OwnerMoved(HWINEVENTHOOK, DWORD, HWND window, LONG object, LONG, DWORD, DWORD)
{
	if (object != OBJID_WINDOW || window == NULL)
		return;
	for (MiniWindow* mini : s_Windows)
		if (mini->m_Owner == window)
			mini->Place();
}

MiniWindow::MiniWindow(int number, HWND owner, const WindowSettings& settings, MiniWindowHost& host)
	: m_Host(host)
	, m_Number(number)
	, m_Owner(owner)
	, m_Name(settings.name)
	, m_Place(settings.place)
	, m_Shown(settings.shown)
	, m_Collapsed(settings.collapsed)
	, m_Buttons(settings.buttons)
	, m_Profile(settings.profile)
	, m_View(settings.view)
{
	m_Map.aircraft = settings.aircraft;
	m_Map.tags = settings.tags;
	m_Map.tagFamily = settings.tagFamily;
	m_Map.SetChosenMaps(settings.maps);
	m_Font = MakeFont(FW_NORMAL);
	m_Bold = MakeFont(FW_SEMIBOLD);

	Attach(this);
	CreateWindowExA(WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, kClassName, "ESMiniView", WS_POPUP | WS_CLIPCHILDREN,
		0, 0, kMinWidth, kMinHeight, m_Owner, NULL, Module(), this);
	m_Field.Create(m_Window, m_Font);

	Open(settings.position);
	Place();
}

MiniWindow::~MiniWindow()
{
	m_Drag = Drag::None;	// losing the mouse now must not save anything
	if (m_Window != NULL)
		DestroyWindow(m_Window);
	Detach(this);
	DeleteObject(m_Font);
	DeleteObject(m_Bold);
}

WindowSettings MiniWindow::Settings() const
{
	WindowSettings settings;
	settings.name = m_Name;
	settings.place = m_Place;
	settings.shown = m_Shown;
	settings.collapsed = m_Collapsed;
	settings.profile = m_Profile;
	settings.view = m_View;
	settings.position = m_Map.GetScene() != nullptr ? m_Map.Position() : m_Position;
	settings.aircraft = m_Map.aircraft;
	settings.tags = m_Map.tags;
	settings.tagFamily = m_Map.tagFamily;
	settings.maps = m_Map.ChosenMaps();
	settings.buttons = m_Buttons;
	return settings;
}

std::string MiniWindow::Title() const
{
	if (m_View.empty())
		return m_Name.empty() ? "No view chosen" : m_Name;
	return m_Name.empty() ? StemOf(m_View) + "  -  " + StemOf(m_Profile) : m_Name + "  -  " + StemOf(m_View);
}

void MiniWindow::Rename(const std::string& name)
{
	m_Name = name;
	Redraw();
	Changed();
}

// ---- place and frame -------------------------------------------------------------------

RECT MiniWindow::ClientOfOwner() const
{
	RECT client = { 0, 0, 0, 0 };
	GetClientRect(m_Owner, &client);
	return client;
}

// Puts the window where the user left it, or as near as EuroScope's window allows now. The
// wish itself is kept, so making EuroScope smaller and larger again changes nothing.
void MiniWindow::Place()
{
	if (m_Window == NULL || IsIconic(m_Owner))
		return;

	const RECT client = ClientOfOwner();
	const int width = std::max(kMinWidth, std::min<int>(m_Place.right - m_Place.left, client.right));
	const int height = m_Collapsed ? kBar + 2 * kEdge
		: std::max(kMinHeight, std::min<int>(m_Place.bottom - m_Place.top, client.bottom));
	POINT corner;
	corner.x = std::max(0L, std::min(m_Place.left, client.right - width));
	corner.y = std::max(0L, std::min(m_Place.top, client.bottom - height));
	ClientToScreen(m_Owner, &corner);

	SetWindowPos(m_Window, NULL, corner.x, corner.y, width, height,
		SWP_NOACTIVATE | SWP_NOZORDER | SWP_NOOWNERZORDER | (m_Shown ? SWP_SHOWWINDOW : SWP_HIDEWINDOW));
}

// Mini windows overlap each other, so the one in use goes on top. Never activated, they do
// not do that by themselves.
void MiniWindow::Raise()
{
	SetWindowPos(m_Window, HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_NOOWNERZORDER);
}

void MiniWindow::Show(bool show)
{
	if (show == m_Shown)
		return;
	if (!show)
		CloseField();
	m_Shown = show;
	Place();
	Changed();
	if (show)
	{
		Raise();
		RequestTraffic();
	}
}

// Hidden by hand, so say how to get it back.
void MiniWindow::Hide()
{
	Show(false);
	const bool only = m_Host.Windows().size() == 1;
	const std::string number = only ? "" : " " + std::to_string(m_Number);
	m_Host.Tell("Mini window" + number + " hidden. Type .miniview" + number + " to show it again");
}

void MiniWindow::Reset(const RECT& place)
{
	m_Place = place;
	m_Shown = true;
	m_Collapsed = false;
	Place();
	Raise();
	Redraw();
	Changed();
	RequestTraffic();
}

void MiniWindow::SetCollapsed(bool collapsed)
{
	if (collapsed)
		CloseField();
	m_Collapsed = collapsed;
	Place();
	Redraw();
	Changed();
	if (!collapsed)
		RequestTraffic();
}

RECT MiniWindow::BodyRect() const
{
	RECT body = { 0, 0, 0, 0 };
	GetClientRect(m_Window, &body);
	InflateRect(&body, -kEdge, -kEdge);
	body.top += HasStrip() ? kBar + kStrip : kBar;
	body.bottom = std::max(body.top, body.bottom);
	return body;
}

// ---- the strip -------------------------------------------------------------------------

bool MiniWindow::HasStrip() const
{
	return !m_Collapsed && (m_Typing != Typing::None || (m_Buttons && m_Page == Page::Map));
}

RECT MiniWindow::StripRect() const
{
	RECT client = { 0, 0, 0, 0 };
	GetClientRect(m_Window, &client);
	return { kEdge, kEdge + kBar, client.right - kEdge, kEdge + kBar + kStrip };
}

// The box to type in. What is typed stands in front of it, and buttons to end it follow.
RECT MiniWindow::FieldRect() const
{
	RECT box = StripRect();
	InflateRect(&box, 0, -2);
	box.left += m_Typing == Typing::Place ? 44 : 48;
	box.right -= m_Typing == Typing::Place ? kButton + 4 : 2 * kButton + 4;
	return box;
}

std::vector<MiniWindow::StripButton> MiniWindow::Strip() const
{
	std::vector<StripButton> buttons;
	if (!HasStrip())
		return buttons;
	RECT strip = StripRect();
	InflateRect(&strip, 0, -2);
	const auto add = [&](int id, LONG left, LONG right, const std::string& text)
	{
		StripButton button;
		button.id = id;
		button.box = { left, strip.top, right, strip.bottom };
		button.text = text;
		buttons.push_back(button);
	};
	if (m_Typing != Typing::None)
	{
		if (m_Typing != Typing::Place)
			add(kButtonAccept, strip.right - 2 * kButton, strip.right - kButton, "");
		add(kButtonCancel, strip.right - kButton, strip.right, "");
		return buttons;
	}

	const HDC dc = GetDC(m_Window);
	const HGDIOBJ old = SelectObject(dc, m_Font);
	const auto width = [&](const std::string& text)
	{
		SIZE size = { 0, 0 };
		GetTextExtentPoint32A(dc, text.c_str(), static_cast<int>(text.size()), &size);
		return std::min<int>(kWidestButton, size.cx + 14);
	};
	const std::string goTo = "Go to...";
	LONG left = strip.left + width(goTo);
	add(kButtonGoTo, strip.left, left, goTo);
	const std::vector<Bookmark> bookmarks = ShownBookmarks();
	std::vector<int> widths;
	for (const Bookmark& bookmark : bookmarks)
		widths.push_back(width(bookmark.name) + 2);
	SelectObject(dc, old);
	ReleaseDC(m_Window, dc);

	const LONG end = strip.right - kButton;		// the last one is to add another
	const RowSpan span = widths.empty() ? RowSpan() : FitRow(widths, end - left, kButton, m_FirstButton);
	const LONG last = span.count < widths.size() ? end - kButton : end;
	for (std::size_t i = span.first; i < span.first + span.count; left += widths[i], ++i)
		add(static_cast<int>(i), left + 2, std::min(last, left + widths[i]), bookmarks[i].name);
	if (span.count < widths.size())
		add(kButtonMore, last, end, "");
	add(kButtonAdd, end, strip.right, "");
	return buttons;
}

RECT MiniWindow::ButtonRect(Part part) const
{
	RECT client = { 0, 0, 0, 0 };
	GetClientRect(m_Window, &client);
	RECT box = { kEdge, kEdge, kEdge + kButton, kEdge + kBar };
	if (part == Part::Close)
		OffsetRect(&box, client.right - 2 * kEdge - kButton, 0);
	else if (part == Part::Collapse)
		OffsetRect(&box, client.right - 2 * kEdge - 2 * kButton, 0);
	return box;
}

MiniWindow::Hit MiniWindow::HitTest(POINT point) const
{
	Hit hit;
	RECT client;
	GetClientRect(m_Window, &client);
	if (!PtInRect(&client, point))
		return hit;

	if (point.x < kEdge || point.y < kEdge || point.x >= client.right - kEdge || point.y >= client.bottom - kEdge)
	{
		hit.part = Part::Edge;
		hit.horizontal = point.x < kCorner ? -1 : point.x >= client.right - kCorner ? 1 : 0;
		hit.vertical = point.y < kCorner ? -1 : point.y >= client.bottom - kCorner ? 1 : 0;

		// Along the middle of an edge only that edge moves.
		const bool side = point.x < kEdge || point.x >= client.right - kEdge;
		const bool end = point.y < kEdge || point.y >= client.bottom - kEdge;
		if (side && !end && !(point.y < kCorner || point.y >= client.bottom - kCorner))
			hit.vertical = 0;
		if (m_Collapsed)
		{
			// There is no height to change while only the bar shows.
			hit.vertical = 0;
			if (!side)
				hit.part = Part::Bar, hit.horizontal = 0;
		}
		return hit;
	}

	for (const Part part : { Part::Menu, Part::Collapse, Part::Close })
	{
		const RECT box = ButtonRect(part);
		if (PtInRect(&box, point))
		{
			hit.part = part;
			return hit;
		}
	}
	const RECT strip = StripRect();
	if (HasStrip() && PtInRect(&strip, point))
	{
		hit.part = Part::Strip;
		hit.button = kButtonNone;
		for (const StripButton& button : Strip())
			if (PtInRect(&button.box, point))
				hit.button = button.id;
		return hit;
	}
	hit.part = point.y < kEdge + kBar ? Part::Bar : Part::Body;
	if (hit.part == Part::Body && m_Page == Page::Map)
	{
		const RECT body = BodyRect();
		hit.tag = m_Map.TagAt(point.x - body.left, point.y - body.top);
	}
	return hit;
}

void MiniWindow::SetCursorFor(const Hit& hit) const
{
	LPCSTR name = IDC_ARROW;
	if (m_Drag == Drag::Pan || m_Drag == Drag::Tag)
		name = IDC_SIZEALL;
	else if (!hit.tag.empty())
		name = IDC_HAND;
	else if (hit.part == Part::Edge)
		name = hit.horizontal * hit.vertical > 0 ? IDC_SIZENWSE
			: hit.horizontal * hit.vertical < 0 ? IDC_SIZENESW
			: hit.horizontal != 0 ? IDC_SIZEWE : IDC_SIZENS;
	SetCursor(LoadCursorA(NULL, name));
}

// ---- drawing ---------------------------------------------------------------------------

void MiniWindow::Redraw() const
{
	if (m_Window != NULL)
		InvalidateRect(m_Window, NULL, FALSE);
}

void MiniWindow::Paint(HDC target)
{
	RECT client;
	GetClientRect(m_Window, &client);
	if (client.right <= 0 || client.bottom <= 0)
		return;

	const HDC dc = CreateCompatibleDC(target);
	const HBITMAP canvas = CreateCompatibleBitmap(target, client.right, client.bottom);
	const HGDIOBJ old = SelectObject(dc, canvas);

	PaintFrame(dc, client);
	if (!m_Collapsed)
	{
		const RECT body = BodyRect();
		if (HasStrip())
			PaintStrip(dc);
		if (m_Page == Page::Map)
		{
			m_Map.Resize(body.right - body.left, body.bottom - body.top);
			m_Map.Draw(dc, body.left, body.top);
		}
		else
			m_Picker.Draw(dc, body, m_Font, m_Bold);
	}

	BitBlt(target, 0, 0, client.right, client.bottom, dc, 0, 0, SRCCOPY);
	SelectObject(dc, old);
	DeleteObject(canvas);
	DeleteDC(dc);
}

void MiniWindow::PaintFrame(HDC dc, const RECT& client)
{
	FillBox(dc, client, kThemeFrame);
	RECT bar = client;
	InflateRect(&bar, -1, -1);
	FillBox(dc, bar, kThemeBar);

	const int saved = SaveDC(dc);
	SelectObject(dc, GetStockObject(DC_PEN));
	SelectObject(dc, GetStockObject(NULL_BRUSH));
	SetDCPenColor(dc, kThemeText);
	for (const Part part : { Part::Menu, Part::Collapse, Part::Close })
	{
		const RECT box = ButtonRect(part);
		if (m_Hover.part == part)
			FillBox(dc, box, kThemeButton);
		const int x = (box.left + box.right) / 2;
		const int y = (box.top + box.bottom) / 2;
		if (part == Part::Menu)
		{
			for (int line = -4; line <= 4; line += 4)
				Stroke(dc, x - 5, y + line, x + 6, y + line);
		}
		else if (part == Part::Collapse)
		{
			const int tip = m_Collapsed ? 2 : -2;
			Stroke(dc, x - 4, y - tip, x, y + tip);
			Stroke(dc, x, y + tip, x + 5, y - tip - (m_Collapsed ? 1 : -1));
		}
		else
		{
			Stroke(dc, x - 4, y - 4, x + 5, y + 5);
			Stroke(dc, x - 4, y + 4, x + 5, y - 5);
		}
	}

	std::string title = Title();
	if (m_Host.Windows().size() > 1)
		title = std::to_string(m_Number) + "   " + title;
	RECT text = { ButtonRect(Part::Menu).right + 4, kEdge, ButtonRect(Part::Collapse).left - 4, kEdge + kBar };
	SelectObject(dc, m_Bold);
	SetBkMode(dc, TRANSPARENT);
	SetTextColor(dc, kThemeText);
	DrawTextA(dc, title.c_str(), static_cast<int>(title.size()), &text,
		DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS | DT_NOPREFIX);
	RestoreDC(dc, saved);
}

void MiniWindow::PaintStrip(HDC dc)
{
	const int saved = SaveDC(dc);
	const RECT strip = StripRect();
	FillBox(dc, strip, kThemeBar);
	SelectObject(dc, m_Font);
	SetBkMode(dc, TRANSPARENT);
	SelectObject(dc, GetStockObject(DC_PEN));

	const std::vector<Bookmark> bookmarks = ShownBookmarks();
	for (const StripButton& button : Strip())
	{
		const bool hover = m_Hover.part == Part::Strip && m_Hover.button == button.id;
		const bool here = button.id >= 0 && m_Map.IsAt(bookmarks[button.id].area);
		const COLORREF color = button.id == kButtonGoTo || here ? kThemeAccent : kThemeText;
		RECT box = button.box;
		if (hover)
			FillBox(dc, box, kThemeButton);
		else if (button.id >= 0)
			FillBox(dc, box, kThemeHover);
		if (here)
			FillBox(dc, { box.left, box.bottom - 2, box.right, box.bottom }, kThemeAccent);

		const int x = (box.left + box.right) / 2;
		const int y = (box.top + box.bottom) / 2;
		SetDCPenColor(dc, color);
		switch (button.id)
		{
		case kButtonAdd:
			Stroke(dc, x - 4, y, x + 5, y);
			Stroke(dc, x, y - 4, x, y + 5);
			break;
		case kButtonMore:
			for (int at = x - 4; at <= x + 1; at += 5)
			{
				Stroke(dc, at, y - 3, at + 3, y);
				Stroke(dc, at + 3, y, at - 1, y + 4);
			}
			break;
		case kButtonAccept:
			Stroke(dc, x - 4, y, x - 1, y + 3);
			Stroke(dc, x - 1, y + 3, x + 5, y - 4);
			break;
		case kButtonCancel:
			Stroke(dc, x - 4, y - 4, x + 5, y + 5);
			Stroke(dc, x - 4, y + 4, x + 5, y - 5);
			break;
		default:
			InflateRect(&box, -4, 0);
			SetTextColor(dc, color);
			DrawTextA(dc, button.text.c_str(), static_cast<int>(button.text.size()), &box,
				DT_SINGLELINE | DT_VCENTER | DT_CENTER | DT_END_ELLIPSIS | DT_NOPREFIX);
		}
	}

	if (m_Typing != Typing::None)
	{
		const RECT field = FieldRect();
		RECT label = { strip.left + 4, strip.top, field.left, strip.bottom };
		SetTextColor(dc, kThemeDim);
		DrawTextA(dc, m_Typing == Typing::Place ? "Go to" : "Name", -1, &label, DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX);
		FillBox(dc, field, m_Field.HasFocus() ? kThemeAccent : kThemeFrame);
		FillBox(dc, { field.left + 1, field.top + 1, field.right - 1, field.bottom - 1 }, kThemePage);
	}
	RestoreDC(dc, saved);
}

// ---- mouse -----------------------------------------------------------------------------

void MiniWindow::Press(POINT point, bool left)
{
	if (m_Drag != Drag::None)
		return;
	Raise();
	const Hit hit = HitTest(point);
	Drag drag = Drag::None;
	if (hit.part == Part::Body)
		drag = m_Page != Page::Map ? Drag::None : left && !hit.tag.empty() ? Drag::Tag : Drag::Pan;
	else if (left && hit.part == Part::Bar)
		drag = Drag::Move;
	else if (left && hit.part == Part::Edge)
		drag = Drag::Size;

	m_DragHit = hit;
	m_DragLeft = left;
	m_Dragged = false;
	m_DragFrom = point;
	ClientToScreen(m_Window, &m_DragFrom);
	m_Drag = drag;

	// Start from what is on the screen, which may be less than what was asked for. The
	// full height is kept while collapsed, when the screen does not show it.
	RECT shown;
	GetWindowRect(m_Window, &shown);
	MapWindowPoints(NULL, m_Owner, reinterpret_cast<POINT*>(&shown), 2);
	if (m_Collapsed)
		shown.bottom = shown.top + (m_Place.bottom - m_Place.top);
	m_DragPlace = shown;
	SetCapture(m_Window);
}

void MiniWindow::Move(POINT point)
{
	if (GetCapture() != m_Window)
	{
		const Hit hit = HitTest(point);
		const bool changed = hit.part != m_Hover.part || hit.button != m_Hover.button;
		m_Hover = hit;

		// Windows also sends this when something changes under a mouse at rest. That must not
		// take the highlight away from what was typed.
		const bool moved = point.x != m_Mouse.x || point.y != m_Mouse.y;
		m_Mouse = point;
		const bool list = moved && m_Page != Page::Map && !m_Collapsed && m_Picker.Hover(point.x, point.y);
		if (changed || list)
			Redraw();
		TRACKMOUSEEVENT track = { sizeof(track), TME_LEAVE, m_Window, 0 };
		TrackMouseEvent(&track);
		return;
	}
	if (m_Drag == Drag::None)
		return;

	POINT screen = point;
	ClientToScreen(m_Window, &screen);
	const int dx = screen.x - m_DragFrom.x;
	const int dy = screen.y - m_DragFrom.y;

	// A click that slips by a pixel or two is still a click.
	if (!m_Dragged && std::abs(dx) < 3 && std::abs(dy) < 3)
		return;
	m_Dragged = true;

	if (m_Drag == Drag::Pan)
	{
		m_Map.Pan(dx, dy);
		m_DragFrom = screen;
		SetCursorFor(m_DragHit);
		Redraw();
		return;
	}
	if (m_Drag == Drag::Tag)
	{
		// The spot it is held by stays on the map, or there would be no way to get it back.
		const RECT body = BodyRect();
		screen.x = std::max(body.left, std::min(point.x, body.right - 1));
		screen.y = std::max(body.top, std::min(point.y, body.bottom - 1));
		ClientToScreen(m_Window, &screen);
		m_Map.MoveTag(m_DragHit.tag, screen.x - m_DragFrom.x, screen.y - m_DragFrom.y);
		m_DragFrom = screen;
		SetCursorFor(m_DragHit);
		Redraw();
		return;
	}

	const RECT client = ClientOfOwner();
	RECT place = m_DragPlace;
	if (m_Drag == Drag::Move)
	{
		const LONG width = place.right - place.left;
		const LONG height = place.bottom - place.top;
		const LONG visible = m_Collapsed ? kBar + 2 * kEdge : height;
		place.left = std::max(0L, std::min(place.left + dx, client.right - width));
		place.top = std::max(0L, std::min(place.top + dy, client.bottom - visible));
		place.right = place.left + width;
		place.bottom = place.top + height;
	}
	else
	{
		if (m_DragHit.horizontal < 0)
			place.left = std::max(0L, std::min(place.left + dx, place.right - kMinWidth));
		else if (m_DragHit.horizontal > 0)
			place.right = std::min(client.right, std::max(place.right + dx, place.left + kMinWidth));
		if (m_DragHit.vertical < 0)
			place.top = std::max(0L, std::min(place.top + dy, place.bottom - kMinHeight));
		else if (m_DragHit.vertical > 0)
			place.bottom = std::min(client.bottom, std::max(place.bottom + dy, place.top + kMinHeight));
	}
	m_Place = place;
	Place();
	Redraw();
}

void MiniWindow::EndDrag()
{
	const bool changed = m_Drag != Drag::None && m_Drag != Drag::Tag && m_Dragged;	// tags are not kept
	m_Drag = Drag::None;
	if (changed)
		Changed();
}

void MiniWindow::Release(POINT point, bool left)
{
	if (GetCapture() != m_Window || left != m_DragLeft)
		return;
	const bool click = !m_Dragged;
	const Part pressed = m_DragHit.part;
	const int button = m_DragHit.button;
	EndDrag();
	ReleaseCapture();
	if (!click)
		return;

	const Hit hit = HitTest(point);
	if (hit.part != pressed || hit.button != button)
		return;
	if (!left && hit.part == Part::Strip && button >= 0)
	{
		const std::vector<Bookmark> bookmarks = ShownBookmarks();
		if (button < static_cast<int>(bookmarks.size()))
			ShowBookmarkMenu(bookmarks, button, point);
		return;
	}
	if (!left)
	{
		if (hit.part == Part::Bar || hit.part == Part::Body || hit.part == Part::Strip)
			ShowMenu(point);
		return;
	}
	switch (hit.part)
	{
	case Part::Menu:
		OpenPicker();
		break;
	case Part::Collapse:
		SetCollapsed(!m_Collapsed);
		break;
	case Part::Close:
		Hide();
		break;
	case Part::Strip:
		PressButton(button, point);
		break;
	case Part::Body:
	{
		int id = 0;
		if (m_Page != Page::Map && m_Picker.Pick(point.x, point.y, id))
			Pick(id);
		else if (m_Page == Page::Map && !m_DragHit.tag.empty())
			m_Host.SelectAircraft(m_DragHit.tag);	// even if it has moved on under the mouse
		break;
	}
	default:
		break;
	}
}

void MiniWindow::Wheel(POINT point, int delta, bool turn)
{
	ScreenToClient(m_Window, &point);
	const Part part = HitTest(point).part;
	if (part == Part::Strip && m_Typing == Typing::None)
	{
		// Other bookmarks, when there are more than fit.
		for (const StripButton& button : Strip())
		{
			if (button.id < 0)
				continue;
			m_FirstButton = static_cast<std::size_t>(std::max(0, button.id + (delta > 0 ? -1 : 1)));
			m_Hover = HitTest(point);
			Redraw();
			break;
		}
		return;
	}
	if (m_Collapsed || part != Part::Body)
		return;
	if (m_Page == Page::Map && !turn)
	{
		const RECT body = BodyRect();
		m_Map.Zoom(point.x - body.left, point.y - body.top, delta / static_cast<double>(WHEEL_DELTA));
		Redraw();
		Changed();
		return;
	}
	m_Wheel += delta;
	const int notches = m_Wheel / WHEEL_DELTA;
	m_Wheel -= notches * WHEEL_DELTA;
	if (m_Page == Page::Map)
	{
		if (notches != 0)
			Rotate(StepRotation(m_Map.Rotation(), kTurnStep, notches));
		return;
	}
	if (m_Picker.Scroll(-3 * notches))
	{
		m_Picker.Hover(point.x, point.y);
		Redraw();
	}
}

void MiniWindow::PressButton(int button, POINT point)
{
	const std::vector<Bookmark> bookmarks = ShownBookmarks();
	switch (button)
	{
	case kButtonNone:
		break;
	case kButtonGoTo:
		ShowPlaces();
		break;
	case kButtonAdd:
	{
		const std::string name = NameOfPoint(*m_Map.GetScene()->sector, m_Map.Middle());
		OpenField(Typing::NewName, name.empty() ? "Bookmark" : name);
		break;
	}
	case kButtonMore:
	{
		const int command = Track(m_Window, BookmarksMenu(bookmarks), point);
		if (command >= kMenuBookmarks)
		{
			// Brings its button into the strip as well.
			m_FirstButton = static_cast<std::size_t>(command - kMenuBookmarks);
			Open(bookmarks[m_FirstButton]);
		}
		break;
	}
	case kButtonAccept:
		SaveName();
		break;
	case kButtonCancel:
		CloseField();
		break;
	default:
		if (button < static_cast<int>(bookmarks.size()))
			Open(bookmarks[button]);
	}
}

// ---- typing ----------------------------------------------------------------------------

bool MiniWindow::HasKeyboard() const
{
	return m_Window != NULL && (GetActiveWindow() == m_Window || m_Field.HasFocus());
}

// Gives the keyboard back to EuroScope, if it is here.
void MiniWindow::ReturnKeyboard()
{
	if (HasKeyboard() && IsWindowEnabled(m_Owner))
		SetActiveWindow(m_Owner);
}

void MiniWindow::OpenField(Typing typing, const std::string& text)
{
	if (m_Collapsed)
		SetCollapsed(false);
	m_Typing = typing;
	m_Field.SetText(text);
	m_Field.Place(FieldRect());
	m_Field.Focus();
	Redraw();
}

void MiniWindow::CloseField()
{
	if (m_Typing == Typing::None)
		return;
	m_Typing = Typing::None;
	ReturnKeyboard();
	m_Field.Hide();
	if (m_Page == Page::Places)
	{
		m_Page = Page::Map;
		RequestTraffic();
	}
	Redraw();
}

void MiniWindow::FieldKey(WPARAM key)
{
	if (key == TextField::Escape)
		CloseField();
	else if (m_Typing == Typing::Place)
	{
		int id = 0;
		if (key != TextField::Enter)
		{
			m_Picker.Step(key == TextField::Up ? -1 : 1);
			Redraw();
		}
		else if (m_Picker.PickHighlighted(id))
			Pick(id);
	}
	else if (key == TextField::Enter)
		SaveName();
}

// ---- places and bookmarks --------------------------------------------------------------

void MiniWindow::ShowPlaces()
{
	if (m_Map.GetScene() == nullptr)
		return;
	m_Page = Page::Places;
	OpenField(Typing::Place, std::string());
	ListPlaces();
}

void MiniWindow::ListPlaces()
{
	const std::string text = Trim(m_Field.Text());
	m_Places = SearchPlaces(*m_Map.GetScene()->sector, text, m_Map.Middle(), kMostPlaces);
	std::vector<PickerRow> rows;
	for (std::size_t i = 0; i < m_Places.size(); ++i)
	{
		PickerRow row;
		row.id = static_cast<int>(i);
		row.text = m_Places[i].ident + (m_Places[i].name.empty() ? "" : "   " + m_Places[i].name);
		row.note = PlaceNote(m_Places[i]);
		rows.push_back(row);
	}
	m_Picker.Set(text.empty() ? "Airports, nearest first" : "Airports, navaids and fixes",
		m_Places.empty() ? "Nothing in the sector file is called " + text : text.empty() ? "Type an ICAO code, a name, a navaid or a fix" : "", rows);
	m_Picker.Step(1);	// Enter takes the first
	Redraw();
}

std::vector<Bookmark> MiniWindow::ShownBookmarks() const
{
	return m_View.empty() ? std::vector<Bookmark>() : m_Host.GetBookmarks().For(ViewKey(m_View));
}

void MiniWindow::Open(const Bookmark& bookmark)
{
	CloseField();
	m_Map.Show(bookmark.area);
	Redraw();
	Changed();
}

bool MiniWindow::GoTo(const std::string& name)
{
	if (m_Map.GetScene() == nullptr)
		return name.empty();
	Bookmark bookmark;
	ESMiniView::Place place;
	const bool marked = !name.empty() && m_Host.GetBookmarks().Find(ViewKey(m_View), name, bookmark);
	if (!name.empty() && !marked && !FindPlace(*m_Map.GetScene()->sector, name, place))
		return false;

	if (m_Typing == Typing::Place)
		CloseField();
	if (name.empty())
		m_Map.Fit();
	else if (marked)
		m_Map.Show(bookmark.area);
	else
		m_Map.Center(place.position);
	Redraw();
	Changed();
	return true;
}

void MiniWindow::Saved(bool saved)
{
	if (!saved)
		m_Host.Tell("The bookmarks could not be saved in " + m_Host.GetBookmarks().Path());
	m_Host.BookmarksChanged();
}

void MiniWindow::SaveName()
{
	const std::string name = Trim(m_Field.Text());
	const Typing typing = m_Typing;
	CloseField();
	if (name.empty())
		return;
	if (typing == Typing::Rename)
	{
		Saved(m_Host.GetBookmarks().Rename(m_Renaming, name));
		return;
	}
	Bookmark bookmark;
	bookmark.view = ViewKey(m_View);
	bookmark.name = name;
	bookmark.area = m_Map.Area();
	m_FirstButton = ShownBookmarks().size();	// the new one is the last
	Saved(m_Host.GetBookmarks().Add(bookmark));
}

void MiniWindow::ShowBookmarkMenu(const std::vector<Bookmark>& shown, std::size_t index, POINT point)
{
	enum { kGo = 1, kRename, kReplace, kEverywhere, kLeft, kRight, kDelete };
	const Bookmark& bookmark = shown[index];
	const std::string view = ViewKey(m_View);
	const HMENU menu = CreatePopupMenu();
	AppendMenuA(menu, MF_STRING, kGo, MenuText("Go to " + bookmark.name).c_str());
	AppendMenuA(menu, MF_SEPARATOR, 0, NULL);
	AppendMenuA(menu, MF_STRING, kRename, "Rename...");
	AppendMenuA(menu, MF_STRING | (m_Map.IsAt(bookmark.area) ? MF_GRAYED : 0), kReplace, "Change to what is shown now");
	AppendMenuA(menu, MF_STRING | (bookmark.view.empty() ? MF_CHECKED : 0), kEverywhere, "Show in every view");
	AppendMenuA(menu, MF_STRING | (index == 0 ? MF_GRAYED : 0), kLeft, "Move left");
	AppendMenuA(menu, MF_STRING | (index + 1 == shown.size() ? MF_GRAYED : 0), kRight, "Move right");
	AppendMenuA(menu, MF_SEPARATOR, 0, NULL);
	AppendMenuA(menu, MF_STRING, kDelete, "Delete");

	Bookmarks& bookmarks = m_Host.GetBookmarks();
	switch (Track(m_Window, menu, point))
	{
	case kGo:
		Open(bookmark);
		break;
	case kRename:
		m_Renaming = bookmark;
		OpenField(Typing::Rename, bookmark.name);
		break;
	case kReplace:
		Saved(bookmarks.Replace(bookmark, m_Map.Area()));
		break;
	case kEverywhere:
		Saved(bookmarks.SetEverywhere(bookmark, view, !bookmark.view.empty()));
		break;
	case kLeft:
		Saved(bookmarks.Move(bookmark, view, -1));
		break;
	case kRight:
		Saved(bookmarks.Move(bookmark, view, 1));
		break;
	case kDelete:
		Saved(bookmarks.Remove(bookmark));
		break;
	default:
		break;
	}
}

HMENU MiniWindow::BookmarksMenu(const std::vector<Bookmark>& bookmarks) const
{
	const HMENU menu = CreatePopupMenu();
	for (std::size_t i = 0; i < bookmarks.size(); ++i)
		AppendMenuA(menu, MF_STRING | (m_Map.IsAt(bookmarks[i].area) ? MF_CHECKED : 0), kMenuBookmarks + i, MenuText(bookmarks[i].name).c_str());
	return menu;
}

// ---- the menu --------------------------------------------------------------------------

void MiniWindow::ShowMenu(POINT point)
{
	const bool map = m_Page == Page::Map;
	const bool several = m_Host.Windows().size() > 1;
	const std::vector<std::string> families = m_Map.TagChoices();
	const std::vector<Bookmark> bookmarks = ShownBookmarks();
	const HMENU menu = CreatePopupMenu();	// takes the menus put into it along when it goes
	AppendMenuA(menu, MF_STRING | (map ? 0 : MF_GRAYED), kMenuGoTo, "Go to...");
	if (map)
	{
		const HMENU places = BookmarksMenu(bookmarks);
		if (!bookmarks.empty())
			AppendMenuA(places, MF_SEPARATOR, 0, NULL);
		AppendMenuA(places, MF_STRING, kMenuBookmark, "Bookmark what is shown now...");
		AppendMenuA(places, MF_STRING | (m_Buttons ? MF_CHECKED : 0), kMenuButtons, "Show the buttons");
		AppendMenuA(menu, MF_POPUP, reinterpret_cast<UINT_PTR>(places), "Bookmarks");
	}
	else
		AppendMenuA(menu, MF_STRING | MF_GRAYED, 0, "Bookmarks");
	AppendMenuA(menu, MF_STRING | (map ? 0 : MF_GRAYED), kMenuFit, "Reset pan and zoom");
	if (map)
		AppendMenuA(menu, MF_POPUP, reinterpret_cast<UINT_PTR>(RotationMenu()), "Rotate");
	else
		AppendMenuA(menu, MF_STRING | MF_GRAYED, 0, "Rotate");
	AppendMenuA(menu, MF_STRING, kMenuPick, "Choose another view...");
	AppendMenuA(menu, MF_SEPARATOR, 0, NULL);
	AppendMenuA(menu, MF_STRING | (m_Map.aircraft ? MF_CHECKED : 0), kMenuAircraft, "Aircraft");
	if (map && m_Map.aircraft)
		AppendMenuA(menu, MF_POPUP, reinterpret_cast<UINT_PTR>(TagsMenu(families)), "Tags");
	else
		AppendMenuA(menu, MF_STRING | MF_GRAYED, 0, "Tags");
	if (map && m_Map.NeedsSession() && !m_Map.GetScene()->topSky->maps.empty())
		AppendMenuA(menu, MF_POPUP, reinterpret_cast<UINT_PTR>(MapsMenu()), "TopSky maps");
	else
		AppendMenuA(menu, MF_STRING | MF_GRAYED, 0, "TopSky maps");
	AppendMenuA(menu, MF_SEPARATOR, 0, NULL);
	AppendMenuA(menu, MF_STRING, kMenuNew, "New window");
	if (several)
	{
		const HMENU list = CreatePopupMenu();
		for (const MiniWindow* window : m_Host.Windows())
			AppendMenuA(list, MF_STRING | (window->IsShown() ? MF_CHECKED : 0), kMenuWindow + window->Number(),
				MenuText(std::to_string(window->Number()) + "   " + window->Title()).c_str());
		AppendMenuA(menu, MF_POPUP, reinterpret_cast<UINT_PTR>(list), "Windows");
	}
	AppendMenuA(menu, MF_STRING | (several ? 0 : MF_GRAYED), kMenuRemove, "Remove this window");
	AppendMenuA(menu, MF_SEPARATOR, 0, NULL);
	AppendMenuA(menu, MF_STRING, kMenuCollapse, m_Collapsed ? "Expand" : "Collapse");
	AppendMenuA(menu, MF_STRING, kMenuHide, "Hide");

	const int command = Track(m_Window, menu, point);

	switch (command)
	{
	case kMenuFit:
		m_Map.Fit();
		break;
	case kMenuPick:
		OpenPicker();
		return;
	case kMenuGoTo:
		ShowPlaces();
		return;
	case kMenuBookmark:
		PressButton(kButtonAdd, point);
		return;
	case kMenuButtons:
		m_Buttons = !m_Buttons;
		break;
	case kMenuAircraft:
		m_Map.aircraft = !m_Map.aircraft;
		RequestTraffic();
		break;
	case kMenuTags:
		m_Map.tags = !m_Map.tags;
		break;
	case kMenuCollapse:
		SetCollapsed(!m_Collapsed);
		return;
	case kMenuHide:
		Hide();
		return;
	case kMenuNew:
		m_Host.NewWindow(*this);
		return;
	case kMenuRemove:
		m_Host.RemoveWindow(*this);
		return;
	case kMenuRotationOfView:
		RotateAsView();
		return;
	case kMenuTagsOfView:
		ChooseTags(std::string());
		return;
	case kMenuTagsBack:
		m_Map.PutTagsBack();
		Redraw();
		return;
	case kMenuMapsOfTopSky:
		m_Map.SetChosenMaps(MapChoices());
		break;
	default:
		if (command >= kMenuMaps)
		{
			const std::size_t number = static_cast<std::size_t>(command - kMenuMaps);
			m_Map.ShowMap(number, !m_Map.IsMapShown(number));
			Redraw();
			Changed();
		}
		else if (command >= kMenuBookmarks)
			Open(bookmarks[command - kMenuBookmarks]);
		else if (command >= kMenuFamily)
			ChooseTags(families[command - kMenuFamily]);
		else if (command >= kMenuRotation)
			Rotate(command - kMenuRotation);
		else
			for (MiniWindow* window : m_Host.Windows())
				if (command == kMenuWindow + window->Number())
					window->Show(!window->IsShown());
		return;
	}
	Redraw();
	Changed();
}

HMENU MiniWindow::RotationMenu() const
{
	const HMENU menu = CreatePopupMenu();
	const double rotation = m_Map.Rotation();
	const auto tick = [&](bool on) { return MF_STRING | (on ? MF_CHECKED : 0); };
	AppendMenuA(menu, tick(!m_Map.Turned()), kMenuRotationOfView,
		("As the view asks: " + RotationText(m_Map.GetScene()->asr.rotation)).c_str());

	static const struct { const char* text; int degrees; } sides[] =
		{ { "North up", 0 }, { "East up", 270 }, { "South up", 180 }, { "West up", 90 } };
	bool side = false;
	for (const auto& entry : sides)
	{
		const bool on = m_Map.Turned() && std::fabs(rotation - entry.degrees) < 0.05;
		side = side || on;
		AppendMenuA(menu, tick(on), kMenuRotation + entry.degrees, entry.text);
	}
	if (m_Map.Turned() && !side)
		AppendMenuA(menu, MF_STRING | MF_CHECKED | MF_GRAYED, 0, RotationText(rotation).c_str());
	AppendMenuA(menu, MF_SEPARATOR, 0, NULL);
	AppendMenuA(menu, MF_STRING | MF_GRAYED, 0, "Shift + mouse wheel turns the map");
	return menu;
}

HMENU MiniWindow::TagsMenu(const std::vector<std::string>& families) const
{
	const HMENU menu = CreatePopupMenu();
	const Scene& scene = *m_Map.GetScene();
	const std::string inUse = m_Map.TagsInUse();
	const std::string asked = m_Map.TagsOfView();
	const bool chosen = !m_Map.tagFamily.empty() && inUse == m_Map.tagFamily;
	AppendMenuA(menu, MF_STRING | (m_Map.tags ? MF_CHECKED : 0), kMenuTags, "Show tags");
	AppendMenuA(menu, MF_STRING | (m_Map.HasMovedTags() ? 0 : MF_GRAYED), kMenuTagsBack, "Put moved tags back");
	AppendMenuA(menu, MF_SEPARATOR, 0, NULL);
	AppendMenuA(menu, MF_STRING | (chosen ? 0 : MF_CHECKED), kMenuTagsOfView,
		MenuText("As the view asks: " + (asked.empty() ? "EuroScope's own" : asked)).c_str());
	bool ground = false;
	for (std::size_t i = 0; i < families.size(); ++i)
	{
		// The ground labels follow the tag families.
		const TagFamily* const family = scene.tags.Find(families[i]);
		if (family == nullptr && !ground)
			AppendMenuA(menu, MF_SEPARATOR, 0, NULL);
		ground = family == nullptr;

		// What another plugin puts into a tag is out of reach, so say where little is left.
		const std::string plugin = family == nullptr ? std::string() : family->Needs();
		AppendMenuA(menu, MF_STRING | (chosen && inUse == families[i] ? MF_CHECKED : 0), kMenuFamily + i,
			MenuText(families[i] + (plugin.empty() ? "" : "\tmostly left out (" + plugin + ")")).c_str());
	}
	return menu;
}

// The folders as in TopSky's own list of maps, each with the number of its maps that show.
HMENU MiniWindow::MapsMenu() const
{
	typedef std::map<std::string, std::vector<std::size_t>> Groups;
	const std::vector<TopSkyMap>& maps = m_Map.GetScene()->topSky->maps;
	Groups folders;
	std::set<std::string> listed;	// a few names are there twice, and go together
	for (std::size_t i = 0; i < maps.size(); ++i)
		if (listed.insert(maps[i].Key()).second)
			folders[maps[i].folder].push_back(i);

	const auto attach = [&](HMENU menu, HMENU list, const std::string& name, const std::vector<std::size_t>& numbers)
	{
		const auto shown = std::count_if(numbers.begin(), numbers.end(), [&](std::size_t number) { return m_Map.IsMapShown(number); });
		AppendMenuA(menu, MF_POPUP, reinterpret_cast<UINT_PTR>(list),
			MenuText(name + (shown == 0 ? std::string() : "\t" + std::to_string(shown) + " shown")).c_str());
	};
	const auto addMaps = [&](HMENU menu, const std::string& name, const std::vector<std::size_t>& numbers)
	{
		const HMENU list = CreatePopupMenu();
		for (const std::size_t number : numbers)
			AppendMenuA(list, MF_STRING | (m_Map.IsMapShown(number) ? MF_CHECKED : 0), kMenuMaps + number, MenuText(maps[number].name).c_str());
		attach(menu, list, name, numbers);
	};

	const HMENU menu = CreatePopupMenu();
	AppendMenuA(menu, MF_STRING | (m_Map.ChosenMaps().empty() ? MF_CHECKED : 0), kMenuMapsOfTopSky, "Those TopSky shows by itself");
	AppendMenuA(menu, MF_SEPARATOR, 0, NULL);
	for (const auto& folder : folders)
	{
		if (folder.second.size() <= kLongestList)
		{
			addMaps(menu, folder.first, folder.second);
			continue;
		}

		// Too many for one list. Their names start with an airport, so make one for each.
		Groups airports;
		for (const std::size_t number : folder.second)
			airports[maps[number].name.substr(0, maps[number].name.find(' '))].push_back(number);
		const HMENU list = CreatePopupMenu();
		for (const auto& airport : airports)
			addMaps(list, airport.first, airport.second);
		attach(menu, list, folder.first, folder.second);
	}
	return menu;
}

// ---- rotation and tags -----------------------------------------------------------------

bool MiniWindow::HasMap()
{
	if (m_Map.GetScene() != nullptr)
		return true;
	m_Host.Tell("Mini window " + std::to_string(m_Number) + " does not show a view yet");
	return false;
}

void MiniWindow::Rotate(double degrees)
{
	if (!HasMap())
		return;
	m_Map.Rotate(degrees);
	Redraw();
	Changed();
}

void MiniWindow::RotateAsView()
{
	if (!HasMap())
		return;
	m_Map.RotateAsView();
	Redraw();
	Changed();
}

void MiniWindow::ChooseTags(const std::string& family)
{
	if (!HasMap())
		return;
	const std::vector<std::string> families = m_Map.TagChoices();
	const std::string ground = m_Map.GroundLabelsOfView();
	const std::string wanted = Lower(family) == "vsmr" && !ground.empty() ? ground : family;
	const auto found = std::find_if(families.begin(), families.end(),
		[&](const std::string& name) { return Lower(name) == Lower(wanted); });
	if (!family.empty() && found == families.end())
	{
		std::string names;
		for (const std::string& name : families)
			names += (names.empty() ? "" : ", ") + name;
		m_Host.Tell("Mini window " + std::to_string(m_Number) + " has no tags called " + family
			+ (names.empty() ? "" : ". There are: " + names));
		return;
	}
	m_Map.tagFamily = family.empty() ? family : *found;
	m_Map.tags = true;	// choosing them means wanting to see them
	Redraw();
	Changed();
	RequestTraffic();	// they may show what the others have no use for
}

// ---- choosing a view -------------------------------------------------------------------

// As far as the choice has been made.
void MiniWindow::Open(const MapPosition& position)
{
	if (m_Profile.empty())
		ShowProfiles();
	else if (m_View.empty())
		ShowViews(m_Profile);
	else
		LoadView(m_View, position);
}

// The menu button leads to the views of the profile in use, and back to the map when the
// user thinks better of it.
void MiniWindow::OpenPicker()
{
	CloseField();
	const bool picking = m_Page == Page::Profiles || m_Page == Page::Views;
	if (m_Collapsed)
	{
		SetCollapsed(false);
		if (picking)
			return;
	}
	if (picking && m_Map.GetScene() != nullptr)
	{
		m_Page = Page::Map;
		RequestTraffic();
	}
	else if (!m_Profile.empty())
		ShowViews(m_Profile);
	else
		ShowProfiles();
	Redraw();
}

void MiniWindow::ShowProfiles()
{
	CloseField();
	m_Page = Page::Profiles;
	const std::string active = m_Host.ActiveProfile();
	const std::string folder = !m_Folder.empty() ? m_Folder : DirectoryOf(active);
	m_Profiles = folder.empty() ? std::vector<std::string>() : ProfilesIn(folder);

	std::vector<PickerRow> rows;
	for (std::size_t i = 0; i < m_Profiles.size(); ++i)
	{
		PickerRow row;
		row.id = static_cast<int>(i);
		row.text = StemOf(m_Profiles[i]);
		if (!active.empty() && SamePath(m_Profiles[i], active))
			row.note = "in use";
		rows.push_back(row);
	}
	PickerRow browse;
	browse.id = kRowBrowse;
	browse.text = "Browse for another profile...";
	browse.action = true;
	rows.push_back(browse);

	m_Picker.Set("Choose a profile", folder.empty() ? "EuroScope's own profile was not found. Browse for a .prf file."
		: m_Profiles.empty() ? "No profiles in " + folder : folder, rows);
	Redraw();
}

void MiniWindow::ShowViews(const std::string& profile)
{
	CloseField();
	m_Page = Page::Views;
	m_Browsing = profile;
	Profile contents;
	const bool read = LoadProfile(profile, contents);
	m_Views = contents.views;

	std::vector<PickerRow> rows;
	PickerRow back;
	back.id = kRowProfiles;
	back.text = "< Other profiles";
	back.action = true;
	rows.push_back(back);
	for (std::size_t i = 0; i < m_Views.size(); ++i)
	{
		PickerRow row;
		row.id = static_cast<int>(i);
		row.text = m_Views[i].name;
		row.enabled = m_Views[i].exists;

		// Packs have several views of one name, told apart by the folder they are in.
		const bool twin = std::any_of(m_Views.begin(), m_Views.end(), [&](const ViewReference& other)
			{ return &other != &m_Views[i] && Lower(other.name) == Lower(m_Views[i].name); });
		if (!row.enabled)
			row.note = "file missing";
		else if (m_Map.GetScene() != nullptr && SamePath(m_Views[i].path, m_View) && SamePath(profile, m_Profile))
			row.note = "showing";
		else if (twin)
			row.note = FileName(DirectoryOf(m_Views[i].path));
		rows.push_back(row);
	}
	m_Picker.Set(StemOf(profile), !read ? "The profile could not be read"
		: m_Views.empty() ? "The profile does not name any views (.asr files)" : "Choose a view", rows);
	Redraw();
}

void MiniWindow::BrowseProfile()
{
	// Another mini window or EuroScope itself has a dialog open. Two at once would unlock
	// EuroScope's window when the second one closes.
	if (!IsWindowEnabled(m_Owner))
		return;

	char path[2048] = "";
	const std::string folder = !m_Folder.empty() ? m_Folder : DirectoryOf(m_Host.ActiveProfile());
	const std::string start = !folder.empty() ? folder : EuroScopeDataDirectory();
	OPENFILENAMEA dialog = {};
	dialog.lStructSize = sizeof(dialog);
	dialog.hwndOwner = m_Owner;
	dialog.lpstrFilter = "EuroScope profiles (*.prf)\0*.prf\0";
	dialog.lpstrFile = path;
	dialog.nMaxFile = sizeof(path);
	dialog.lpstrInitialDir = start.c_str();
	dialog.lpstrTitle = "Choose a profile for the mini window";
	// Without OFN_NOCHANGEDIR the dialog would move EuroScope's working folder.
	dialog.Flags = OFN_FILEMUSTEXIST | OFN_HIDEREADONLY | OFN_NOCHANGEDIR | OFN_EXPLORER;
	if (!GetOpenFileNameA(&dialog))
		return;
	m_Folder = DirectoryOf(path);
	ShowViews(path);
}

void MiniWindow::Pick(int id)
{
	if (id == kRowBrowse)
		BrowseProfile();
	else if (id == kRowProfiles)
		ShowProfiles();
	else if (id == kRowViews)
		ShowViews(m_Profile);
	else if (m_Page == Page::Places && id < static_cast<int>(m_Places.size()))
	{
		const GeoPoint position = m_Places[id].position;
		CloseField();
		m_Map.Center(position);
		Redraw();
		Changed();
	}
	else if (m_Page == Page::Profiles && id < static_cast<int>(m_Profiles.size()))
		ShowViews(std::string(m_Profiles[id]));
	else if (m_Page == Page::Views && id < static_cast<int>(m_Views.size()))
	{
		m_Profile = m_Browsing;
		m_Map.PutTagsBack();
		LoadView(std::string(m_Views[id].path), MapPosition());
		Changed();
	}
}

void MiniWindow::LoadView(const std::string& view, const MapPosition& position)
{
	CloseField();
	m_FirstButton = 0;
	m_View = view;
	m_Position = position;
	m_Page = Page::Loading;
	m_Map.SetScene(nullptr, MapPosition());
	m_Picker.Set("Loading " + StemOf(view) + "...", "", std::vector<PickerRow>());
	m_Loader.Request(m_Profile, m_View, m_Window, kMessageLoaded);
	Redraw();
}

void MiniWindow::Loaded()
{
	std::shared_ptr<const Scene> scene;
	std::string failure;
	if (!m_Loader.Take(scene, failure))
		return;

	if (scene == nullptr)
	{
		PickerRow again;
		again.id = kRowViews;
		again.text = "< Choose another view";
		again.action = true;
		m_Page = Page::Failed;
		m_Picker.Set("Could not show " + StemOf(m_View), failure, std::vector<PickerRow>(1, again));
		Redraw();
		return;
	}

	// The user may have gone back to the picker in the meantime.
	if (m_Page == Page::Loading)
		m_Page = Page::Map;

	// The map must know its size before a saved position can be applied to it.
	RECT body = BodyRect();
	if (m_Collapsed)
		body.bottom = body.top + (m_Place.bottom - m_Place.top) - kBar - 2 * kEdge - (m_Buttons ? kStrip : 0);
	m_Map.Resize(body.right - body.left, body.bottom - body.top);
	const std::string note = scene->note;
	m_Map.SetScene(std::move(scene), m_Position);

	if (!note.empty() && note != m_LastNote)
		m_Host.Tell(StemOf(m_View) + ": " + note);
	m_LastNote = note;
	m_Host.RefreshSession();
	Redraw();
	RequestTraffic();
}

void MiniWindow::Reload()
{
	Open(Settings().position);
}

// ---- traffic and settings --------------------------------------------------------------

bool MiniWindow::WantsTraffic() const
{
	return m_Window != NULL && m_Shown && !m_Collapsed && m_Page == Page::Map && m_Map.aircraft && !IsIconic(m_Owner);
}


void MiniWindow::SetTraffic(std::shared_ptr<const Traffic> traffic)
{
	// This answers whatever this window was waiting for. Left running, the timers of many
	// windows shown together would each refresh all of them.
	KillTimer(m_Window, kTimerTraffic);
	m_TrafficDue = false;

	m_Map.SetTraffic(std::move(traffic));
	Redraw();
	UpdateWindow(m_Window);	// at once, so that the plugin can tell how long it takes
}

void MiniWindow::SetSession(const Session& session, std::time_t now)
{
	if (m_Map.SetSession(session, now))
		Redraw();
}

void MiniWindow::RequestTraffic()
{
	if (m_TrafficDue || !WantsTraffic())
		return;
	m_TrafficDue = SetTimer(m_Window, kTimerTraffic, m_Host.TrafficDelay(), NULL) != 0;
}

void MiniWindow::Changed()
{
	m_Host.SettingsChanged();
}

// ---- messages --------------------------------------------------------------------------

LRESULT CALLBACK MiniWindow::Procedure(HWND window, UINT message, WPARAM wParam, LPARAM lParam)
{
	MiniWindow* self = reinterpret_cast<MiniWindow*>(GetWindowLongPtrA(window, GWLP_USERDATA));
	if (message == WM_NCCREATE)
	{
		self = static_cast<MiniWindow*>(reinterpret_cast<CREATESTRUCTA*>(lParam)->lpCreateParams);
		self->m_Window = window;
		SetWindowLongPtrA(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
	}
	if (self == NULL)
		return DefWindowProcA(window, message, wParam, lParam);
	if (message == WM_NCDESTROY)
	{
		// EuroScope's own window takes this one with it, possibly before the plugin goes.
		SetWindowLongPtrA(window, GWLP_USERDATA, 0);
		self->m_Window = NULL;
		self->m_Loader.Cancel();
		return DefWindowProcA(window, message, wParam, lParam);
	}
	return self->Handle(message, wParam, lParam);
}

LRESULT MiniWindow::Handle(UINT message, WPARAM wParam, LPARAM lParam)
{
	const POINT point = { GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam) };
	switch (message)
	{
	case WM_PAINT:
	{
		PAINTSTRUCT paint;
		const HDC dc = BeginPaint(m_Window, &paint);
		Paint(dc);
		EndPaint(m_Window, &paint);
		return 0;
	}
	case WM_PRINTCLIENT:
		Paint(reinterpret_cast<HDC>(wParam));
		return 0;
	case WM_ERASEBKGND:
		return 1;
	case WM_SIZE:
		if (m_Typing != Typing::None)
			m_Field.Place(FieldRect());
		Redraw();
		return 0;

	case WM_CTLCOLOREDIT:
		SetTextColor(reinterpret_cast<HDC>(wParam), kThemeText);
		SetBkColor(reinterpret_cast<HDC>(wParam), kThemePage);
		SetDCBrushColor(reinterpret_cast<HDC>(wParam), kThemePage);
		return reinterpret_cast<LRESULT>(GetStockObject(DC_BRUSH));
	case WM_COMMAND:
		if (HIWORD(wParam) == EN_CHANGE && m_Page == Page::Places)
			ListPlaces();
		else if (HIWORD(wParam) == EN_SETFOCUS || HIWORD(wParam) == EN_KILLFOCUS)
			Redraw();
		return 0;
	case TextField::kMessageField:
		FieldKey(wParam);
		return 0;
	case WM_ACTIVATE:
	case WM_SETFOCUS:
		// By default Windows moves the keyboard to this window, which has no use for it. It
		// belongs in the field while there is one, and otherwise to EuroScope.
		if (message == WM_SETFOCUS || LOWORD(wParam) != WA_INACTIVE)
			PostMessageA(m_Window, kMessageKeyboard, 0, 0);
		return 0;
	case kMessageKeyboard:
		if (HasKeyboard() && !m_Field.HasFocus())
		{
			if (m_Typing != Typing::None)
				m_Field.Focus();
			else
				ReturnKeyboard();
		}
		return 0;

	case WM_MOUSEACTIVATE:
	{
		// Clicking here should bring EuroScope forward like a click anywhere else in it,
		// but the keyboard stays with its command line.
		DWORD process = 0;
		GetWindowThreadProcessId(GetForegroundWindow(), &process);
		if (process != GetCurrentProcessId())
			SetForegroundWindow(m_Owner);
		return MA_NOACTIVATE;
	}
	case WM_SETCURSOR:
	{
		if (LOWORD(lParam) != HTCLIENT || reinterpret_cast<HWND>(wParam) != m_Window)
			break;
		POINT cursor;
		GetCursorPos(&cursor);
		ScreenToClient(m_Window, &cursor);
		SetCursorFor(HitTest(cursor));
		return TRUE;
	}
	case WM_LBUTTONDOWN:
		Press(point, true);
		return 0;
	case WM_RBUTTONDOWN:
		Press(point, false);
		return 0;
	case WM_LBUTTONDBLCLK:
		if (HitTest(point).part == Part::Bar)
			SetCollapsed(!m_Collapsed);
		else
			Press(point, true);
		return 0;
	case WM_RBUTTONDBLCLK:
		Press(point, false);
		return 0;
	case WM_MOUSEMOVE:
		Move(point);
		return 0;
	case WM_LBUTTONUP:
		Release(point, true);
		return 0;
	case WM_RBUTTONUP:
		Release(point, false);
		return 0;
	case WM_CAPTURECHANGED:
		EndDrag();
		return 0;
	case WM_MOUSELEAVE:
		m_Hover = Hit();
		m_Picker.Leave();
		Redraw();
		return 0;
	case WM_MOUSEWHEEL:
		Wheel(point, GET_WHEEL_DELTA_WPARAM(wParam), (GET_KEYSTATE_WPARAM(wParam) & MK_SHIFT) != 0);
		return 0;

	case WM_TIMER:
		if (wParam == kTimerTraffic)
		{
			const bool due = m_TrafficDue;	// it may have been answered with this message on its way
			KillTimer(m_Window, kTimerTraffic);
			m_TrafficDue = false;
			if (due && WantsTraffic())
				m_Host.RefreshTraffic();
			return 0;
		}
		break;
	case kMessageLoaded:
		Loaded();
		return 0;
	case WM_CLOSE:
		Show(false);
		return 0;
	default:
		break;
	}
	return DefWindowProcA(m_Window, message, wParam, lParam);
}

} // namespace ESMiniView
