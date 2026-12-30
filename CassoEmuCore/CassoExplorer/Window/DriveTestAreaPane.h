#pragma once

#include "Pch.h"

#include "CassoExplorer/Window/DriveTestFormPane.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestAreaPane
//
//  A page that runs a test, in three areas with a rule between them. The
//  settings are at the top. The results are in the middle and are the only
//  area that normally scrolls: a row with the state at the left and the time at
//  the right, then the page's controls. The action bar is at the bottom of the
//  pane: a note or the buttons that follow a finished test at the left, and one
//  button at the right that starts the test and, while it runs, stops it.
//
//  CreateControls and PlaceControls are for the results. GetPanel is the panel
//  of the area being created or placed, so a page makes its settings in the
//  same way. Tab visits the settings, the link to the help page, the results, then
//  the action bar.
//
////////////////////////////////////////////////////////////////////////////////

class DriveTestAreaPane : public DriveTestFormPane
{
public:
    explicit DriveTestAreaPane (IDriveTestHost & host);

    static constexpr int              kSettingLabelDip = 192;
    static constexpr int              kActionWidthDip  = 96;
    static constexpr int              kBarPaddingDip   = 12;
    static constexpr int              kTimeWidthDip    = 260;
    static constexpr int              kRuleHeightDip   = 1;
    static constexpr int              kDotGapDip       = 8;
    static constexpr int              kIntroGapDip     = 16;
    static constexpr const wchar_t  * kErasesNote      = L"Erases the disk in the drive";

    void  Tick (int64_t nowMs) override;

    //  Places a setting: its label at the left, and the control in the column
    //  beside the labels. A null label leaves the label's place empty. Returns
    //  the top of the next setting.
    int   PlaceSetting (DxuiLabel * label, IDxuiControl & control, int widthPx, int left, int top);

    //  A label whose text wraps, as tall as its text. Returns the top of what
    //  follows it, which is `top` for a label with no text.
    int   PlaceText (DxuiLabel & label, int left, int right, int top, int gapDip = kRowGapDip);

    //  Adds a button to the left of the action bar.
    DxuiButton  * AddFollowUp (const std::wstring & label, bool isPrimary, std::function<void()> onClick);

    DxuiButton       * GetActionButton () const { return m_action; }
    const DxuiLabel  * GetStateLabel   () const { return m_state; }
    DriveHealth        GetHealth       () const { return m_health; }
    const DxuiLabel  * GetTimeLabel    () const { return m_time; }

protected:
    virtual void  CreateSettings () {}
    virtual int   PlaceSettings  (int left, int right, int top) { (void) left; (void) right; return top; }
    virtual bool  HasSettings    () const { return false; }

    //  The row at the top of the results, with a dot for a health other than
    //  untested. A state or a time with no text takes no room.
    void  SetStatus (const std::wstring & state, bool isError, const std::wstring & time, DriveHealth health = DriveHealth::Untested);

    //  Places the controls again after their text changed. While the controls
    //  are being created it does nothing, since a layout follows.
    void  LayoutAgain ();

    //  The button at the right of the action bar, and the note at its left.
    void  SetAction (const std::wstring & label, bool isPrimary, bool isEnabled, std::function<void()> onClick);
    void  SetNote   (const std::wstring & note);

    void            CreatePanels   () override;
    void            RemovePanels   () override;
    void            ShowPanels     (bool isShown) override;
    void            CreateAreas    () override;
    void            LayoutAreas    (const RECT & content, int left, int right) override;
    IDxuiControl  * FindMainButton () const override { return m_action; }

private:
    struct FollowUp
    {
        DxuiButton    * button = nullptr;
        std::wstring    label;
    };

    void  RemoveRule   (DxuiDivider *& rule);
    int   PlaceStatus  (int left, int right, int top);
    int   PlaceActions (int left, int right, int top);

    DxuiScrollPanel        * m_settings     = nullptr;
    DxuiScrollPanel        * m_results      = nullptr;
    DxuiScrollPanel        * m_actions      = nullptr;
    DxuiDivider            * m_settingsRule = nullptr;
    DxuiDivider            * m_actionsRule  = nullptr;
    DxuiStatusDot          * m_stateDot     = nullptr;
    DxuiLabel              * m_state        = nullptr;
    DxuiLabel              * m_time         = nullptr;
    DxuiLabel              * m_note         = nullptr;
    DxuiButton             * m_action       = nullptr;
    DriveHealth              m_health       = DriveHealth::Untested;
    std::wstring             m_actionLabel;
    std::function<void()>    m_onAction;
    std::vector<FollowUp>    m_followUps;
    bool                     m_isCreating   = false;
};
