#pragma once

#include "Bookmarks.hpp"
#include "MapView.hpp"
#include "PickerList.hpp"
#include "Places.hpp"
#include "Profile.hpp"
#include "SceneLoader.hpp"
#include "TextField.hpp"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <ctime>
#include <memory>
#include <string>
#include <vector>

namespace ESMiniView
{

class MiniWindow;

// What a mini window needs from the plugin around it.
class MiniWindowHost
{
public:
	virtual std::vector<MiniWindow*> Windows() = 0;			// all of them, by number
	virtual void NewWindow(const MiniWindow& beside) = 0;	// for another view of the same profile
	virtual void RemoveWindow(MiniWindow& window) = 0;		// it is hidden now and deleted later
	virtual std::string ActiveProfile() = 0;	// the profile EuroScope is running, or empty
	virtual void RefreshTraffic() = 0;			// hand every window a new snapshot
	virtual void RefreshSession() = 0;			// the same for what decides which of TopSky's maps show
	virtual UINT TrafficDelay() = 0;			// ms to gather updates before the next one
	virtual void SelectAircraft(const std::string& callsign) = 0;	// in EuroScope
	virtual void SettingsChanged() = 0;			// something in Settings() is different now
	virtual void Tell(const std::string& message) = 0;
	virtual Bookmarks& GetBookmarks() = 0;		// shared by all windows
	virtual void BookmarksChanged() = 0;

protected:
	~MiniWindowHost() = default;
};

struct WindowSettings
{
	std::string name;					// given by the user, may be empty
	RECT place = { 60, 100, 540, 480 };	// from the corner of EuroScope's client area
	bool shown = true;
	bool collapsed = false;
	std::string profile;
	std::string view;
	MapPosition position;
	bool aircraft = true;
	bool tags = true;
	std::string tagFamily;				// instead of the one the view asks for, or empty
	MapChoices maps;					// of TopSky, that do not follow its rules
	bool buttons = true;				// the row with the bookmarks
};

// One mini radar window. It floats over EuroScope's main window, moves along with it and
// stays inside it, and never takes the keyboard away from it.
//
// It is a window of its own rather than a drawing on the radar screen, so it works over any
// display type and there can be any number of them.
class MiniWindow
{
public:
	MiniWindow(int number, HWND owner, const WindowSettings& settings, MiniWindowHost& host);
	~MiniWindow();
	MiniWindow(const MiniWindow&) = delete;
	MiniWindow& operator=(const MiniWindow&) = delete;

	int Number() const { return m_Number; }	// stays the same for the life of the window
	WindowSettings Settings() const;
	std::string Title() const;				// its name, or what it shows

	bool IsShown() const { return m_Shown; }
	void Show(bool show);
	void Rename(const std::string& name);
	void Reset(const RECT& place);
	void Reload();
	void Redraw() const;
	void Rotate(double degrees);
	void RotateAsView();
	void ChooseTags(const std::string& family);	// empty for the one the view asks for

	// To a bookmark or anything in the sector file, or without a name to the area of the
	// view. False when there is no such place.
	bool GoTo(const std::string& name);

	// Traffic is only collected while a window shows some.
	bool WantsTraffic() const;
	TrafficNeeds Needs() const { return m_Map.Needs(); }
	void SetTraffic(std::shared_ptr<const Traffic> traffic);
	void RequestTraffic();
	bool NeedsSession() const { return m_Map.NeedsSession(); }
	void SetSession(const Session& session, std::time_t now);

private:
	enum class Page { Profiles, Views, Loading, Failed, Places, Map };
	enum class Part { None, Bar, Menu, Collapse, Close, Strip, Body, Edge };
	enum class Drag { None, Move, Size, Pan, Tag };

	// What is being typed in the strip, if anything.
	enum class Typing { None, Place, NewName, Rename };

	struct Hit
	{
		Part part = Part::None;
		int horizontal = 0;	// -1 left edge, 1 right edge
		int vertical = 0;	// -1 top edge, 1 bottom edge
		int button = 0;		// in the strip: a place in the list of bookmarks, or one of kButton...
		std::string tag;	// on the map: the callsign of the tag there, or empty
	};

