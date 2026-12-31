#pragma once

#include "Pch.h"

#include "CassoExplorer/Model/DrivePageModel.h"
#include "CassoExplorer/Window/DriveCheckGraphView.h"
#include "CassoExplorer/Window/DriveTestFormPane.h"
#include "CassoExplorer/Window/DriveTestServices.h"
#include "CassoExplorer/Window/DriveTestTile.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DrivePage
//
//
//  The page of one drive: a header with its label, which is renamed in place,
//  its kind, where it is attached, the date of its last test, and a badge
//  that indicates whether it is verified. A drive with a verdict from the runs
//  on more than one disk has the verdict under the header, and one that is not
//  verified has a line there for each result that it needs. Under those is a
//  tile for each check, with the reason for a result that isn't good and a
//  Retest button. Then the tests are in two groups: the ones that test the
//  drive, and the ones that test the disk in it. Each group has a row of the
//  tests that erase the disk and a row of the ones that only read it.
//  Above the tiles is the verdict: a card with the state of the drive as a
//  heading, what the tests found, the next step, and the steps that verify
//  the drive, each with the button that runs its test.
//  A button calls the action handler the window set. A tile calls the history
//  handler, and Retest the retest handler, at the next ApplyPending, since the
//  window may rebuild the page. A 3.5-inch drive has the header and a note that
//  no tests are available. Tab visits the header's pencil, the verdict's
//  buttons, each tile with a run and its button, and each enabled button.
//
////////////////////////////////////////////////////////////////////////////////

class DrivePage : public DriveTestFormPane
{
public:
    using ActionFn = std::function<void (DriveAction action)>;
    using CheckFn  = std::function<void (DriveCheck check)>;

    DrivePage (IDriveTestHost & host, DriveTestServices & services);

    static constexpr int              kTileGapDip   = 12;
    static constexpr int              kButtonGapDip = 8;
    static constexpr int              kTileColumns  = 2;
    static constexpr const wchar_t  * kRetestText   = L"Retest";
    static constexpr const wchar_t  * kRunText      = L"Run";
    static constexpr const wchar_t  * kErasesText   = L"These tests are destructive, use a scratch disk:";
    static constexpr const wchar_t  * kReadsText    = L"Non-destructive, read-only tests:";
    static constexpr int              kRowLabelHeightDip = 24;

    void  SetOnAction  (ActionFn fn) { m_onAction  = std::move (fn); }
    void  SetOnHistory (CheckFn fn)  { m_onHistory = std::move (fn); }
    void  SetOnRetest  (CheckFn fn)  { m_onRetest  = std::move (fn); }

    //  The page of the drive, built from the catalog and made visible.
    void  Open (const std::string & driveId);

    //  Rebuilt from the catalog when it is showing.
    void  Refresh      ();
    void  ApplyPending () override;

    const std::string     & GetDriveId () const { return m_driveId; }
    const DrivePageModel  & GetModel   () const { return m_model; }

    void  Rename (const std::wstring & label);

    //  Opens the checklist of the drive; null when no verdict is about it.
    DxuiButton  * GetCauseButton () const { return m_verdict.cause; }

    //  Scrolls to the buttons that start tests, or to the top.
    void  ShowTests         (bool isShown);

    //  The parts of the page in view: its header and tiles, every button that
    //  starts a test, and the buttons that test the drive.
    RECT  GetSummaryRect    () const;
    RECT  GetTestsRect      () const;
    RECT  GetDriveTestsRect () const;

protected:
    void  CreateControls () override;
    void  PlaceControls  (int left, int right, int top) override;

private:
    //  A tile and what is on it. A part that the check doesn't have is null.
    struct Tile
    {
        DriveTestTile        * card        = nullptr;
        DxuiLabel            * reason      = nullptr;
        DxuiLabel            * next        = nullptr;
        DxuiLabel            * note        = nullptr;
        DxuiButton           * retest      = nullptr;
        DriveCheckGraphView  * graph       = nullptr;
        int                    graphH      = 0;
        bool                   isTextFirst = false;
        std::wstring           buttonText;
    };

    //  A step that verifies the drive. A step that passed has no button.
    struct StepRow
    {
        DxuiLabel     * label  = nullptr;
        DxuiButton    * button = nullptr;
        std::wstring    buttonText;
    };

    //  The verdict's card and what is on it. A part with no text is null.
    struct Verdict
    {
        DriveTestTile         * card    = nullptr;
        DxuiLabel             * finding = nullptr;
        DxuiLabel             * advice  = nullptr;
        DxuiButton            * cause   = nullptr;
        DxuiLabel             * verify  = nullptr;
        std::vector<StepRow>    steps;
    };

    struct ButtonRow
    {
        DxuiLabel                  * label = nullptr;
        std::vector<DxuiButton *>    buttons;
        std::vector<std::wstring>    texts;
    };

    struct Group
    {
        DxuiLabel               * heading = nullptr;
        std::vector<ButtonRow>    rows;
    };

    DxuiButton  * CreateActionButton (const DriveActionButton & each);
    Tile          CreateTile         (const DriveCheckTile & each);
    void          CreateVerdict      (const DriveVerdict & verdict);
    StepRow       CreateStep         (const DriveVerifyStep & each);
    Group         CreateGroup        (const std::wstring & heading, DriveButtonGroup kind);
    ButtonRow     CreateRow          (DriveButtonGroup kind, bool isErasing);
    void          RunLater           (const CheckFn & fn, DriveCheck check);
    RECT          GetGroupRect       (const Group & group) const;
    int           PlaceVerdict       (int left, int right, int top);
    int           PlaceTiles         (int left, int right, int top);
    int           PlaceTile          (const Tile & tile, int left, int right, int top, int height);
    int           PlaceGroup         (const Group & group, int left, int right, int top);
    int           PlaceRow           (const ButtonRow & row, int left, int right, int top);

    DriveTestServices       & m_services;
    DrivePageModel            m_model;
    std::string               m_driveId;
    ActionFn                  m_onAction;
    CheckFn                   m_onHistory;
    CheckFn                   m_onRetest;
    std::optional<CauseTopic> m_cause;
    std::function<void()>     m_pending;
    std::vector<Tile>         m_tiles;
    std::vector<Group>        m_groups;
    Verdict                   m_verdict;
    DxuiLabel               * m_noTests      = nullptr;
};
