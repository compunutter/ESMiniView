#pragma once

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <string>
#include <vector>

namespace ESMiniView
{

struct PickerRow
{
	int id = 0;
	std::string text;
	std::string note;		// right aligned and dimmed
	bool enabled = true;
	bool action = false;	// goes somewhere rather than naming a file
};

// The page a mini window shows when it has no map: a heading, a line or two of
// explanation, and rows to click.
class PickerList
{
public:
	void Set(const std::string& title, const std::string& text, std::vector<PickerRow> rows);

	void Draw(HDC dc, const RECT& area, HFONT font, HFONT bold);

	// All of these return whether something visible changed.
	bool Hover(int x, int y);
	bool Leave();
	bool Scroll(int rows);

	// For the keyboard: moves the highlight and keeps it in sight.
	void Step(int rows);

	// The id of the enabled row at a position.
	bool Pick(int x, int y, int& id) const;
	bool PickHighlighted(int& id) const;	// or of the first row

private:
	int RowAt(int x, int y) const;
	int LastFirst() const;

	std::string m_Title;
	std::string m_Text;
	std::vector<PickerRow> m_Rows;
	RECT m_List = { 0, 0, 0, 0 };	// where the rows were last drawn
	int m_First = 0;
	int m_Hover = -1;
};

} // namespace ESMiniView
