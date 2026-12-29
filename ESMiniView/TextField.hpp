#pragma once

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <string>

namespace ESMiniView
{

// A line to type in, in the colours of the mini window. The parent gets kMessageField for the
// keys that mean something to it, draws the box around the field, and colours the field when
// it is asked to with WM_CTLCOLOREDIT.
//
// EuroScope looks at every key on its way to a window of its thread and sends it to its
// command line. While a field has the keyboard, a hook takes the keys before EuroScope can.
class TextField
{
public:
	enum Key { Enter = 1, Escape, Up, Down };	// wParam of the message
	static const UINT kMessageField = WM_APP + 10;

	TextField() = default;
	~TextField();
	TextField(const TextField&) = delete;
	TextField& operator=(const TextField&) = delete;

	void Create(HWND parent, HFONT font);
	HWND Window() const { return m_Window; }

	std::string Text() const;
	void SetText(const std::string& text);
	void Place(const RECT& box);	// the box is drawn by the parent, the text goes inside
	void Hide();
	void Focus();					// with all of its text selected
	bool HasFocus() const { return m_Window != NULL && GetFocus() == m_Window; }

private:
	static LRESULT CALLBACK Procedure(HWND window, UINT message, WPARAM wParam, LPARAM lParam, UINT_PTR id, DWORD_PTR data);
	static LRESULT CALLBACK Hook(int code, WPARAM wParam, LPARAM lParam);
	static void Unfocused(HWND window);

	HWND m_Window = NULL;
};

} // namespace ESMiniView
