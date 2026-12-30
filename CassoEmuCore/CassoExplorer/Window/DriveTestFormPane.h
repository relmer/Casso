#pragma once

#include "Pch.h"

#include "CassoExplorer/Model/DriveTestTreeModel.h"
#include "CassoExplorer/Window/DriveTestHeader.h"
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
//  A page with a header makes it with CreateHeader and places it with
//  PlaceHeader. F2, or the header's pencil, renames the label in place:
//  Enter ends the rename with the new label, and Escape ends it with the old
//  one. The keyboard moving off the text box also ends it with the new
//  label.
//
////////////////////////////////////////////////////////////////////////////////

class DriveTestFormPane : public IDriveTestPane
{
public:
    explicit DriveTestFormPane (IDriveTestHost & host);
    ~DriveTestFormPane() override;

    static constexpr int    kPaddingDip       = 24;
    static constexpr int    kSectionGapDip    = 24;
    static constexpr int    kRowGapDip        = 8;
    static constexpr int    kRowHeightDip     = 32;
    static constexpr int    kLabelHeightDip   = 20;
    static constexpr int    kHeadingHeightDip = 24;
    static constexpr int    kCaptionWidthDip  = 120;
    static constexpr int    kPageWidthDip     = 720;
    static constexpr float  kHeadingFontDip   = 15.0f;
    static constexpr float  kSectionFontDip   = 13.0f;
    static constexpr float  kColumnFontDip    = 12.0f;
    static constexpr float  kButtonFontDip    = 13.0f;
    static constexpr float  kAverageEm        = 0.6f;
    static constexpr int    kButtonPadDip     = 16;
    static constexpr int    kHelpInsetDip     = 6;
    static constexpr int    kHelpHeightDip    = 24;
    static constexpr int    kOutlineGapDip    = 8;

    static constexpr const wchar_t  * kHelpLinkText = L"How this test works";

    //  Opens the help page at the section for a test. A page with no such
    //  function has no link to it.
    using HelpFn = std::function<void (const std::string & section)>;

    void  SetOnHelp       (HelpFn fn) { m_onHelp = std::move (fn); }

    //  The part of the link that is in view; empty for none.
    RECT  GetHelpLinkRect () const;

    //  Creates the page's panel in the host, hidden.
    void            Create             ();
    void            Layout             (const RECT & content) override;
    void            Hide               () override;
    bool            IsShowing          () const override { return m_isVisible; }
    void            HandleFocusEntered (bool forward) override;
    void            FocusOnOpen        () override;
    bool            HandleTabKey       (const DxuiKeyEvent & ev) override;
    bool            HandleKey          (const DxuiKeyEvent & ev) override;
    IDxuiControl  * GetFocusedControl  () const override;
    void            ClearFocus         () override;
    void            FocusAtPoint       (POINT point) override;
    void            ApplyPending       () override;
    void            Tick               (int64_t nowMs) override;
    bool            BeginRename        () override;
    bool            IsEditing          () const override;
    bool            HasMotion          () const override;

    //  What a page and its views make their controls with. A control is made in
    //  the panel GetPanel returns.
    IDriveTestHost   & GetHost  () { return m_host; }
    DxuiScrollPanel  & GetPanel () { return *m_panel; }

    //  A control that Tab visits, in the order added.
    void  AddStop (IDxuiControl & control);

    DxuiLabel  * CreateLabel   (const std::wstring & text, DxuiTextRole role = DxuiTextRole::Body);
    DxuiLabel  * CreateHeading (const std::wstring & text);

    //  A section's heading and a table's column heading: secondary text.
    DxuiLabel  * CreateSectionHeading (const std::wstring & text);
    DxuiLabel  * CreateColumnHeading  (const std::wstring & text);

    //  A status dot, whose color is the theme's color for a health.
    DxuiStatusDot  * CreateHealthDot (DriveHealth health);

    //  The width of a button's label in pixels, and of the button with its
    //  padding.
    int  GetButtonWidthPx (const std::wstring & label) const;

    //  A label's height with its text wrapped to `widthPx`.
    int  GetTextHeightPx (const DxuiLabel & label, int widthPx) const;

    int  ToPx (int dip) const;

    //  The part of a rectangle of the page that is in view.
    RECT  ClipToPanel (const RECT & rect) const;

    //  The lines of a label's text; 0 for no text.
    static int  GetLineCount (const DxuiLabel & label);

protected:
    virtual void  CreateControls () = 0;
    virtual void  PlaceControls  (int left, int right, int top) = 0;

    //  The page's panels: one, or more for a page with areas. CreateAreas fills
    //  them, and LayoutAreas places the controls in the column from `left` to
    //  `right` and lays the panels out in `content`.
    virtual void  CreatePanels ();
    virtual void  RemovePanels ();
    virtual void  ShowPanels   (bool isShown);
    virtual void  CreateAreas  ();
    virtual void  LayoutAreas  (const RECT & content, int left, int right);

    //  The stop that has the focus after a rebuild deleted the one that had it.
    virtual IDxuiControl  * FindMainButton () const;

    //  The stop that a rebuild was requested for, which has the focus after it
    //  instead, or null.
    virtual IDxuiControl  * TakeFocusTarget () { return nullptr; }

    //  Drops every control and creates them again, visible. RequestRebuild
    //  does it at the next ApplyPending, for a change made in a control's
    //  handler.
    void  Rebuild        ();
    void  RequestRebuild ();

    DxuiScrollPanel  * AddPanel    ();
    void               RemovePanel (DxuiScrollPanel *& panel);

    void  FocusAt     (int index, bool isRevealed = true);
    int   GetNextStop (int from, bool backward) const;

    //  Moves the focus off a control that was hidden or disabled, to the next
    //  stop, or the one before it.
    void  LeaveUnusableStop ();

    //  Makes the page's header and adds its controls to the walk. PlaceHeader
    //  returns the top of what follows it. A rename ends by calling
    //  `onRename` with the new label.
    void  CreateHeader (const DriveHeaderModel & model, DriveTestHeader::RenameFn onRename, DriveTestHeader::ActionFn onLink);
    int   PlaceHeader  (int left, int right, int top);

    //  Makes the link to a section of the help page, which isn't a Tab stop
    //  until it is added. Nothing is made for an empty section. PlaceHelpLink
    //  returns the top of what follows it.
    void  CreateHelpLink (const std::string & section);
    int   PlaceHelpLink  (int left, int top);

    IDriveTestHost                    & m_host;
    std::unique_ptr<DriveTestHeader>    m_header;
    DxuiScrollPanel                   * m_panel     = nullptr;
    DxuiButton                        * m_helpLink  = nullptr;
    RECT                                m_content   = {};
    bool                                m_isVisible = false;

private:
    void         EndRename    (bool isCommitted);
    int          FindStop     (const IDxuiControl * control) const;
    void         RestoreFocus (int index, const std::string & kind);
    static bool  IsUsable     (const IDxuiControl & control);

    HelpFn                       m_onHelp;
    std::vector<IDxuiControl *>  m_stops;
    int                          m_focused          = -1;
    bool                         m_isRebuildPending = false;
};
