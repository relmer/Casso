#pragma once

#include "Pch.h"

#include "Core/MachineConfig.h"
#include "SettingsPanelState.h"



class DxuiHwndSource;





////////////////////////////////////////////////////////////////////////////////
//
//  DiskPortPage
//
//  The Disk port row's options on the Ports tab, on a //c or //c Plus: the
//  drives plugged into the back of the machine, one row each, in chain
//  order. Each row's dropdown offers its drive's kind and the kinds that
//  would fit in its place, and its Remove button unplugs it. A last row adds
//  a drive, and is left out when the port is full. The list is sorted into
//  chain order after every edit. Images are inserted from the drives
//  themselves, not here. On an Apple /// the port takes Disk /// drives
//  only, and the rows stage how many are plugged in.
//
//  The pane is a panel in the Ports tab's detail panel. Place lays it out
//  from a point and returns the bottom.
//
////////////////////////////////////////////////////////////////////////////////

class DiskPortPage : public DxuiPanel
{
public:
    DiskPortPage();

    static constexpr size_t  kMaxRows = MachineConfigLoader::kMaxChainDrives;

    void  SetState     (SettingsPanelState * state);
    void  SetPopupHost (DxuiHwndSource * host);
    void  Rebuild      ();

    // Called after an edit changes the drives on the port.
    void  SetOnChange  (std::function<void()> fn) { m_onChange = std::move (fn); }

    // Lays the pane out from (x, y) in a column `width` wide, and returns
    // the bottom of the last row.
    int   Place        (int x, int y, int width, const DxuiDpiScaler & scaler);

    // The height of the pane with the port full, the tallest it can be.
    int   GetLargestHeightPx (int width, const DxuiDpiScaler & scaler);

    // The drives' labels in chain order, separated by commas, or "Empty". More
    // than one Disk /// is "2 Disk /// drives".
    std::wstring  GetSummary () const;

    // The edits, exposed for unit tests.
    void                  ChooseDrive     (size_t row, int choice);
    void                  RemoveDrive     (size_t row);
    void                  AddDrive        (int choice);
    size_t                GetRowCount     () const { return m_drives.size(); }
    bool                  IsAddRowShown   () const { return m_addDropdown.IsVisible(); }
    DxuiComboBox        & GetRowDropdown  (size_t row) { return m_rowDropdowns[row]; }
    DxuiButton          & GetRemoveButton (size_t row) { return m_removeButtons[row]; }
    DxuiComboBox        & GetAddDropdown  ()           { return m_addDropdown; }
    const std::wstring  & GetSubtitle     () const { return m_subtitle.GetText(); }

    // A drive kind's name on the page, "UniDisk 3.5". Exposed for unit tests.
    static std::wstring  GetDriveLabel (const std::string & device);

    // The Apple ///'s external drive in the lists here. The machine's settings
    // have a count of them, not a device for each.
    static constexpr const char *  kpszDisk3Drive = "disk3-drive";

private:
    static RECT               MakeRect        (int l, int t, int w, int h);
    std::vector<std::string>  GetRowChoices   (size_t row) const;
    std::vector<std::string>  GetAddChoices   () const;
    void                      SetDrives       (std::vector<std::string> drives);
    int                       GetNoteHeightPx (int width, const DxuiDpiScaler & scaler);

    SettingsPanelState            * m_state     = nullptr;
    std::function<void()>           m_onChange;
    POINT                           m_origin    = {};
    int                             m_width     = 0;
    bool                            m_isPlaced  = false;
    bool                            m_isCounted = false;     // an Apple ///: the rows are a count of Disk /// drives
    DxuiDpiScaler                   m_scaler;

    DxuiLabel                                 m_subtitle;
    std::array<DxuiComboBox, kMaxRows>        m_rowDropdowns;
    std::array<DxuiButton,   kMaxRows>        m_removeButtons;
    DxuiComboBox                              m_addDropdown;

    std::vector<std::string>                  m_drives;
};
