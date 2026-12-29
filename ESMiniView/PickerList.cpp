#include "PickerList.hpp"

#include "Theme.hpp"

#include <algorithm>

namespace ESMiniView
{
namespace
{

const int kRowHeight = 22;
const int kMargin = 10;
const int kScrollWidth = 4;

void Write(HDC dc, const std::string& text, RECT box, COLORREF color, UINT format)
{
	SetTextColor(dc, color);
	DrawTextA(dc, text.c_str(), static_cast<int>(text.size()), &box, format | DT_NOPREFIX);
}

} // namespace

void PickerList::Set(const std::string& title, const std::string& text, std::vector<PickerRow> rows)
{
	m_Title = title;
	m_Text = text;
	m_Rows = std::move(rows);
	m_First = 0;
	m_Hover = -1;
	SetRectEmpty(&m_List);
}

int PickerList::LastFirst() const
{
	const int shown = std::max(1, static_cast<int>(m_List.bottom - m_List.top) / kRowHeight);
	return std::max(0, static_cast<int>(m_Rows.size()) - shown);
}

void PickerList::Draw(HDC dc, const RECT& area, HFONT font, HFONT bold)
{
	const int saved = SaveDC(dc);
	IntersectClipRect(dc, area.left, area.top, area.right, area.bottom);
	FillBox(dc, area, kThemePage);
	SetBkMode(dc, TRANSPARENT);
	SetTextAlign(dc, TA_LEFT | TA_TOP);

	RECT box = { area.left + kMargin, area.top + 8, area.right - kMargin, area.bottom };
	SelectObject(dc, bold);
	Write(dc, m_Title, box, kThemeText, DT_SINGLELINE | DT_END_ELLIPSIS);
	box.top += 18;

	SelectObject(dc, font);
	if (!m_Text.empty())
	{
		// Paths have no blanks to break at, which is what DT_EDITCONTROL is for.
		RECT needed = box;
		DrawTextA(dc, m_Text.c_str(), static_cast<int>(m_Text.size()), &needed,
			DT_WORDBREAK | DT_EDITCONTROL | DT_CALCRECT | DT_NOPREFIX);
		Write(dc, m_Text, box, kThemeDim, DT_WORDBREAK | DT_EDITCONTROL);
		box.top = needed.bottom;
	}
	box.top += 6;

	m_List = { area.left, std::min(box.top, area.bottom), area.right, area.bottom };
	m_First = std::min(m_First, LastFirst());

	const int count = static_cast<int>(m_Rows.size());
	int top = m_List.top;
	for (int i = m_First; i < count && top < m_List.bottom; ++i, top += kRowHeight)
	{
		const PickerRow& row = m_Rows[i];
		RECT line = { m_List.left, top, m_List.right, top + kRowHeight };
		if (i == m_Hover && row.enabled)
			FillBox(dc, line, kThemeHover);
		line.left += kMargin;
		line.right -= kMargin;

		if (!row.note.empty())
		{
			SIZE size;
			GetTextExtentPoint32A(dc, row.note.c_str(), static_cast<int>(row.note.size()), &size);
			Write(dc, row.note, line, row.enabled ? kThemeDim : kThemeOff, DT_SINGLELINE | DT_VCENTER | DT_RIGHT);
			line.right = std::max(line.left, line.right - size.cx - 8);
		}
		Write(dc, row.text, line, !row.enabled ? kThemeOff : row.action ? kThemeAccent : kThemeText,
			DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS);
	}

	const int last = LastFirst();
	if (last > 0)
	{
		const int height = m_List.bottom - m_List.top;
		const int thumb = std::max(12, height * (count - last) / count);
		const int offset = (height - thumb) * m_First / last;
		const RECT bar = { m_List.right - kScrollWidth, m_List.top + offset, m_List.right, m_List.top + offset + thumb };
		FillBox(dc, bar, kThemeFrame);
	}
	RestoreDC(dc, saved);
}

int PickerList::RowAt(int x, int y) const
{
	const POINT point = { x, y };
	if (!PtInRect(&m_List, point))
		return -1;
	const int row = m_First + (y - m_List.top) / kRowHeight;
	return row < static_cast<int>(m_Rows.size()) ? row : -1;
}

bool PickerList::Hover(int x, int y)
{
	const int row = RowAt(x, y);
	const bool changed = row != m_Hover;
	m_Hover = row;
	return changed;
}

bool PickerList::Leave()
{
	const bool changed = m_Hover >= 0;
	m_Hover = -1;
	return changed;
}

bool PickerList::Scroll(int rows)
{
	const int first = std::max(0, std::min(LastFirst(), m_First + rows));
	const bool changed = first != m_First;
	m_First = first;
	return changed;
}

void PickerList::Step(int rows)
{
	const int count = static_cast<int>(m_Rows.size());
	m_Hover = std::max(0, std::min(m_Hover + rows, count - 1));
	const int shown = std::max(1, static_cast<int>(m_List.bottom - m_List.top) / kRowHeight);
	m_First = std::max(m_Hover - shown + 1, std::min(m_First, m_Hover));
	m_First = std::max(0, std::min(m_First, LastFirst()));
}

bool PickerList::PickHighlighted(int& id) const
{
	const std::size_t row = static_cast<std::size_t>(std::max(0, m_Hover));
	if (row >= m_Rows.size() || !m_Rows[row].enabled)
		return false;
	id = m_Rows[row].id;
	return true;
}

bool PickerList::Pick(int x, int y, int& id) const
{
	const int row = RowAt(x, y);
	if (row < 0 || !m_Rows[row].enabled)
		return false;
	id = m_Rows[row].id;
	return true;
}

} // namespace ESMiniView
