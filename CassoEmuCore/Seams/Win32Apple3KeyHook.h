#pragma once

#include "Pch.h"

#include "Shell/Input/Apple3KeyFilter.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Win32Apple3KeyHook
//
//  A low-level keyboard hook that posts the keys Apple3KeyFilter picks out to
//  a window as ordinary key messages, in place of what Windows does for them.
//  Every other key passes through. The hook is on a thread that does nothing
//  else, since Windows delays every key on the computer until the hook
//  returns. A posted key doesn't change the key state GetKeyState returns.
//
////////////////////////////////////////////////////////////////////////////////

class Win32Apple3KeyHook
{
public:
    Win32Apple3KeyHook () = default;
    ~Win32Apple3KeyHook ();

    Win32Apple3KeyHook (const Win32Apple3KeyHook &)             = delete;
    Win32Apple3KeyHook & operator= (const Win32Apple3KeyHook &) = delete;

    // Start with the keys the hook is already on for does nothing, and nor does
    // Stop while it is off.
    void  Start (HWND window, const Apple3KeyFilter::TakenKeys & taken);
    void  Stop  ();

private:
    static LRESULT CALLBACK  KeyboardProc (int code, WPARAM wp, LPARAM lp);

    void  Run     (HANDLE ready);
    bool  OnEvent (const KBDLLHOOKSTRUCT & key);

    static thread_local Win32Apple3KeyHook  * s_current;

    HWND                        m_window = nullptr;
    Apple3KeyFilter::TakenKeys  m_taken;
    Apple3KeyFilter             m_filter;
    std::thread                 m_thread;
};
