#pragma once

#include "Pch.h"

#include "CassoExplorer/Model/ComputerPageModel.h"
#include "CassoExplorer/Window/DriveTestFormPane.h"
#include "CassoExplorer/Window/DriveTestServices.h"





////////////////////////////////////////////////////////////////////////////////
//
//  ComputerPage
//
//  The page of one computer: its label, which is edited in place, its model,
//  its connection and last seen time, the computer picker of a connected
//  computer, and a row for each drive position. The row of a built-in drive is
//  its label. Any other position has a drop-down of the drives that fit it, each
//  with its place, and New drive. Tab visits the label, the computer picker,
//  and each drop-down in order.
//
////////////////////////////////////////////////////////////////////////////////

class ComputerPage : public DriveTestFormPane
{
public:
    ComputerPage (IDriveTestHost & host, DriveTestServices & services);

    static constexpr int  kLabelWidthDip    = 320;
    static constexpr int  kPositionWidthDip = 130;
    static constexpr int  kDriveWidthDip    = 280;
    static constexpr int  kKindWidthDip     = 100;
    static constexpr int  kDotWidthDip      = 20;
    static constexpr int  kLastTestWidthDip = 150;
    static constexpr int  kColumnGapDip     = 8;
    static constexpr int  kMaxLabelLength   = 64;

    //  The page of the computer, built from the catalog and made visible.
    void  Open (const std::string & computerId);

    //  Rebuilt from the catalog when it is showing.
    void  Refresh ();

    const std::string        & GetComputerId () const { return m_computerId; }
    const ComputerPageModel  & GetModel      () const { return m_model; }

    //  The effect of choosing an entry of a row's drop-down or of the
    //  computer picker, as the controls' handlers have it.
    void  PickDrive    (size_t rowIndex, int optionIndex);
    void  PickComputer (int optionIndex);
    void  Rename       (const std::wstring & label);

protected:
    void  CreateControls () override;
    void  PlaceControls  (int left, int right, int top) override;

private:
    struct InfoRow
    {
        DxuiLabel     * caption = nullptr;
        IDxuiControl  * field   = nullptr;
    };

    struct DriveRowControls
    {
        DxuiLabel     * position = nullptr;
        IDxuiControl  * drive    = nullptr;
        DxuiLabel     * kind     = nullptr;
        DxuiLabel     * health   = nullptr;
        DxuiLabel     * lastTest = nullptr;
    };

    void  CreateInfoRows  ();
    void  CreateDriveRow  (const ComputerDriveRow & row, size_t index);

    DriveTestServices              & m_services;
    ComputerPageModel                m_model;
    std::string                      m_computerId;
    std::vector<InfoRow>             m_info;
    DxuiLabel                      * m_drivesHeading = nullptr;
    std::vector<DriveRowControls>    m_rows;
};
