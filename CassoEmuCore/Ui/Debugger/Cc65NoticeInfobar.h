#pragma once

#include "Ui/Debugger/ICc65NoticePrefs.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Cc65NoticeInfobar
//
//  The infobar across the top of the debugger window for a cc65 debug file
//  that has C symbols. It has the notice text, a "Don't show again" button,
//  and a close button. A file's full path identifies it, and each path gets
//  the infobar once, unless the user turned the infobar off.
//
//  The text and the buttons are separate controls in the window's tree, so the
//  buttons are in the window's tab order while the infobar is up and out of it
//  otherwise. The window passes the mouse to RouteMouse, which passes it to the
//  button under the pointer.
//
////////////////////////////////////////////////////////////////////////////////

class Cc65NoticeInfobar
{
public:
    using ChangedFn = std::function<void()>;

    Cc65NoticeInfobar (DxuiPanel & parent, ChangedFn onChanged);

    static bool  ShouldShow (ICc65NoticePrefs & prefs, const std::string & fullPath);

    //  The Options setting: shown turns the infobar back on, and forgets the
    //  files it was shown for so it shows again for them; not shown turns it
    //  off for every file.
    static void  SetNoticeShown (ICc65NoticePrefs & prefs, bool isShown);

    bool           Apply            (ICc65NoticePrefs * prefs, const std::wstring & debugFilePath, bool hasCSymbols);
    int            Place            (const RECT & area, const DxuiDpiScaler & scaler);
    bool           IsShown          () const;
    bool           OwnsControl      (const IDxuiControl * control) const;
    bool           RouteMouse       (const DxuiMouseEvent & ev);

    //  The button under a point while the infobar is up; null for none.
    DxuiButton   * GetButtonAt      (POINT atDip) const;
    DxuiInfoBar  * GetBar           () const { return m_bar; }
    DxuiButton   * GetHideButton    () const { return m_hideButton; }
    DxuiButton   * GetCloseButton   () const { return m_closeButton; }

private:
    static constexpr float  kButtonHeightDip = 26.0f;
    static constexpr float  kHideWidthDip    = 124.0f;
    static constexpr float  kCloseWidthDip   = 26.0f;
    static constexpr float  kGapDip          = 8.0f;
    static constexpr float  kEdgeDip         = 10.0f;
    static constexpr float  kBandPadDip      = 4.0f;

    void  Show                  (const std::wstring & fileName);
    void  Hide                  ();
    void  OnHideForeverClicked  ();
    void  OnCloseClicked        ();

    DxuiInfoBar       * m_bar         = nullptr;
    DxuiButton        * m_hideButton  = nullptr;
    DxuiButton        * m_closeButton = nullptr;
    ICc65NoticePrefs  * m_prefs       = nullptr;
    std::wstring        m_path;
    ChangedFn           m_onChanged;
};
