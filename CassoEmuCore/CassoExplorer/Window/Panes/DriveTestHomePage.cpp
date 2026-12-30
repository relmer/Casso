#include "Pch.h"

#include "CassoExplorer/Window/Panes/DriveTestHomePage.h"
#include "CassoExplorer/Model/DriveTestHomeModel.h"
#include "CassoExplorer/Model/ExplorerHelpTopics.h"
#include "CassoExplorer/Model/TreeModel.h"
#include "CassoExplorer/Window/DiskPicture.h"
#include "CassoExplorer/Window/ExplorerContext.h"
#include "CassoExplorer/Window/IExplorerWindow.h"
#include "CassoExplorer/Window/Managers/CassoLinkManager.h"
#include "CassoExplorer/Window/Managers/ExplorerInput.h"
#include "CassoExplorer/Window/Panes/DriveTestHomeList.h"
#include "CassoExplorer/Window/ReadTestView.h"
#include "CassoLink/Diagnostics/DiagnosticStore.h"
#include "Ui/Dialogs/ReleaseNotesView.h"
#include "Update/ReleaseNotesFormatter.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestHomePage::DriveTestHomePage
//
////////////////////////////////////////////////////////////////////////////////

DriveTestHomePage::DriveTestHomePage (ExplorerContext & context)
    : m_context (context)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestHomePage::IsDriveTest
//
////////////////////////////////////////////////////////////////////////////////

