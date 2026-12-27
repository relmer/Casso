#pragma once

#include "Pch.h"

#include "Shell/Input/AltEscapeFilter.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Win32AltEscapeHook
//
//  A low-level keyboard hook that posts Alt+Escape to a window as ordinary key
//  messages in place of the window switch Windows does for it. Every other
//  key passes through. The hook is on a thread that does nothing else, since
//  Windows delays every key on the computer until the hook returns.
//
////////////////////////////////////////////////////////////////////////////////

class Win32AltEscapeHook
{
public:
    Win32AltEscapeHook () = default;
    ~Win32AltEscapeHook ();

    Win32AltEscapeHook (const Win32AltEscapeHook &)             = delete;
    Win32AltEscapeHook & operator= (const Win32AltEscapeHook &) = delete;

    // Start does nothing while the hook is on, and Stop nothing while it is
    // off.
    void  Start (HWND window);
    void  Stop  ();

private:
    static LRESULT CALLBACK  KeyboardProc (int code, WPARAM wp, LPARAM lp);

    void  Run     (HANDLE ready);
    bool  OnEvent (const KBDLLHOOKSTRUCT & key);

    static thread_local Win32AltEscapeHook  * s_current;

    HWND             m_window = nullptr;
    AltEscapeFilter  m_filter;
    std::thread      m_thread;
};
