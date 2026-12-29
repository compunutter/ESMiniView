#include "TextField.hpp"

#include <commctrl.h>

#include <algorithm>

#pragma comment(lib, "comctl32.lib")

namespace ESMiniView
{
namespace
{

const int kTextHeight = 16;
const int kLongestText = 80;

// All fields live on EuroScope's thread, and only one can have the keyboard.
HHOOK s_Hook = NULL;
HWND s_Focused = NULL;

HMODULE ThisModule()
{
	HMODULE module = NULL;
	GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
		reinterpret_cast<LPCWSTR>(&ThisModule), &module);
	return module;
}

} // namespace

TextField::~TextField()
{
	if (m_Window != NULL)
		DestroyWindow(m_Window);
}

void TextField::Create(HWND parent, HFONT font)
{
	m_Window = CreateWindowExW(0, L"EDIT", L"", WS_CHILD | ES_AUTOHSCROLL, 0, 0, 10, kTextHeight, parent, NULL, ThisModule(), NULL);
	if (m_Window == NULL)
		return;
	SetWindowSubclass(m_Window, &TextField::Procedure, 1, reinterpret_cast<DWORD_PTR>(this));
	SendMessageW(m_Window, WM_SETFONT, reinterpret_cast<WPARAM>(font), FALSE);
	SendMessageW(m_Window, EM_SETLIMITTEXT, kLongestText, 0);
}

std::string TextField::Text() const
{
	char text[2 * kLongestText + 2] = "";
	GetWindowTextA(m_Window, text, sizeof(text));
	return text;
}

void TextField::SetText(const std::string& text)
{
	if (Text() != text)
		SetWindowTextA(m_Window, text.c_str());
}

void TextField::Place(const RECT& box)
{
	const int top = (box.top + box.bottom - kTextHeight) / 2;
	const int width = std::max(0, static_cast<int>(box.right - box.left) - 10);
	SetWindowPos(m_Window, NULL, box.left + 5, top, width, kTextHeight, SWP_NOACTIVATE | SWP_NOZORDER | SWP_SHOWWINDOW);
}

void TextField::Hide()
{
	if (m_Window != NULL)
		ShowWindow(m_Window, SW_HIDE);
}

void TextField::Focus()
{
	SetFocus(m_Window);
	SendMessageW(m_Window, EM_SETSEL, 0, -1);
}

void TextField::Unfocused(HWND window)
{
	if (s_Focused != window)
		return;
	s_Focused = NULL;
	if (s_Hook != NULL)
		UnhookWindowsHookEx(s_Hook);
	s_Hook = NULL;
}

LRESULT CALLBACK TextField::Hook(int code, WPARAM wParam, LPARAM lParam)
{
	MSG* const message = reinterpret_cast<MSG*>(lParam);
	if (code == HC_ACTION && wParam == PM_REMOVE && message->hwnd != NULL && message->hwnd == s_Focused
		&& (message->message == WM_KEYDOWN || message->message == WM_KEYUP || message->message == WM_CHAR || message->message == WM_DEADCHAR))
	{
		const MSG key = *message;
		message->message = WM_NULL;
		message->wParam = 0;
		message->lParam = 0;
		TranslateMessage(&key);
		DispatchMessageW(&key);
	}
	return CallNextHookEx(s_Hook, code, wParam, lParam);
}

LRESULT CALLBACK TextField::Procedure(HWND window, UINT message, WPARAM wParam, LPARAM lParam, UINT_PTR id, DWORD_PTR data)
{
	TextField* const self = reinterpret_cast<TextField*>(data);
	const auto tell = [&](Key key) { PostMessageW(GetParent(window), kMessageField, key, 0); };
	switch (message)
	{
	case WM_SETFOCUS:
		s_Focused = window;
		if (s_Hook == NULL)
			s_Hook = SetWindowsHookExW(WH_GETMESSAGE, &TextField::Hook, NULL, GetCurrentThreadId());
		break;
	case WM_KILLFOCUS:
		Unfocused(window);
		break;
	case WM_LBUTTONDOWN:
		// The first click selects everything, to type over it.
		if (GetFocus() != window)
		{
			self->Focus();
			return 0;
		}
		break;
	case WM_KEYDOWN:
		if (wParam == VK_RETURN)
			tell(Enter);
		else if (wParam == VK_ESCAPE)
			tell(Escape);
		else if (wParam == VK_UP)
			tell(Up);
		else if (wParam == VK_DOWN)
			tell(Down);
		else if (wParam == 'A' && GetKeyState(VK_CONTROL) < 0 && GetKeyState(VK_MENU) >= 0)
			SendMessageW(window, EM_SETSEL, 0, -1);
		else
			break;
		return 0;
	case WM_CHAR:
		// Taken care of above. The control itself would only beep.
		if (wParam == VK_RETURN || wParam == VK_ESCAPE || wParam == VK_TAB || wParam == 1)
			return 0;
		break;
	case WM_NCDESTROY:
		Unfocused(window);
		self->m_Window = NULL;
		RemoveWindowSubclass(window, &TextField::Procedure, id);
		break;
	default:
		break;
	}
	return DefSubclassProc(window, message, wParam, lParam);
}

} // namespace ESMiniView
