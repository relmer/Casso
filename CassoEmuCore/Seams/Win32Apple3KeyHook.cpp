#include "Pch.h"

#include "Core/ThreadName.h"
#include "Seams/Win32Apple3KeyHook.h"





// The bits of a key message's lParam past the repeat count.
static constexpr int     s_kScanCodeShift    = 16;
static constexpr LPARAM  s_kAltContextBit    = 0x20000000;
static constexpr LPARAM  s_kPreviousDownBit  = 0x40000000;
static constexpr LPARAM  s_kReleasedBit      = 0x80000000;

thread_local Win32Apple3KeyHook  * Win32Apple3KeyHook::s_current = nullptr;





////////////////////////////////////////////////////////////////////////////////
//
//  Win32Apple3KeyHook::~Win32Apple3KeyHook
//
////////////////////////////////////////////////////////////////////////////////

Win32Apple3KeyHook::~Win32Apple3KeyHook()
{
    Stop();
}





////////////////////////////////////////////////////////////////////////////////
//
//  Win32Apple3KeyHook::Start
//
//  Returns once the thread has a message queue, so a Stop right after it has
//  somewhere to post the quit.
//
////////////////////////////////////////////////////////////////////////////////

void Win32Apple3KeyHook::Start (HWND window, const Apple3KeyFilter::TakenKeys & taken)
{
    HRESULT  hr    = S_OK;
    HANDLE   ready = nullptr;



    BAIL_OUT_IF (m_thread.joinable() && m_window == window && m_taken == taken, S_OK);

    Stop();

    ready = CreateEventW (nullptr, TRUE, FALSE, nullptr);
    CWRA (ready);

    m_window = window;
    m_taken  = taken;
    m_filter = Apple3KeyFilter (taken);
    m_thread = std::thread ([this, ready] { Run (ready); });

    WaitForSingleObject (ready, INFINITE);

Error:
    if (ready != nullptr)
    {
        CloseHandle (ready);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Win32Apple3KeyHook::Stop
//
////////////////////////////////////////////////////////////////////////////////

void Win32Apple3KeyHook::Stop()
{
    if (m_thread.joinable())
    {
        PostThreadMessageW (GetThreadId (m_thread.native_handle()), WM_QUIT, 0, 0);
        m_thread.join();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Win32Apple3KeyHook::Run
//
//  The hook's thread. Windows calls the hook from inside GetMessage.
//
////////////////////////////////////////////////////////////////////////////////

void Win32Apple3KeyHook::Run (HANDLE ready)
{
    HRESULT  hr       = S_OK;
    HHOOK    hook     = nullptr;
    MSG      msg      = {};
    BOOL     hasQueue = FALSE;



    ThreadName::Set (L"Casso Apple /// keys");

    // The first peek makes the thread's message queue.
    hasQueue = PeekMessageW (&msg, nullptr, WM_USER, WM_USER, PM_NOREMOVE);
    IGNORE_RETURN_VALUE (hasQueue, FALSE);
    SetEvent (ready);

    s_current = this;

    hook = SetWindowsHookExW (WH_KEYBOARD_LL, &Win32Apple3KeyHook::KeyboardProc, GetModuleHandleW (nullptr), 0);
    CWRA (hook);

    while (GetMessageW (&msg, nullptr, 0, 0) > 0)
    {
        DispatchMessageW (&msg);
    }

Error:
    if (hook != nullptr)
    {
        UnhookWindowsHookEx (hook);
    }

    s_current = nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Win32Apple3KeyHook::KeyboardProc
//
////////////////////////////////////////////////////////////////////////////////

LRESULT CALLBACK Win32Apple3KeyHook::KeyboardProc (int code, WPARAM wp, LPARAM lp)
{
    if (code == HC_ACTION && s_current != nullptr && s_current->OnEvent (*reinterpret_cast<const KBDLLHOOKSTRUCT *> (lp)))
    {
        return 1;
    }

    return CallNextHookEx (nullptr, code, wp, lp);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Win32Apple3KeyHook::OnEvent
//
//  True when the key was posted to the window, which ends Windows' handling
//  of it.
//  A press counts only with the window in front, since the focus can go
//  elsewhere a moment before the hook is taken off.
//
////////////////////////////////////////////////////////////////////////////////

bool Win32Apple3KeyHook::OnEvent (const KBDLLHOOKSTRUCT & key)
{
    bool                      isUp    = (key.flags & LLKHF_UP) != 0;
    bool                      isAlt   = (key.flags & LLKHF_ALTDOWN) != 0;
    bool                      isCtrl  = (GetAsyncKeyState (VK_CONTROL) & 0x8000) != 0;
    bool                      isFront = GetForegroundWindow() == m_window;
    Apple3KeyFilter::AltKeys  alts    = { (GetAsyncKeyState (VK_LMENU) & 0x8000) != 0, (GetAsyncKeyState (VK_RMENU) & 0x8000) != 0 };
    Apple3KeyFilter::Action   action  = m_filter.OnKey (key.vkCode, !isUp, alts, isCtrl, isFront);
    LPARAM                    lParam  = 1 | ((LPARAM) key.scanCode << s_kScanCodeShift) | (isAlt ? s_kAltContextBit : 0);
    UINT                      message = 0;



    switch (action)
    {
    case Apple3KeyFilter::Action::Press:
        message = isAlt ? WM_SYSKEYDOWN : WM_KEYDOWN;
        break;

    case Apple3KeyFilter::Action::Repeat:
        message = isAlt ? WM_SYSKEYDOWN : WM_KEYDOWN;
        lParam |= s_kPreviousDownBit;
        break;

    case Apple3KeyFilter::Action::Release:
        message = isAlt ? WM_SYSKEYUP : WM_KEYUP;
        lParam |= s_kPreviousDownBit | s_kReleasedBit;
        break;

    case Apple3KeyFilter::Action::Pass:
        return false;
    }

    PostMessageW (m_window, message, key.vkCode, lParam);

    return true;
}
