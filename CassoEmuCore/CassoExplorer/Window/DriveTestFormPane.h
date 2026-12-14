#pragma once

#include "Pch.h"

#include "CassoExplorer/Window/IDriveTestHost.h"
#include "CassoExplorer/Window/IDriveTestPane.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestFormPane
//
//  The part of a page of labels, text boxes, drop-downs, and buttons that
//  the computer, drive, and run pages have in common: a scroll panel for the
//  controls, and a walk through the controls that take focus. A page
//  creates its controls in CreateControls and places them in PlaceControls,
//  and Rebuild creates them again after its data changes. Enter and Space
//  press a focused button, and the arrow keys move between the buttons of a
//  row.
//
////////////////////////////////////////////////////////////////////////////////

class DriveTestFormPane : public IDriveTestPane
{
public:
    explicit DriveTestFormPane (IDriveTestHost & host);
    ~DriveTestFormPane() override;

    static constexpr int    kPaddingDip       = 16;
    static constexpr int    kSectionGapDip    = 24;
    static constexpr int    kRowGapDip        = 8;
    static constexpr int    kRowHeightDip     = 28;
    static constexpr int    kHeadingHeightDip = 24;
    static constexpr int    kCaptionWidthDip  = 120;
    static constexpr int    kPageWidthDip     = 720;
    static constexpr float  kHeadingFontDip   = 15.0f;

    //  Creates the page's panel in the host, hidden.
    void            Create             ();
    void            Layout             (const RECT & content) override;
    void            Hide               () override;
    bool            IsShowing          () const override { return m_isVisible; }
    void            HandleFocusEntered (bool forward) override;
    bool            HandleTabKey       (const DxuiKeyEvent & ev) override;
    bool            HandleKey          (const DxuiKeyEvent & ev) override;
    IDxuiControl  * GetFocusedControl  () const override;
    void            ClearFocus         () override;
    void            FocusAtPoint       (POINT point) override;
    void            ApplyPending       () override;

protected:
    virtual void  CreateControls () = 0;
    virtual void  PlaceControls  (int left, int right, int top) = 0;

    //  Drops every control and creates them again, visible. RequestRebuild
    //  does it at the next ApplyPending, for a change made in a control's
    //  handler.
    void  Rebuild        ();
    void  RequestRebuild ();

    void  AddStop     (IDxuiControl & control);
    void  FocusAt     (int index);
    int   GetNextStop (int from, bool backward) const;

    DxuiLabel  * CreateLabel   (const std::wstring & text, DxuiTextRole role = DxuiTextRole::Body);
    DxuiLabel  * CreateHeading (const std::wstring & text);

    int  ToPx (int dip) const;

    IDriveTestHost  & m_host;
    DxuiScrollPanel * m_panel     = nullptr;
    RECT              m_content   = {};
    bool              m_isVisible = false;

private:
    void         CreatePanel ();
    static bool  IsUsable    (const IDxuiControl & control);

    std::vector<IDxuiControl *>  m_stops;
    int                          m_focused          = -1;
    bool                         m_isRebuildPending = false;
};
