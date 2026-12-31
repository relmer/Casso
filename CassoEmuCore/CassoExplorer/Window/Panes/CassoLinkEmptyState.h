#pragma once

#include "Pch.h"

#include "CassoExplorer/Model/CatalogModel.h"
#include "CassoExplorer/Model/Location.h"

struct ExplorerContext;
class  CassoLinkConnectPicture;
class  MarkdownPane;





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkEmptyState
//
//  The CassoLink folder with no connections. A short description of
//  CassoLink, a picture of an Apple connecting to a PC, a pulsing button to
//  get started, and buttons to take the CassoLink tour and save the
//  CassoLink disk are drawn in the list's place, one under another.
//
////////////////////////////////////////////////////////////////////////////////

class CassoLinkEmptyState
{
public:
    explicit CassoLinkEmptyState (ExplorerContext & context);

    static constexpr int      kButtonCount     = 3;
    static constexpr int      kPaddingDip      = 24;
    static constexpr int      kSectionGapDip   = 20;
    static constexpr int      kPictureGapDip   = 44;    // above the picture
    static constexpr int      kStartGapDip     = 56;    // between Get started and the buttons under it
    static constexpr int      kButtonHeightDip = 32;
    static constexpr int      kButtonGapDip    = 8;
    static constexpr int      kStartHeightDip  = 44;
    static constexpr int      kButtonWidthDip  = 230;   // every button, so the three line up
    static constexpr int      kPageWidthDip    = 760;   // past this, the page is not widened
    static constexpr int64_t  kPulsePeriodMs   = 1800;
    static constexpr float    kPulseLighten    = 0.3f;

    static constexpr const wchar_t *  kStartLabel = L"Get started";
    static constexpr const wchar_t *  kTourLabel  = L"Take the CassoLink tour";
    static constexpr const wchar_t *  kSaveLabel  = L"Save CassoLink disk image...";
    static constexpr const char    *  kAbout      = "CassoLink lets you connect your PC to your Apple computer and transfer files or whole disks between "
                                                    "them. CassoLink can connect to the computer over a serial null-modem cable, an Ethernet "
                                                    "cable, a Wi-Fi modem, or an audio cable.";

    //  Whether the location is the CassoLink folder and none of its rows is a
    //  connection.
    static bool  IsEmptyCassoLink (const Location & location, const std::vector<CatalogRow> & rows);

    //  How far the Get started fill is lightened toward white, from 0 through
    //  kPulseLighten, at a time since the empty state appeared.
    static float  GetStartLighten (int64_t elapsedMs);

    void  Create      ();
    void  Layout      (const RECT & rect);
    void  SetVisible  (bool visible);
    bool  IsVisible   () const { return m_isVisible; }

    //  Moves the picture's dots and the Get started pulse to `nowMs`. Returns
    //  true while the empty state is visible, so the window paints again.
    bool  Tick        (int64_t nowMs);

    //  The buttons are stops of their own inside the list pane. A Tab into
    //  the pane starts at the first button, or the last for Shift+Tab, and
    //  Tab moves between them until the walk passes the end. Enter and Space
    //  click the focused button, and the arrow keys move between them.
    void  HandleFocusEntered (bool forward);
    bool  HandleTabKey       (const DxuiKeyEvent & ev);
    bool  HandleKey          (const DxuiKeyEvent & ev);
    int   GetFocusedButton   () const { return m_focusedButton; }

    //  The button Tab or Shift+Tab moves to from `focused`, or -1 past the
    //  first or last.
    static int  GetTabButton (int focused, bool backward);

private:
    void  OpenLink    (const std::string & url);
    void  FocusButton (int index);

    void  LayoutCentered (DxuiButton * button, int centerX, int top, int widthPx, int heightPx);

    ExplorerContext          & m_context;
    MarkdownPane             * m_page          = nullptr;
    CassoLinkConnectPicture  * m_picture       = nullptr;
    DxuiButton               * m_start         = nullptr;
    DxuiButton               * m_tour          = nullptr;
    DxuiButton               * m_save          = nullptr;
    RECT                       m_rect          = {};
    int64_t                    m_shownMs       = -1;   // when the empty state appeared; -1 until the next tick
    int                        m_focusedButton = -1;   // 0 Get started, 1 the tour, 2 Save; -1 for none
    bool                       m_isVisible     = false;
};
