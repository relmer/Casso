#include "Pch.h"

#include "CassoExplorer/Window/ComputerPage.h"
#include "CassoExplorer/Model/DriveSuiteQueue.h"
#include "CassoExplorer/Model/DriveTestConnections.h"
#include "CassoLink/Diagnostics/DiagnosticStore.h"
#include "Core/TextEncoding.h"





////////////////////////////////////////////////////////////////////////////////
//
//  ComputerPage::ComputerPage
//
////////////////////////////////////////////////////////////////////////////////

ComputerPage::ComputerPage (IDriveTestHost & host, DriveTestServices & services)
    : DriveTestFormPane (host),
      m_services        (services)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  ComputerPage::Open
//
////////////////////////////////////////////////////////////////////////////////

void ComputerPage::Open (const std::string & computerId)
{
    m_computerId = computerId;

    Rebuild();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ComputerPage::Refresh
//
//  The rebuild waits for ApplyPending, since the call may come from a
//  handler of one of the page's controls.
//
////////////////////////////////////////////////////////////////////////////////

void ComputerPage::Refresh()
{
    if (IsShowing())
    {
        RequestRebuild();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ComputerPage::CreateControls
//
//  The model is set from the catalog first, so every rebuild reflects the
//  store.
//
////////////////////////////////////////////////////////////////////////////////

void ComputerPage::CreateControls()
{
    std::string                link     = m_services.connections->FindLinkTextOfComputer (m_computerId);
    std::vector<std::wstring>  headings = ComputerPageModel::GetColumnHeadings();



    m_rows.clear();
    m_columns.clear();
    m_rules.clear();
    m_menuCommands.clear();

    m_statusDot     = nullptr;
    m_testAll       = nullptr;
    m_crossCheck    = nullptr;
    m_statusText    = nullptr;
    m_drivesHeading = nullptr;

    m_model.Set (m_services.store->GetCatalog(),
                 m_computerId,
                 link,
                 m_services.connections->GetPositionsOfComputer (m_computerId),
                 m_services.getRuns());

    if (!m_model.IsValid())
    {
        return;
    }

    CreateHeader (m_model.GetHeader(),
                  [this] (const std::wstring & label) { Rename (label); },
                  [this]() { ShowComputerMenu(); });

    m_statusDot     = CreateHealthDot (m_model.GetStatusHealth());
    m_statusText    = CreateLabel (m_model.GetStatusText());
    m_drivesHeading = CreateSectionHeading (ComputerPageModel::GetDrivesHeadingText());

    for (const std::wstring & heading : headings)
    {
        m_columns.push_back (CreateColumnHeading (heading));
    }

    for (size_t index = 0; index < m_model.GetRows().size(); index++)
    {
        CreateDriveRow (m_model.GetRows()[index], index);
    }

    //  One rule under the headings and one between each pair of rows.
    for (size_t index = 0; index < (std::max) ((size_t) 1, m_model.GetRows().size()); index++)
    {
        m_rules.push_back (m_panel->CreateChild<DxuiDivider>());
    }

    CreateTestAll();
    CreateCrossCheck();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ComputerPage::CreateTestAll
//
//  The button that runs the full suite on each drive of the computer in
//  turn. It is enabled while the computer is connected and has a drive to
//  test.
//
////////////////////////////////////////////////////////////////////////////////

void ComputerPage::CreateTestAll()
{
    bool  isConnected = m_services.connections->GetConnectedComputerIds().contains (m_computerId);
    bool  hasDrives   = !DriveSuiteQueue::ListDrives (m_services.store->GetCatalog(), m_computerId, isConnected).empty();



    m_testAll = m_panel->CreateChild<DxuiButton> (L"Test all drives");
    m_testAll->SetVariant (DxuiButton::Variant::Primary);
    m_testAll->SetEnabled (hasDrives);
    m_testAll->SetOnClick ([this]()
    {
        if (m_onTestAll)
        {
            m_onTestAll (m_computerId);
        }
    });

    AddStop (*m_testAll);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ComputerPage::CreateCrossCheck
//
//  The button for the cross-check of two drives. It is enabled while the
//  computer is connected and has two drives that have tests.
//
////////////////////////////////////////////////////////////////////////////////

void ComputerPage::CreateCrossCheck()
{
    bool  isConnected = m_services.connections->GetConnectedComputerIds().contains (m_computerId);
    bool  hasTwo      = DriveSuiteQueue::ListDrives (m_services.store->GetCatalog(), m_computerId, isConnected).size() >= (size_t) kCrossCheckDrives;



    m_crossCheck = m_panel->CreateChild<DxuiButton> (L"Cross-check drives");
    m_crossCheck->SetEnabled (hasTwo);
    m_crossCheck->SetOnClick ([this]()
    {
        if (m_onCrossCheck)
        {
            m_onCrossCheck (m_computerId);
        }
    });

    AddStop (*m_crossCheck);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ComputerPage::CreateDriveRow
//
//  The position, the drive's label for a built-in drive or a drop-down for
//  any other, the health as a dot and a word, and the last test date.
//
////////////////////////////////////////////////////////////////////////////////

void ComputerPage::CreateDriveRow (const ComputerDriveRow & row, size_t index)
{
    DriveRowControls            controls;
    DxuiComboBox              * combo = nullptr;
    std::vector<std::wstring>   items;



    controls.position = CreateLabel (row.positionText);

    if (row.isBuiltIn)
    {
        controls.drive = CreateLabel (row.builtInText);
    }
    else
    {
        combo = m_panel->CreateChild<DxuiComboBox>();

        for (const ComputerDriveOption & option : row.options)
        {
            items.push_back (option.text);
        }

        combo->SetPopupHost   (m_host.GetPopupHost());
        combo->SetPlaceholder (ComputerPageModel::kChooseDriveText);
        combo->SetItems       (items);
        combo->SetSelected    (row.selectedIndex);
        combo->SetSelect      ([this, index] (int optionIndex) { PickDrive (index, optionIndex); });

        controls.drive = combo;

        AddStop (*combo);
    }

    controls.dot      = CreateHealthDot (row.health);
    controls.health   = CreateLabel (row.healthText);
    controls.lastTest = CreateLabel (row.lastTestText, DxuiTextRole::Muted);

    m_rows.push_back (controls);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ComputerPage::PlaceControls
//
//  The header, the status line, the "Drives" heading, and the table, whose
//  columns line up down the rows. The drive column has the width that remains
//  after the others, within a minimum and a maximum.
//
////////////////////////////////////////////////////////////////////////////////

void ComputerPage::PlaceControls (int left, int right, int top)
{
    int  gap        = ToPx (kRowGapDip);
    int  columnGap  = ToPx (kColumnGapDip);
    int  rowH       = ToPx (kRowHeightDip);
    int  dotGap     = ToPx (kDotGapDip);
    int  dotPx      = (int) std::ceil (DxuiStatusDot::GetDiameterPx (m_host.GetScaler()));
    int  fixed      = ToPx (kPositionWidthDip) + ToPx (kHealthWidthDip) + ToPx (kLastTestWidthDip) + 3 * columnGap;
    int  driveW     = (std::max) (ToPx (kDriveMinDip), (std::min) (ToPx (kDriveMaxDip), right - left - fixed));
    int  tableRight = left + fixed + driveW;
    int  x          = 0;



    if (m_drivesHeading == nullptr)
    {
        return;
    }

    top = PlaceHeader (left, right, top) + ToPx (kSectionGapDip);

    m_panel->PlaceChild (*m_statusDot,  RECT { left, top, left + dotPx, top + rowH });
    m_panel->PlaceChild (*m_statusText, RECT { left + dotPx + dotGap, top, right, top + rowH });
    top += rowH + ToPx (kSectionGapDip) - gap;

    m_panel->PlaceChild (*m_drivesHeading, RECT { left, top, right, top + ToPx (kHeadingHeightDip) });
    top += ToPx (kHeadingHeightDip);

    top = PlaceTableHeadings (left, tableRight, driveW, top);

    for (size_t index = 0; index < m_rows.size(); index++)
    {
        const DriveRowControls & row = m_rows[index];



        x = left;

        m_panel->PlaceChild (*row.position, RECT { x, top, x + ToPx (kPositionWidthDip), top + rowH });
        x += ToPx (kPositionWidthDip) + columnGap;

        m_panel->PlaceChild (*row.drive, RECT { x, top, x + driveW, top + rowH });
        x += driveW + columnGap;

        m_panel->PlaceChild (*row.dot,    RECT { x, top, x + dotPx, top + rowH });
        m_panel->PlaceChild (*row.health, RECT { x + dotPx + dotGap, top, x + ToPx (kHealthWidthDip), top + rowH });
        x += ToPx (kHealthWidthDip) + columnGap;

        m_panel->PlaceChild (*row.lastTest, RECT { x, top, x + ToPx (kLastTestWidthDip), top + rowH });
        top += rowH + gap;

        if (index + 1 < m_rows.size())
        {
            PlaceRule (index + 1, left, tableRight, top - gap);
        }
    }

    if (m_testAll != nullptr)
    {
        top += ToPx (kSectionGapDip) - gap;

        m_panel->PlaceChild (*m_testAll, RECT { left, top, left + GetButtonWidthPx (L"Test all drives"), top + rowH });

        if (m_crossCheck != nullptr)
        {
            left += GetButtonWidthPx (L"Test all drives") + gap;

            m_panel->PlaceChild (*m_crossCheck, RECT { left, top, left + GetButtonWidthPx (L"Cross-check drives"), top + rowH });
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ComputerPage::PlaceTableHeadings
//
//  The column headings over the columns of the rows, and the rule under them.
//  Returns the top of the first row.
//
////////////////////////////////////////////////////////////////////////////////

int ComputerPage::PlaceTableHeadings (int left, int right, int driveWidth, int top)
{
    int  columnGap = ToPx (kColumnGapDip);
    int  height    = ToPx (kColumnHeightDip);
    int  widths[]  = { ToPx (kPositionWidthDip), driveWidth, ToPx (kHealthWidthDip), ToPx (kLastTestWidthDip) };
    int  x         = left;



    for (size_t index = 0; index < m_columns.size() && index < _countof (widths); index++)
    {
        m_panel->PlaceChild (*m_columns[index], RECT { x, top, x + widths[index], top + height });
        x += widths[index] + columnGap;
    }

    PlaceRule (0, left, right, top + height);

    return top + height + ToPx (kRowGapDip);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ComputerPage::PlaceRule
//
//  The rule is one DIP thick and centered in the gap that starts at `top`.
//
////////////////////////////////////////////////////////////////////////////////

void ComputerPage::PlaceRule (size_t index, int left, int right, int top)
{
    int  ruleH = ToPx (1);
    int  gap   = ToPx (kRowGapDip);
    int  y     = top + (gap - ruleH) / 2;



    if (index < m_rules.size())
    {
        m_panel->PlaceChild (*m_rules[index], RECT { left, y, right, y + ruleH });
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ComputerPage::GetDriveTableRect
//
////////////////////////////////////////////////////////////////////////////////

RECT ComputerPage::GetDriveTableRect() const
{
    RECT  rect = {};
    RECT  last = {};



    if (m_drivesHeading != nullptr && !m_rows.empty())
    {
        rect = m_drivesHeading->GetBounds();
        last = m_rows.back().lastTest->GetBounds();

        rect.right  = last.right;
        rect.bottom = last.bottom;

        InflateRect (&rect, ToPx (kRowGapDip), ToPx (kRowGapDip));
    }

    return ClipToPanel (rect);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ComputerPage::EscapeAmpersands
//
//  A menu row with an ampersand in its text has no mnemonic.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring ComputerPage::EscapeAmpersands (const std::wstring & text)
{
    std::wstring  escaped;



    for (wchar_t ch : text)
    {
        escaped += ch;
        escaped += (ch == L'&') ? std::wstring (1, L'&') : std::wstring();
    }

    return escaped;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ComputerPage::ShowComputerMenu
//
//  A menu under the "Not this computer?" link, with the other computers of
//  the model and New computer. A choice calls PickComputer.
//
////////////////////////////////////////////////////////////////////////////////

void ComputerPage::ShowComputerMenu()
{
    std::vector<DxuiPopupMenuItem>  items;
    DxuiButton                    * link  = (m_header != nullptr) ? m_header->GetLink() : nullptr;
    DxuiHwndSource                * popup = m_host.GetPopupHost();



    if (link == nullptr || popup == nullptr)
    {
        return;
    }

    m_menuCommands.clear();

    for (size_t index = 0; index < m_model.GetComputerOptions().size(); index++)
    {
        auto  command = std::make_shared<DxuiCommand>();



        command->label    = EscapeAmpersands (m_model.GetComputerOptions()[index].text);
        command->dispatch = [this, index]() { PickComputer ((int) index); };

        m_menuCommands.push_back (command);
        items.push_back (DxuiPopupMenuItem::ForCommand (command));
    }

    DxuiContextMenu::ShowUnder (*popup, link->GetBounds(), items);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ComputerPage::PickDrive
//
//  The change is saved, the page is rebuilt for the new places, and the
//  window refreshes its tree, selecting a drive that was just made.
//
////////////////////////////////////////////////////////////////////////////////

void ComputerPage::PickDrive (size_t rowIndex, int optionIndex)
{
    HRESULT             hr        = S_OK;
    ComputerPickResult  result;
    bool                isValid   = rowIndex < m_model.GetRows().size();
    bool                hasOption = false;



    CBRA (isValid);

    hasOption = optionIndex >= 0 && optionIndex < (int) m_model.GetRows()[rowIndex].options.size();
    CBRA (hasOption);

    hr = ComputerPageModel::PickDrive (*m_services.store,
                                       m_computerId,
                                       m_model.GetRows()[rowIndex].position,
                                       m_model.GetRows()[rowIndex].options[(size_t) optionIndex],
                                       result);
    CHR (hr);

    if (result.isChanged)
    {
        hr = m_services.store->Save();
        CHR (hr);
    }

Error:
    RequestRebuild();

    if (SUCCEEDED (hr) && result.isChanged)
    {
        m_services.onChanged (m_model.GetRows()[rowIndex].options[(size_t) optionIndex].isNewDrive ? DriveTestTreeModel::MakeDriveNodeId (result.selectDriveId) : std::wstring());
    }

    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ComputerPage::PickComputer
//
//  The connection takes another computer, or a new one, and the window opens
//  that computer's page.
//
////////////////////////////////////////////////////////////////////////////////

void ComputerPage::PickComputer (int optionIndex)
{
    HRESULT      hr          = S_OK;
    std::string  link        = m_services.connections->FindLinkOfComputer (m_computerId);
    std::string  computerId;
    bool         hasOption   = optionIndex >= 0 && optionIndex < (int) m_model.GetComputerOptions().size();



    CBRA (hasOption);

    hr = ComputerPageModel::PickComputer (*m_services.connections,
                                          link,
                                          m_model.GetComputerOptions()[(size_t) optionIndex],
                                          m_services.getNow(),
                                          computerId);
    CHR (hr);

Error:
    RequestRebuild();

    if (SUCCEEDED (hr))
    {
        m_services.onChanged (DriveTestTreeModel::MakeComputerNodeId (computerId));
    }

    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ComputerPage::Rename
//
//  The label is changed and saved when a rename ends, and the window refreshes
//  its tree.
//
////////////////////////////////////////////////////////////////////////////////

void ComputerPage::Rename (const std::wstring & label)
{
    HRESULT  hr = S_OK;



    hr = m_services.store->RenameComputer (m_computerId, TextEncoding::WideToUtf8 (label));
    CHR (hr);

    hr = m_services.store->Save();
    CHR (hr);

    m_services.onChanged (std::wstring());

Error:
    return;
}
