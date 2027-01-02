#include "Pch.h"

#include "DiskPortPage.h"

#include "Devices/BlockDevice/BlockDeviceCatalog.h"
#include "Shell/DiskPortChainRule.h"





static constexpr int  s_kRowHeightDp     = 28;
static constexpr int  s_kRowGapDp        = 8;
static constexpr int  s_kDropdownWidthDp = 240;
static constexpr int  s_kButtonWidthDp   = 90;





////////////////////////////////////////////////////////////////////////////////
//
//  DiskPortPage::MakeRect
//
////////////////////////////////////////////////////////////////////////////////

RECT DiskPortPage::MakeRect (int l, int t, int w, int h)
{
    RECT  rc = { l, t, l + w, t + h };



    return rc;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskPortPage::GetDriveLabel
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DiskPortPage::GetDriveLabel (const std::string & device)
{
    std::wstring  label = L"UniDisk 3.5";



    if (device == kpszApple35DriveDevice)
    {
        label = L"Apple 3.5 Drive";
    }
    else if (device == kpszDiskIicDevice)
    {
        label = L"5.25-inch drive";
    }

    return label;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskPortPage::DiskPortPage
//
////////////////////////////////////////////////////////////////////////////////

DiskPortPage::DiskPortPage()
{
    Adopt (m_countLabel);
    Adopt (m_countDropdown);
    Adopt (m_subtitle);

    m_countLabel.SetText      (L"Drives:");
    m_countDropdown.SetSelect ([this] (int choice) { ChooseCount (choice); });

    for (size_t i = 0; i < kMaxRows; i++)
    {
        Adopt (m_rowDropdowns[i]);
        Adopt (m_removeButtons[i]);

        m_removeButtons[i].SetLabel   (L"Remove");
        m_removeButtons[i].SetOnClick ([this, i] () { RemoveDrive (i); });
        m_rowDropdowns[i].SetSelect   ([this, i] (int choice) { ChooseDrive (i, choice); });
    }

    Adopt (m_addDropdown);

    m_subtitle.SetTextRole   (DxuiTextRole::Muted);
    m_subtitle.SetTextAlign  (DxuiTextHAlign::Left, DxuiTextVAlign::Top);
    m_addDropdown.SetSelect  ([this] (int choice) { AddDrive (choice); });
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskPortPage::SetState
//
////////////////////////////////////////////////////////////////////////////////

void DiskPortPage::SetState (SettingsPanelState * state)
{
    m_state = state;
    Rebuild();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskPortPage::SetPopupHost
//
////////////////////////////////////////////////////////////////////////////////

void DiskPortPage::SetPopupHost (DxuiHwndSource * host)
{
    m_countDropdown.SetPopupHost (host);
    m_addDropdown.SetPopupHost   (host);

    for (DxuiComboBox & dropdown : m_rowDropdowns)
    {
        dropdown.SetPopupHost (host);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskPortPage::GetRowChoices
//
//  The row's own kind, and each kind that fits on the chain without the row's
//  drive, in chain order.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<std::string> DiskPortPage::GetRowChoices (size_t row) const
{
    std::vector<std::string>     others  = m_drives;
    std::vector<std::string>     fitting;
    std::vector<std::string>     choices;
    const SettingsMachineInfo  & info    = m_state->GetMachineInfo();



    others.erase (others.begin() + (ptrdiff_t) row);
    fitting = DiskPortChainRule::GetFittingDevices (info.diskPortApple35, info.diskPortFloppies, others);

    for (const char * device : { kpszApple35DriveDevice, kpszUniDisk35Device, kpszDiskIicDevice })
    {
        bool  isOwn  = m_drives[row] == device;
        bool  isFit  = std::find (fitting.begin(), fitting.end(), device) != fitting.end();

        if (isOwn || isFit)
        {
            choices.push_back (device);
        }
    }

    return choices;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskPortPage::GetAddChoices
//
////////////////////////////////////////////////////////////////////////////////

std::vector<std::string> DiskPortPage::GetAddChoices() const
{
    const SettingsMachineInfo & info = m_state->GetMachineInfo();



    return DiskPortChainRule::GetFittingDevices (info.diskPortApple35, info.diskPortFloppies, m_drives);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskPortPage::Rebuild
//
//  The subtitle depends on the machine's internal drive, which the ROM
//  numbers ahead of the drives on the port.
//
////////////////////////////////////////////////////////////////////////////////

void DiskPortPage::Rebuild()
{
    std::vector<std::wstring>  addItems    = { L"Add a drive" };
    std::vector<bool>          addEnabled  = { false };
    bool                       isPlus      = false;



    m_drives.clear();
    RebuildCount();

    if (m_state != nullptr && !m_isCounted)
    {
        m_drives = m_state->GetDiskPortDrives();
        isPlus   = m_state->GetMachineInfo().diskPortApple35 > 0;
    }

    m_subtitle.SetText (std::format (L"Plugged into the back of the machine, after the internal {} drive. The port takes up to {} drives.",
                                     isPlus ? L"3.5-inch" : L"5.25-inch", kMaxRows));

    for (size_t row = 0; row < kMaxRows && row < m_drives.size(); row++)
    {
        std::vector<std::string>   choices = GetRowChoices (row);
        std::vector<std::wstring>  items;
        int                        current = 0;



        for (size_t i = 0; i < choices.size(); i++)
        {
            items.push_back (GetDriveLabel (choices[i]));
            current = (choices[i] == m_drives[row]) ? (int) i : current;
        }

        m_rowDropdowns[row].SetItems    (items);
        m_rowDropdowns[row].SetSelected (current);
    }

    for (const std::string & device : (m_state != nullptr && !m_isCounted) ? GetAddChoices() : std::vector<std::string>())
    {
        addItems.push_back   (GetDriveLabel (device));
        addEnabled.push_back (true);
    }

    m_addDropdown.SetItems        (addItems);
    m_addDropdown.SetItemsEnabled (addEnabled);
    m_addDropdown.SetSelected     (0);
    m_addDropdown.SetVisible      (addItems.size() > 1);

    if (m_isPlaced)
    {
        Place (m_origin.x, m_origin.y, m_width, m_scaler);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskPortPage::RebuildCount
//
//  An Apple ///'s disk port takes Disk /// drives only, so its one setting is
//  how many there are.
//
////////////////////////////////////////////////////////////////////////////////

void DiskPortPage::RebuildCount()
{
    std::vector<std::wstring>  items;
    int                        most  = (m_state != nullptr) ? m_state->GetMachineInfo().maxExternalDrives : 0;



    m_isCounted = most > 0;
    m_count     = m_isCounted ? std::clamp (m_state->GetPrefs().externalDrives, 0, most) : 0;

    for (int count = 0; m_isCounted && count <= most; count++)
    {
        items.push_back (std::to_wstring (count));
    }

    m_countDropdown.SetItems    (items);
    m_countDropdown.SetSelected (m_count);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskPortPage::ChooseCount
//
////////////////////////////////////////////////////////////////////////////////

void DiskPortPage::ChooseCount (int count)
{
    HRESULT  hr = S_OK;



    if (m_state == nullptr || !m_isCounted || count == m_count)
    {
        return;
    }

    hr = m_state->SetExternalDrives (count);
    IGNORE_RETURN_VALUE (hr, S_OK);

    Rebuild();

    if (m_onChange)
    {
        m_onChange();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskPortPage::GetSummary
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DiskPortPage::GetSummary() const
{
    std::wstring  text;



    if (m_isCounted && m_count > 0)
    {
        text = (m_count == 1) ? std::wstring (L"Disk ///") : std::format (L"{} Disk /// drives", m_count);
    }

    for (const std::string & device : m_drives)
    {
        text += text.empty() ? L"" : L", ";
        text += GetDriveLabel (device);
    }

    return text.empty() ? std::wstring (L"Empty") : text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskPortPage::GetNoteHeightPx
//
//  The note's height wrapped to the column, or two rows when it can't be
//  measured.
//
////////////////////////////////////////////////////////////////////////////////

int DiskPortPage::GetNoteHeightPx (int width, const DxuiDpiScaler & scaler)
{
    HRESULT  hr      = S_OK;
    float    noteDip = 0.0f;
    int      noteH   = 2 * scaler.ToPx (s_kRowHeightDp);



    m_subtitle.Layout (m_subtitle.GetBounds(), scaler);
    hr = m_subtitle.MeasureWrappedDip ((float) width * (float) DxuiDpiScaler::kBaseDpi / (float) scaler.GetDpi(), noteDip);

    if (SUCCEEDED (hr))
    {
        noteH = (int) std::ceil (scaler.ToPxf (noteDip));
    }

    return noteH;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskPortPage::GetLargestHeightPx
//
//  With the port full, the add row is left out, so the pane is the note and
//  a row for each drive.
//
////////////////////////////////////////////////////////////////////////////////

int DiskPortPage::GetLargestHeightPx (int width, const DxuiDpiScaler & scaler)
{
    int  rowH = scaler.ToPx (s_kRowHeightDp);
    int  gap  = scaler.ToPx (s_kRowGapDp);



    return GetNoteHeightPx (width, scaler) + 2 * gap + (int) kMaxRows * (rowH + gap);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskPortPage::Place
//
//  The note, then a row for each drive, its dropdown and its Remove button,
//  then the add row. On an Apple ///, the number of drives alone.
//
////////////////////////////////////////////////////////////////////////////////

int DiskPortPage::Place (int x, int y, int width, const DxuiDpiScaler & scaler)
{
    const DxuiDpiScaler  & s       = scaler;
    int                    rowH    = s.ToPx (s_kRowHeightDp);
    int                    gap     = s.ToPx (s_kRowGapDp);
    int                    dropW   = std::min (s.ToPx (s_kDropdownWidthDp), std::max (0, width - gap - s.ToPx (s_kButtonWidthDp)));
    int                    buttonW = s.ToPx (s_kButtonWidthDp);
    int                    noteH   = 0;
    int                    top     = y;



    m_origin   = { x, y };
    m_width    = width;
    m_scaler   = scaler;
    m_isPlaced = true;

    m_countLabel.Layout        (m_countLabel.GetBounds(), s);
    m_countDropdown.Layout     (m_countDropdown.GetBounds(), s);
    m_countLabel.SetRect       (MakeRect (x, y, m_labelColumnPx, rowH));
    m_countDropdown.SetRect    (MakeRect (x + m_labelColumnPx, y, std::max (0, width - m_labelColumnPx), rowH));
    m_countLabel.SetVisible    (m_isCounted);
    m_countDropdown.SetVisible (m_isCounted);

    noteH = GetNoteHeightPx (width, s);
    m_subtitle.SetRect    (MakeRect (x, y, width, noteH));
    m_subtitle.SetVisible (!m_isCounted);
    y += m_isCounted ? rowH + gap : noteH + 2 * gap;

    for (size_t row = 0; row < kMaxRows; row++)
    {
        bool  isShown = row < m_drives.size();

        m_rowDropdowns[row].Layout (m_rowDropdowns[row].GetBounds(), s);
        m_removeButtons[row].Layout (m_removeButtons[row].GetBounds(), s);
        m_rowDropdowns[row].SetVisible  (isShown);
        m_removeButtons[row].SetVisible (isShown);

        if (isShown)
        {
            m_rowDropdowns[row].SetRect  (MakeRect (x, y, dropW, rowH));
            m_removeButtons[row].Layout  (MakeRect (x + dropW + gap, y, buttonW, rowH));
            y += rowH + gap;
        }
    }

    m_addDropdown.Layout (m_addDropdown.GetBounds(), s);
    m_addDropdown.SetRect (MakeRect (x, y, dropW, rowH));

    if (m_addDropdown.IsVisible())
    {
        y += rowH + gap;
    }

    DxuiPanel::SetBounds (MakeRect (x, top, width, y - top));

    return y;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskPortPage::SetDrives
//
////////////////////////////////////////////////////////////////////////////////

void DiskPortPage::SetDrives (std::vector<std::string> drives)
{
    m_state->SetDiskPortDrives (std::move (drives));
    Rebuild();

    if (m_onChange)
    {
        m_onChange();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskPortPage::ChooseDrive
//
//  Replaces the row's drive with the kind at `choice` in its dropdown.
//
////////////////////////////////////////////////////////////////////////////////

void DiskPortPage::ChooseDrive (size_t row, int choice)
{
    std::vector<std::string>  choices;
    std::vector<std::string>  drives = m_drives;



    if (m_state == nullptr || row >= m_drives.size())
    {
        return;
    }

    choices = GetRowChoices (row);

    if (choice < 0 || (size_t) choice >= choices.size() || choices[(size_t) choice] == m_drives[row])
    {
        return;
    }

    drives[row] = choices[(size_t) choice];
    SetDrives (std::move (drives));
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskPortPage::RemoveDrive
//
////////////////////////////////////////////////////////////////////////////////

void DiskPortPage::RemoveDrive (size_t row)
{
    std::vector<std::string>  drives = m_drives;



    if (m_state == nullptr || row >= drives.size())
    {
        return;
    }

    drives.erase (drives.begin() + (ptrdiff_t) row);
    SetDrives (std::move (drives));
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskPortPage::AddDrive
//
//  Choice 0 is the row's prompt; the others are the kinds that fit, in the
//  order the dropdown lists them.
//
////////////////////////////////////////////////////////////////////////////////

void DiskPortPage::AddDrive (int choice)
{
    std::vector<std::string>  choices;
    std::vector<std::string>  drives = m_drives;



    if (m_state == nullptr || choice < 1)
    {
        return;
    }

    choices = GetAddChoices();

    if ((size_t) choice > choices.size())
    {
        return;
    }

    drives.push_back (choices[(size_t) choice - 1]);
    SetDrives (std::move (drives));
}
