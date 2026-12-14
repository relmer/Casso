#pragma once

#include "Pch.h"

#include "CassoExplorer/Model/DrivePageModel.h"
#include "CassoExplorer/Window/DriveTestFormPane.h"
#include "CassoExplorer/Window/DriveTestServices.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DrivePage
//
//  The page of one drive: its label, which is edited in place, its kind,
//  where it is attached, the date of its last test, a tile for each check,
//  whether it is verified, and the commands. A command calls the action
//  handler the window set, which opens that test. A 3.5-inch drive has its
//  kind and a note that no tests are available, with no tiles or commands.
//  Tab visits the label and each enabled command.
//
////////////////////////////////////////////////////////////////////////////////

class DrivePage : public DriveTestFormPane
{
public:
    using ActionFn = std::function<void (DriveAction action)>;

    DrivePage (IDriveTestHost & host, DriveTestServices & services);

    static constexpr int  kLabelWidthDip  = 320;
    static constexpr int  kDotWidthDip    = 20;
    static constexpr int  kTileNameDip    = 160;
    static constexpr int  kTileStatusDip  = 120;
    static constexpr int  kButtonWidthDip = 150;
    static constexpr int  kColumnGapDip   = 8;
    static constexpr int  kMaxLabelLength = 64;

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
    struct InfoRow
    {
        DxuiLabel     * caption = nullptr;
        IDxuiControl  * field   = nullptr;
    };

    struct TileControls
    {
        DxuiLabel  * dot    = nullptr;
        DxuiLabel  * name   = nullptr;
        DxuiLabel  * status = nullptr;
    };

    DriveTestServices        & m_services;
    DrivePageModel             m_model;
    std::string                m_driveId;
    ActionFn                   m_onAction;
    std::vector<InfoRow>       m_info;
    InfoRow                    m_verified;
    std::vector<TileControls>  m_tiles;
    std::vector<DxuiButton *>  m_buttons;
    DxuiLabel                * m_noTests = nullptr;
};
