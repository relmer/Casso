#pragma once

#include "Pch.h"

#include "CassoExplorer/Model/ComputerPageModel.h"
#include "CassoExplorer/Window/DriveTestFormPane.h"
#include "CassoExplorer/Window/DriveTestServices.h"





////////////////////////////////////////////////////////////////////////////////
//
//  ComputerPage
//
//  The page of one computer: a header with its label, which is renamed in
//  place, its model, its connection, and a link to pick another computer
//  while it is connected. Under that is a line that sums up the health of
//  its drives and a table with a row for each drive position. The row of a
//  built-in drive has the drive's label. Any other position has a drop-down
//  of the drives that fit it, each with its place, and New drive. Under the
//  table is Test all drives, which runs the full suite on each drive in turn.
//  Tab visits the header's pencil and link, each drop-down in order, then
//  that button.
//
////////////////////////////////////////////////////////////////////////////////

class ComputerPage : public DriveTestFormPane
{
public:
    ComputerPage (IDriveTestHost & host, DriveTestServices & services);

    static constexpr int  kPositionWidthDip = 104;
    static constexpr int  kHealthWidthDip   = 96;
    static constexpr int  kLastTestWidthDip = 80;
    static constexpr int  kDriveMinDip      = 140;
    static constexpr int  kDriveMaxDip      = 320;
    static constexpr int  kColumnGapDip     = 12;
    static constexpr int  kDotGapDip        = 8;
    static constexpr int  kColumnHeightDip  = 20;

    //  The drives a cross-check needs.
    static constexpr int  kCrossCheckDrives = 2;

    //  The computer whose drives "Test all drives" runs the full suite on,
    //  as the window sets it up.
    using TestAllFn = std::function<void (const std::string & computerId)>;

    void  SetOnTestAll (TestAllFn fn) { m_onTestAll = std::move (fn); }

    //  The cross-check of the computer's two drives, which is enabled for a
    //  computer that has them.
    void  SetOnCrossCheck (TestAllFn fn) { m_onCrossCheck = std::move (fn); }

    //  The page of the computer, built from the catalog and made visible.
    void  Open (const std::string & computerId);

    //  Rebuilt from the catalog when it is showing.
    void  Refresh ();

    const std::string        & GetComputerId () const { return m_computerId; }
    const ComputerPageModel  & GetModel      () const { return m_model; }

    //  The Drives heading and the table under it, as far as they are in view.
    RECT  GetDriveTableRect () const;

    //  The effect of choosing an entry of a row's drop-down or of the list of
    //  other computers, as the controls' handlers have it.
    void  PickDrive    (size_t rowIndex, int optionIndex);
    void  PickComputer (int optionIndex);
    void  Rename       (const std::wstring & label);

    //  The text as a menu row's label, with each ampersand doubled so it is
    //  not an access key.
    static std::wstring  EscapeAmpersands (const std::wstring & text);

protected:
    void  CreateControls () override;
    void  PlaceControls  (int left, int right, int top) override;

private:
    struct DriveRowControls
    {
        DxuiLabel      * position = nullptr;
        IDxuiControl   * drive    = nullptr;
        DxuiStatusDot  * dot      = nullptr;
        DxuiLabel      * health   = nullptr;
        DxuiLabel      * lastTest = nullptr;
    };

    void  CreateDriveRow     (const ComputerDriveRow & row, size_t index);
    void  CreateTestAll      ();
    void  CreateCrossCheck   ();
    void  ShowComputerMenu   ();
    int   PlaceTableHeadings (int left, int right, int driveWidth, int top);
    void  PlaceRule          (size_t index, int left, int right, int top);

    DriveTestServices                        & m_services;
    ComputerPageModel                          m_model;
    std::string                                m_computerId;
    TestAllFn                                  m_onTestAll;
    TestAllFn                                  m_onCrossCheck;
    DxuiButton                               * m_testAll       = nullptr;
    DxuiButton                               * m_crossCheck    = nullptr;
    DxuiStatusDot                            * m_statusDot     = nullptr;
    DxuiLabel                                * m_statusText    = nullptr;
    DxuiLabel                                * m_drivesHeading = nullptr;
    std::vector<DxuiLabel *>                   m_columns;
    std::vector<DxuiDivider *>                 m_rules;
    std::vector<DriveRowControls>              m_rows;
    std::vector<std::shared_ptr<DxuiCommand>>  m_menuCommands;
};
