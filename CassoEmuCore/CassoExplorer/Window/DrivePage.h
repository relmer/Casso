#pragma once

#include "Pch.h"

#include "CassoExplorer/Model/DrivePageModel.h"
#include "CassoExplorer/Window/DriveTestFormPane.h"
#include "CassoExplorer/Window/DriveTestServices.h"
#include "CassoExplorer/Window/DriveTestTile.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DrivePage
//
//  The page of one drive: a header with its label, which is renamed in place,
//  its kind, where it is attached, the date of its last test, and a badge
//  that indicates whether it is verified. Under that are a tile for each check
//  and the single tests as buttons, under the one primary button, Run full
//  suite. A drive with a verdict from the runs on more than one disk has the
//  verdict under the header, and one that is not verified has a line there for
//  each result it lacks. A button calls the action handler the window set, which opens that
//  test or the suite. A 3.5-inch drive has the header and a
//  note that no tests are available, with no tiles or buttons. Tab visits
//  the header's pencil and each enabled button.
//
////////////////////////////////////////////////////////////////////////////////

class DrivePage : public DriveTestFormPane
{
public:
    using ActionFn = std::function<void (DriveAction action)>;

    DrivePage (IDriveTestHost & host, DriveTestServices & services);

    static constexpr int  kTileGapDip     = 12;
    static constexpr int  kButtonGapDip   = 8;
    static constexpr int  kTileColumns    = 2;

    void  SetOnAction (ActionFn fn) { m_onAction = std::move (fn); }

    //  The page of the drive, built from the catalog and made visible.
    void  Open (const std::string & driveId);

    //  Rebuilt from the catalog when it is showing.
    void  Refresh ();

    const std::string     & GetDriveId () const { return m_driveId; }
    const DrivePageModel  & GetModel   () const { return m_model; }

    void  Rename (const std::wstring & label);

protected:
    void  CreateControls () override;
    void  PlaceControls  (int left, int right, int top) override;

private:
    //  A heading and the row of buttons under it.
    struct Group
    {
        DxuiLabel                  * heading = nullptr;
        std::vector<DxuiButton *>    buttons;
        std::vector<std::wstring>    labels;
    };

    DxuiButton  * CreateActionButton (const DriveActionButton & each);
    Group         CreateGroup        (const std::wstring & heading, bool isDiskTests);
    int           PlaceGroup         (const Group & group, int left, int right, int top);

    DriveTestServices             & m_services;
    DrivePageModel                  m_model;
    std::string                     m_driveId;
    ActionFn                        m_onAction;
    std::vector<DriveTestTile *>    m_tiles;
    std::vector<Group>              m_groups;
    DxuiButton                    * m_suiteButton   = nullptr;
    DxuiButton                    * m_quickButton   = nullptr;
    std::wstring                    m_suiteLabel;
    std::wstring                    m_quickLabel;
    DxuiLabel                     * m_noTests       = nullptr;
    DxuiLabel                     * m_missing       = nullptr;
    DxuiLabel                     * m_diagnosis     = nullptr;
};
