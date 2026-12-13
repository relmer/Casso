#pragma once

#include "Pch.h"

#include "CassoExplorer/Window/DriveTestPage.h"
#include "CassoExplorer/Window/IDriveTestHost.h"

struct ExplorerContext;





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestWindow
//
//  A window with the drive test of one CassoLink connection. Its close
//  button hides it, so a test that is running goes on. Tab moves
//  through the page's controls and wraps from the last to the first;
//  Escape hides the window. For kAnimateMs after each input or change, a
//  timer ticks the controls, so a picker's selection slides to its choice.
//
////////////////////////////////////////////////////////////////////////////////

class DriveTestWindow : public DxuiWindow
{
public:
    static constexpr int   kWidthDip  = 720;
    static constexpr int   kHeightDip = 760;
    static constexpr UINT  kFrameMs   = 16;
    static constexpr int   kAnimateMs = 500;

    DriveTestWindow (ExplorerContext & context, const std::string & link);
    ~DriveTestWindow() override;

    //  The window for `link`, created over `owner` and hidden.
    static std::unique_ptr<DriveTestWindow>  Open (ExplorerContext & context, HWND owner, const std::string & link);

    //  Puts the window on screen in front, with the drive picker set to
    //  `drive` when it is above 0.
    void  ShowFor (int drive);

    DriveTestPage  & GetPage () { return m_page; }

    void  Layout  (const RECT & boundsPx, const DxuiDpiScaler & scaler) override;
    bool  OnKey   (const DxuiKeyEvent & ev) override;
    bool  OnMouse (const DxuiMouseEvent & ev) override;

protected:
    void  OnCreate        () override;
    void  OnWindowDestroy () override;

private:
    static constexpr UINT_PTR  kTickTimerId = 1;

    void                   Animate     ();
    static void  CALLBACK  OnTickTimer (HWND hwnd, UINT message, UINT_PTR timerId, DWORD nowMs);

    class Host : public IDriveTestHost
    {
    public:
        explicit Host (DriveTestWindow & window) : m_window (window) {}

        HWND                    GetHwnd       () const override { return m_window.GetHwnd(); }
        DxuiPanel             & GetChildPanel ()       override { return m_window; }
        DxuiHwndSource        * GetPopupHost  () const override { return m_window.GetPopupHost(); }
        const DxuiDpiScaler   & GetScaler     () const override { return *m_window.GetScaler(); }
        void                    Invalidate    ()       override { m_window.Animate(); m_window.Invalidate(); }

    private:
        DriveTestWindow  & m_window;
    };

    ExplorerContext  & m_context;
    std::string        m_link;
    uint64_t           m_animateUntilMs = 0;
    bool               m_isTicking      = false;
    Host               m_host           { *this };
    DriveTestPage      m_page;
};
