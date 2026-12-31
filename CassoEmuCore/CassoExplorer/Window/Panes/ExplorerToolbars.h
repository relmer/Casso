#pragma once

#include "Pch.h"

#include "CassoExplorer/CassoExplorerCommands.h"

struct ExplorerContext;





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerToolbars
//
//  The window's bars: the navigation toolbar, with the address and search
//  boxes in its free span; Explorer's command bar, with buttons for the
//  location and the Sort, Group by and View drop-downs; and the hidden menu
//  bar. The window routes pointer events over the bars here, with their
//  tooltip, which is muted after a click.
//
////////////////////////////////////////////////////////////////////////////////

class ExplorerToolbars
{
public:
    explicit ExplorerToolbars (ExplorerContext & context);

    //  Explorer's navigation glyphs are smaller than Casso's toolbar icons:
    //  15 pixels of ink at 120 DPI.
    static constexpr float  kNavIconDip              = 12.0f;

    //  File Explorer's command bar, measured at 125%: buttons 48 dip apart
    //  center to center, label cap height 11 px against the chrome font's 13,
    //  and its 20-unit Fluent icons drawn one unit to the dip -- the scissors
    //  are 20 pixels tall. A 20 dip square, 12 dip either side and the
    //  toolbar's 4 dip gap keep the 48.
    static constexpr float  kCommandBarIconDip       = 20.0f;
    static constexpr float  kCommandBarLabeledDip    = 10.0f;   // a labeled button's pad before its icon, measured at 150%
    static constexpr float  kCommandBarDropDip       = 0.67f;   // Explorer's buttons sit a pixel below the bar's middle at 150%
    static constexpr float  kCommandBarLabelDip      = 12.0f;

    void                  CreateNavBar           ();
    void                  CreateMenuBar          ();
    void                  CreateCommandBar       ();
    void                  Create                 ();
    void                  Configure              ();
    bool                  IsCreated              () const { return m_menuBar != nullptr; }
    void                  ApplyTheme             (const DxuiTheme & theme);
    void                  PlanForWidth           (int widthPx);
    void                  Layout                 (const RECT & commandBand, const RECT & navBand);
    void                  SetHidden              (bool hidden) { m_toolbar->SetVisible (!hidden); m_commandBar->SetVisible (!hidden); }
    RECT                  GetFreeRect            () const { return m_toolbar->GetFreeRect(); }
    void                  UpdateCommandBar       ();
    void                  SetCommandBarDropDowns ();
    void                  ShowViewOnButton       ();
    void                  CloseMenus             ();
    bool                  RouteToolbarMouse      (DxuiToolbar & toolbar, const DxuiMouseEvent & ev);
    bool                  HandleBarMouse         (DxuiToolbar & bar, const DxuiMouseEvent & ev);
    bool                  TryMenuBarKey          (const DxuiKeyEvent & ev, bool & outHandled);
    bool                  IsMenuOpen             () const;

    //  The bars, for keyboard focus on their buttons.
    DxuiToolbar &  GetNavToolbar () const { return *m_toolbar; }
    DxuiToolbar &  GetCommandBar () const { return *m_commandBar; }

private:
    DxuiToolbar  * CreateBar          ();
    static int     GetHistoryButtonAt (const DxuiToolbar & toolbar, POINT point, RECT & outAnchor);

    ExplorerContext  & m_context;
    DxuiToolbar      * m_toolbar    = nullptr;
    DxuiToolbar      * m_commandBar = nullptr;
    DxuiMenuBar      * m_menuBar    = nullptr;

    //  A button clicked has no tip until the pointer moves off it, so no tip
    //  is drawn over the menu it opened, as in Explorer's command bar.
    bool                   m_tipMuted    = false;
    RECT                   m_tipMuteRect = {};

    //  The Back or Forward button a right press is on, whose list opens on
    //  the release, or 0.
    int                    m_historyPress = 0;

    void                                    SetCommandBarEntries ();
    std::vector<DxuiToolbar::Entry>         GetCommandBarEntries (CassoExplorerCommands::CommandBarExtra extra) const;
    void                                    SetCommandBarSvgs    ();
    DxuiPopupMenuItem                       GetShowSubmenu       ();

    //  The location's buttons on the command bar, if any.
    CassoExplorerCommands::CommandBarExtra  m_commandBarExtra = CassoExplorerCommands::CommandBarExtra::None;
};