	// A button in the strip.
	struct StripButton
	{
		int id = 0;
		RECT box = { 0, 0, 0, 0 };
		std::string text;
	};

	static LRESULT CALLBACK Procedure(HWND window, UINT message, WPARAM wParam, LPARAM lParam);
	static void CALLBACK OwnerMoved(HWINEVENTHOOK hook, DWORD event, HWND window, LONG object, LONG child, DWORD thread, DWORD time);
	static HINSTANCE Module();
	static void Attach(MiniWindow* window);
	static void Detach(MiniWindow* window);

	LRESULT Handle(UINT message, WPARAM wParam, LPARAM lParam);

	RECT ClientOfOwner() const;
	void Place();
	void Raise();
	RECT BodyRect() const;
	RECT ButtonRect(Part part) const;
	bool HasStrip() const;
	RECT StripRect() const;
	RECT FieldRect() const;
	std::vector<StripButton> Strip() const;
	Hit HitTest(POINT point) const;
	void SetCursorFor(const Hit& hit) const;

	void Paint(HDC target);
	void PaintFrame(HDC dc, const RECT& client);
	void PaintStrip(HDC dc);

	void Press(POINT point, bool left);
	void Move(POINT point);
	void Release(POINT point, bool left);
	void EndDrag();
	void Wheel(POINT point, int delta, bool turn);
	void PressButton(int button, POINT point);

	void OpenField(Typing typing, const std::string& text);
	void CloseField();
	void FieldKey(WPARAM key);
	bool HasKeyboard() const;
	void ReturnKeyboard();

	void ShowPlaces();
	void ListPlaces();
	std::vector<Bookmark> ShownBookmarks() const;
	void Open(const Bookmark& bookmark);
	void SaveName();
	void ShowBookmarkMenu(const std::vector<Bookmark>& bookmarks, std::size_t index, POINT point);
	HMENU BookmarksMenu(const std::vector<Bookmark>& bookmarks) const;
	void Saved(bool saved);
	void SetCollapsed(bool collapsed);
	void Hide();

	void Open(const MapPosition& position);
	void OpenPicker();
	void ShowProfiles();
	void ShowViews(const std::string& profile);
	void BrowseProfile();
	void Pick(int id);
	void LoadView(const std::string& view, const MapPosition& position);
	void Loaded();
	void ShowMenu(POINT point);
	HMENU RotationMenu() const;
	HMENU TagsMenu(const std::vector<std::string>& families) const;
	HMENU MapsMenu() const;
	bool HasMap();

	void Changed();

	MiniWindowHost& m_Host;
	const int m_Number;
	HWND m_Owner;
	HWND m_Window = NULL;
	HFONT m_Font = NULL;
	HFONT m_Bold = NULL;

	std::string m_Name;
	RECT m_Place;
	bool m_Shown = true;
	bool m_Collapsed = false;
	bool m_Buttons = true;

	Page m_Page = Page::Profiles;
	PickerList m_Picker;
	std::vector<std::string> m_Profiles;	// what the picker rows refer to
	std::vector<ViewReference> m_Views;
	std::vector<ESMiniView::Place> m_Places;
	std::string m_Folder;					// where the profiles are listed from
	std::string m_Browsing;					// profile whose views are listed
	std::string m_Profile;					// profile and view of the map
	std::string m_View;
	std::string m_LastNote;

	MapView m_Map;
	MapPosition m_Position;					// where to put the map once it is loaded
	SceneLoader m_Loader;

	TextField m_Field;
	Typing m_Typing = Typing::None;
	Bookmark m_Renaming;
	std::size_t m_FirstButton = 0;			// of the bookmarks, when they do not all fit

	Hit m_Hover;
	POINT m_Mouse = { -1, -1 };
	Drag m_Drag = Drag::None;
	Hit m_DragHit;
	bool m_DragLeft = true;
	bool m_Dragged = false;
	POINT m_DragFrom = { 0, 0 };
	RECT m_DragPlace = { 0, 0, 0, 0 };
	int m_Wheel = 0;
	bool m_TrafficDue = false;
};

} // namespace ESMiniView