bool DriveTestHomePage::IsDriveTest (const Location & location)
{
    return location.kind == Location::Kind::Root && location.path == TreeModel::kDriveTestId;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestHomePage::Create
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestHomePage::Create()
{
    std::vector<FormattedLine>  lines;



    ReleaseNotesFormatter::Format (kAbout, lines);

    m_scroll = m_context.window.CreateChild<DxuiScrollPanel>();
    m_about  = m_scroll->CreateChild<ReleaseNotesView>();
    m_about->SetLines (std::move (lines));

    m_picture = m_scroll->CreateChild<DiskPicture>();
    FillPicture();

    m_open = m_scroll->CreateChild<DxuiButton> (kOpenLabel);
    m_open->SetVariant (DxuiButton::Variant::Primary);
    m_open->SetOnClick ([this]() { m_context.cassoLinkManager.OpenDriveTest (std::string(), 0); });

    m_tour = m_scroll->CreateChild<DxuiButton> (kTourLabel);
    m_tour->SetOnClick ([this]() { (void) m_context.cassoLinkManager.TryStartDriveTestTour(); });

    m_help = m_scroll->CreateChild<DxuiButton> (kHelpLabel);
    m_help->SetOnClick ([this]() { m_context.cassoLinkManager.ShowHelp (ExplorerHelpTopic::DriveTest); });

    m_heading = m_scroll->CreateChild<DxuiLabel> (kDrivesLabel);
    m_heading->SetTextRole    (DxuiTextRole::Heading);
    m_heading->SetFontSizeDip (kHeadingFontDip);

    m_noDrives = m_scroll->CreateChild<DxuiLabel> (kNoDrivesText, DxuiTextRole::Muted);

    m_drives = m_scroll->CreateChild<DriveTestHomeList>();
    m_drives->SetOnOpen ([this] (const std::string & driveId) { m_context.cassoLinkManager.OpenDriveTestDrive (driveId); });

    SetVisible (false);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestHomePage::FillPicture
//
//  A disk partway through a read test, with a few sectors that failed. It is an
//  illustration, not a result.
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestHomePage::FillPicture()
{
    constexpr int                            kHeadTrack   = 21;
    constexpr double                         kTurnPerStep = 0.021;
    constexpr double                         kSectorTurn  = 1.0 / DiskPicture::kSectorsPerTrack;
    static constexpr std::pair<int, int>     kBad[]       = { { 7, 4 }, { 8, 4 }, { 9, 3 } };
    static constexpr std::pair<int, int>     kWeak[]      = { { 7, 5 }, { 10, 3 }, { 15, 12 } };
    std::unique_ptr<DiskPicture::CellList>   cells        = std::make_unique<DiskPicture::CellList>();
    DiskPicture::TurnList                    turns        = {};



    for (int track = 0; track < DiskPicture::kTrackCount; track++)
    {
        turns[(size_t) track] = track * kTurnPerStep;

        for (int sector = 0; track <= kHeadTrack && sector < DiskPicture::kSectorsPerTrack; sector++)
        {
            DiskPictureCell  & cell = (*cells)[(size_t) (track * DiskPicture::kSectorsPerTrack + sector)];



            cell.mark    = DiskPictureMark::Good;
            cell.isFresh = track == kHeadTrack;
        }
    }

    for (const auto & [track, sector] : kWeak)
    {
        (*cells)[(size_t) (track * DiskPicture::kSectorsPerTrack + sector)].mark = DiskPictureMark::Weak;
    }

    for (const auto & [track, sector] : kBad)
    {
        (*cells)[(size_t) (track * DiskPicture::kSectorsPerTrack + sector)].mark = DiskPictureMark::Bad;
    }

    m_picture->SetPalette    (&ReadTestView::GetPalette);
    m_picture->SetAnimated   (false);
    m_picture->SetTurns      (turns);
    m_picture->SetSectorTurn (kSectorTurn);
    m_picture->SetCells      (*cells);
    m_picture->SetHead       (kHeadTrack);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestHomePage::Layout
//
//  The text is measured by the next paint, so the window ticks until then.
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestHomePage::Layout (const RECT & rect)
{
    m_rect        = rect;
    m_settleUntil = -1;

    Place();

    if (m_isVisible)
    {
        m_context.window.ArmTick();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestHomePage::Place
//
//  Top to bottom in one column: the text, the picture, the button that opens the
//  window, the other two side by side, and the drives. The picture and the
//  buttons are centered on the column.
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestHomePage::Place()
{
    const DxuiDpiScaler  & scaler  = m_context.scaler;
    int                    pad     = scaler.ToPx (kPaddingDip);
    int                    section = scaler.ToPx (kSectionGapDip);
    int                    gap     = scaler.ToPx (kButtonGapDip);
    int                    buttonW = scaler.ToPx (kButtonWidthDip);
    int                    buttonH = scaler.ToPx (kButtonHeightDip);
    int                    spare   = (std::max) (0, (int) (m_rect.right - m_rect.left) - 2 * pad - scaler.ToPx (kPageWidthDip));
    int                    left    = m_rect.left + pad + spare / 2;
    int                    right   = (std::max) (left, (std::min) ((int) m_rect.right - pad, left + scaler.ToPx (kPageWidthDip)));
    int                    centerX = (std::max) ((left + right) / 2, left + buttonW / 2);
    int                    y       = m_rect.top + pad;
    int                    aboutH  = 0;



    //  The text is laid out at the column's width first, so it is measured there.
    aboutH     = m_about->GetEstimatedHeightPx (scaler);
    m_placedPx = m_about->GetMeasuredHeightPx();

    m_scroll->PlaceChild (*m_about, RECT { left, y, right, y + aboutH });
    y += aboutH + section;

    PlaceCentered (*m_picture, centerX, y, scaler.ToPx (kPictureDip), scaler.ToPx (kPictureDip));
    y += scaler.ToPx (kPictureDip) + section;

    PlaceCentered (*m_open, centerX, y, buttonW, scaler.ToPx (kOpenHeightDip));
    y += scaler.ToPx (kOpenHeightDip) + gap;

    if (2 * buttonW + gap <= right - left)
    {
        PlaceCentered (*m_tour, centerX - (gap + buttonW) / 2, y, buttonW, buttonH);
        PlaceCentered (*m_help, centerX + (gap + buttonW) / 2, y, buttonW, buttonH);
    }
    else
    {
        PlaceCentered (*m_tour, centerX, y, buttonW, buttonH);
        y += buttonH + gap;
        PlaceCentered (*m_help, centerX, y, buttonW, buttonH);
    }

    y += buttonH + section;

    m_scroll->PlaceChild (*m_heading, RECT { left, y, right, y + scaler.ToPx (kHeadingDip) });
    y += scaler.ToPx (kHeadingDip) + gap;

    m_scroll->PlaceChild (*m_noDrives, RECT { left, y, right, y + scaler.ToPx (DriveTestHomeList::kRowDip) });
    m_scroll->PlaceChild (*m_drives,   RECT { left, y, right, y + m_drives->GetHeightPx (scaler) });

    m_scroll->SetLineStepPx (scaler.ToPx (kLineStepDip));
    m_scroll->Layout        (m_rect, scaler);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestHomePage::PlaceCentered
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestHomePage::PlaceCentered (IDxuiControl & control, int centerX, int top, int widthPx, int heightPx)
{
    m_scroll->PlaceChild (control, RECT { centerX - widthPx / 2, top, centerX - widthPx / 2 + widthPx, top + heightPx });
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestHomePage::SetVisible
//
//  The saved results are loaded each time the page appears.
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestHomePage::SetVisible (bool isVisible)
{
    bool  isShown = isVisible && !m_isVisible;



    m_isVisible = isVisible;

    if (!isVisible)
    {
        m_stop = Stop::None;
    }

    m_scroll->SetVisible (isVisible);

    if (isShown)
    {
        m_scroll->SetScrollPosPx (0);
        Reload();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestHomePage::Reload
//
//  With results that can't be read, the page has no drives. The drive test
//  window reports the problem when it opens.
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestHomePage::Reload()
{
    HRESULT                           hr         = S_OK;
    std::unique_ptr<DiagnosticStore>  store;
    std::vector<DiagnosticRun>        saved;
    DriveRunsByDrive                  runs;
    size_t                            unreadable = 0;
    bool                              hasDrives  = false;



    if (!m_isVisible || m_context.app.fs == nullptr)
    {
        return;
    }

    store = std::make_unique<DiagnosticStore> (*m_context.app.fs, m_context.app.baseDir);
    hr    = store->Load();

    if (SUCCEEDED (hr))
    {
        for (const Drive & drive : store->GetCatalog().drives)
        {
            hr = store->ListRuns (drive.id, saved, unreadable);

            if (SUCCEEDED (hr))
            {
                runs[drive.id] = saved;
            }
        }
    }

    m_drives->SetRows (DriveTestHomeModel::Build (store->GetCatalog(), runs));

    hasDrives = !m_drives->GetRows().empty();

    m_drives->SetVisible   (hasDrives);
    m_noDrives->SetVisible (!hasDrives);

    if (!HasStop (m_stop))
    {
        FocusStop (Stop::None);
    }

    Layout (m_rect);
    m_context.window.Invalidate();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestHomePage::Tick
//
//  Once a paint measures the text at a new height, everything under it moves.
//
////////////////////////////////////////////////////////////////////////////////

bool DriveTestHomePage::Tick (int64_t nowMs)
{
    if (!m_isVisible)
    {
        return false;
    }

    if (m_settleUntil < 0)
    {
        m_settleUntil = nowMs + kSettleMs;
    }

    if (m_about->GetMeasuredHeightPx() != m_placedPx)
    {
        Place();
        m_context.window.Invalidate();
    }

    //  A click in another pane takes focus off the page.
    if (m_stop != Stop::None && m_context.input.GetFocusPane() != ExplorerPane::List)
    {
        FocusStop (Stop::None);
    }

    return nowMs < m_settleUntil;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestHomePage::HandleFocusEntered
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestHomePage::HandleFocusEntered (bool isForward)
{
    if (m_isVisible)
    {
        FocusStop (GetNextStop (isForward ? Stop::None : Stop::Count, isForward));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestHomePage::HandleTabKey
//
//  Returns false once the walk passes the first or last stop, so the walk moves
//  on to the next pane.
//
////////////////////////////////////////////////////////////////////////////////

bool DriveTestHomePage::HandleTabKey (const DxuiKeyEvent & ev)
{
    if (!m_isVisible || m_stop == Stop::None)
    {
        return false;
    }

    FocusStop (GetNextStop (m_stop, !ev.shift));

    return m_stop != Stop::None;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestHomePage::HandleKey
//
//  Enter and Space press a button, and the arrow keys move between the buttons.
//  In the drives, every key is the list's.
//
////////////////////////////////////////////////////////////////////////////////

bool DriveTestHomePage::HandleKey (const DxuiKeyEvent & ev)
{
    Stop  next      = Stop::None;
    bool  isHandled = false;



    if (!m_isVisible || ev.kind != DxuiKeyEventKind::Down || ev.ctrl || ev.alt)
    {
        return false;
    }

    if (m_stop == Stop::Drives)
    {
        isHandled = m_drives->OnKey (ev);
        m_context.window.Invalidate();
        return isHandled;
    }

    switch (ev.vk)
    {
        case VK_RETURN:
        case VK_SPACE:
            if (m_stop != Stop::None)
            {
                static_cast<DxuiButton *> (GetStopControl (m_stop))->Click();
                isHandled = true;
            }

            break;

        case VK_LEFT:
        case VK_UP:
            next      = GetNextStop (m_stop, false);
            isHandled = true;
            break;

        case VK_RIGHT:
        case VK_DOWN:
            next      = GetNextStop (m_stop, true);
            isHandled = true;
            break;
    }

    if (next != Stop::None && next != Stop::Drives)
    {
        FocusStop (next);
    }

    return isHandled;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestHomePage::FocusStop
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestHomePage::FocusStop (Stop stop)
{
    m_stop = stop;

    for (DxuiButton * button : { m_open, m_tour, m_help })
    {
        button->SetFocusCueVisible (true);
        button->SetFocused (button == GetStopControl (stop));
    }

    m_drives->SetFocused (stop == Stop::Drives);

    if (stop != Stop::None)
    {
        m_scroll->RevealDescendant (*GetStopControl (stop));
    }

    m_context.window.Invalidate();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestHomePage::HasStop
//
////////////////////////////////////////////////////////////////////////////////

bool DriveTestHomePage::HasStop (Stop stop) const
{
    return GetStopControl (stop) != nullptr && (stop != Stop::Drives || !m_drives->GetRows().empty());
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestHomePage::GetNextStop
//
//  None past the first or the last.
//
////////////////////////////////////////////////////////////////////////////////

DriveTestHomePage::Stop DriveTestHomePage::GetNextStop (Stop from, bool isForward) const
{
    int  next = (int) from + (isForward ? 1 : -1);



    if (next == (int) Stop::Drives && !HasStop (Stop::Drives))
    {
        next += isForward ? 1 : -1;
    }

    return (next >= 0 && next < (int) Stop::Count) ? (Stop) next : Stop::None;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestHomePage::GetStopControl
//
////////////////////////////////////////////////////////////////////////////////

IDxuiControl * DriveTestHomePage::GetStopControl (Stop stop) const
{
    IDxuiControl  * control = nullptr;



    switch (stop)
    {
        case Stop::Open:   control = m_open;   break;
        case Stop::Tour:   control = m_tour;   break;
        case Stop::Help:   control = m_help;   break;
        case Stop::Drives: control = m_drives; break;
        case Stop::Count:
        case Stop::None:   break;
    }

    return control;
}





