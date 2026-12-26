#include "Pch.h"

#include "CassoExplorer/Window/ReadTestPage.h"

#include "CassoExplorer/CassoExplorerBrowser.h"
#include "CassoExplorer/Window/DriveTestServices.h"
#include "CassoExplorer/Window/ExplorerContext.h"
#include "CassoLink/CassoLinkSession.h"
#include "CassoLink/Diagnostics/DiagnosticStore.h"
#include "CassoLink/Diagnostics/DiskDiagnosisText.h"
#include "Core/TextEncoding.h"
#include "Devices/Disk/IDiskFileIo.h"
#include "Devices/Disk/IDiskImage.h"
#include "Seams/IHostDialogs.h"
#include "Seams/IMessageBoxes.h"





////////////////////////////////////////////////////////////////////////////////
//
//  ReadTestPage::ReadTestPage
//
////////////////////////////////////////////////////////////////////////////////

ReadTestPage::ReadTestPage (ExplorerContext & context, IDriveTestHost & host)
    : DriveTestFormPane (host),
      m_context         (context),
      m_view            (host, [this] (const DxuiLabel & label, int widthPx) { return GetTextHeightPx (label, widthPx); }),
      m_diskView        (host, [this] (const DxuiLabel & label, int widthPx) { return GetTextHeightPx (label, widthPx); },
                         [this] (const std::wstring & label) { return GetButtonWidthPx (label); },
                         [this]() { RequestRebuild(); })
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadTestPage::Open
//
////////////////////////////////////////////////////////////////////////////////

void ReadTestPage::Open (const DriveRef & drive, const std::string & diskId)
{
    m_failure.clear();

    if (!IsRunning())
    {
        m_run.Reset();
        m_run.SetDrive (drive.drive);

        m_drive      = drive;
        m_first      = std::move (m_nextFirst);
        m_nextFirst  = std::nullopt;
        m_diskId     = m_first.has_value() ? m_first->diskId : diskId;
        m_savedRunId.clear();

        if (m_first.has_value())
        {
            m_run.SetCompared (m_first->runId, TextEncoding::WideToUtf8 (m_first->side.label));
        }
    }

    Rebuild();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadTestPage::Start
//
//  Returns false when the test can't start.
//
////////////////////////////////////////////////////////////////////////////////

bool ReadTestPage::Start()
{
    HRESULT              hr        = S_OK;
    int                  drive     = m_run.GetDrive().number;
    ReadTestRun::WorkFn  work;
    bool                 isStarted = false;



    if (!m_run.CanStart() || m_context.app.links == nullptr)
    {
        return false;
    }

    m_failure.clear();
    m_run.Start();

    work = m_run.GetWork();

    hr = m_context.app.links->Submit (m_drive.link, [drive, work] (CassoLinkSession & session)
    {
        return session.RunDriveTest (drive, [work] (CassoLinkHost & host, LinkOperation &, const std::function<void (int)> & report, const std::function<bool()> & isCanceled)
        {
            return work (host, report, isCanceled);
        });
    },
    m_guard.Guard ([] (const LinkOperation &) { return std::wstring(); }));

    isStarted = SUCCEEDED (hr);

    if (!isStarted)
    {
        m_failure = L"The read test couldn't be started.";
        m_run.Abandon();
    }

    RequestRebuild();

    return isStarted;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadTestPage::Stop
//
////////////////////////////////////////////////////////////////////////////////

void ReadTestPage::Stop()
{
    CassoLinkSession  * session = nullptr;



    if (!m_run.CanStop())
    {
        return;
    }

    m_run.RequestStop();
    session = (m_context.app.links != nullptr) ? m_context.app.links->GetSession (m_drive.link) : nullptr;

    if (session != nullptr)
    {
        session->Cancel();
    }

    m_host.Invalidate();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadTestPage::Reset
//
//  Back to the page before a test. A comparison ends with it.
//
////////////////////////////////////////////////////////////////////////////////

void ReadTestPage::Reset()
{
    m_run.Reset();
    m_first = std::nullopt;

    RequestRebuild();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadTestPage::Refresh
//
////////////////////////////////////////////////////////////////////////////////

void ReadTestPage::Refresh()
{
    bool  isEnded = m_run.Refresh();



    if (isEnded && m_onRunEnded)
    {
        m_savedRunId = m_onRunEnded (m_drive.link, m_run);
    }

    if (!m_isVisible)
    {
        return;
    }

    if (m_run.GetState() != m_builtState)
    {
        RequestRebuild();
    }
    else if (IsRunning())
    {
        m_view.Update (m_run.GetData(), m_run.GetProgress());
        m_host.Invalidate();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadTestPage::ApplyPending
//
//  The window changes to the other drive here and not in the button's handler,
//  since the change deletes the button.
//
////////////////////////////////////////////////////////////////////////////////

void ReadTestPage::ApplyPending()
{
    std::string  id = std::move (m_pendingId);



    m_pendingId.clear();

    if (!id.empty() && m_onReadOther)
    {
        m_onReadOther (id);
        return;
    }

    DriveTestFormPane::ApplyPending();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadTestPage::AddButton
//
////////////////////////////////////////////////////////////////////////////////

void ReadTestPage::AddButton (const std::wstring & label, bool isPrimary, std::function<void()> onClick)
{
    DxuiButton  * button = m_panel->CreateChild<DxuiButton> (label);



    if (isPrimary)
    {
        button->SetVariant (DxuiButton::Variant::Primary);
    }

    button->SetOnClick (std::move (onClick));

    AddStop (*button);
    m_buttons.push_back (Button { button, GetButtonWidthPx (label) });
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadTestPage::AddGridButton
//
//  The view's button, last in the row.
//
////////////////////////////////////////////////////////////////////////////////

void ReadTestPage::AddGridButton()
{
    AddStop (*m_view.GetGridButton());
    m_buttons.push_back (Button { m_view.GetGridButton(), ToPx (ReadTestView::kButtonWidDip) });
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadTestPage::CreateControls
//
////////////////////////////////////////////////////////////////////////////////

void ReadTestPage::CreateControls()
{
    ReadTestRun::State  state = m_run.GetState();



    m_view.Clear();
    m_diskView.Clear();
    m_buttons.clear();

    m_builtState  = state;
    m_description = nullptr;

    m_title = CreateHeading (std::wstring (kTitle) + L": " + m_drive.drive.label);
    m_note  = CreateLabel   (kNeverWrites, DxuiTextRole::Muted);

    if (state == ReadTestRun::State::Setup)
    {
        m_description = CreateLabel (!m_failure.empty() ? m_failure : GetSetupText(), m_failure.empty() ? DxuiTextRole::Body : DxuiTextRole::Error);

        AddButton (L"Start", true, [this]() { Start(); });
    }
    else if (state == ReadTestRun::State::Running)
    {
        m_view.CreateRunning (*m_panel);
        m_view.Update        (m_run.GetData(), m_run.GetProgress());

        for (IDxuiControl * stop : m_view.GetStops())
        {
            AddStop (*stop);
        }

        AddButton (L"Stop", false, [this]() { Stop(); });
        AddGridButton();
    }
    else
    {
        CreateEnded();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadTestPage::CreateEnded
//
////////////////////////////////////////////////////////////////////////////////

void ReadTestPage::CreateEnded()
{
    ReadTestData           data   = m_run.GetData();
    ReadCounts             counts = data.GetCounts();
    std::vector<DriveRef>  others = m_getOtherDrives ? m_getOtherDrives (m_drive.id) : std::vector<DriveRef>();



    if (m_first.has_value() && data.status == DiagnosticStatus::Complete)
    {
        m_view.CreateComparison (*m_panel, m_first->side, ReadTestView::Side { data, m_drive.drive.label });
    }
    else
    {
        m_view.CreateResult (*m_panel, data);
    }

    for (IDxuiControl * stop : m_view.GetStops())
    {
        AddStop (*stop);
    }

    if (m_services != nullptr)
    {
        m_diskView.Create (*m_panel, *m_services, m_savedRunId);
    }

    for (IDxuiControl * stop : m_diskView.GetStops())
    {
        AddStop (*stop);
    }

    if (m_run.CanSave())
    {
        AddButton (L"Save image", counts.unreadable > 0, [this]() { SaveImage(); });
    }

    for (const DriveRef & other : others)
    {
        if (data.status == DiagnosticStatus::Complete && !m_first.has_value())
        {
            AddButton (others.size() == 1 ? std::wstring (L"Read in another drive") : L"Read in " + other.drive.label, false, [this, other]() { ReadOther (other); });
        }
    }

    if (counts.unreadable > 0 && m_onVerify)
    {
        AddButton (L"Format and verify...", false, [this]() { m_onVerify (m_drive.id); });
    }

    AddButton (L"Run again", !counts.HasError(), [this]() { Reset(); });
    AddGridButton();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadTestPage::FindSavedDisk
//
//  The disk of the saved test, which can be picked after it ends.
//
////////////////////////////////////////////////////////////////////////////////

std::string ReadTestPage::FindSavedDisk() const
{
    const DiagnosticRun  * run = (m_services != nullptr) ? DiskAssignment::FindRun (m_services->getRuns(), m_savedRunId) : nullptr;



    return (run != nullptr && !run->diskId.empty()) ? run->diskId : m_diskId;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadTestPage::GetSetupText
//
////////////////////////////////////////////////////////////////////////////////

std::wstring ReadTestPage::GetSetupText() const
{
    const TestDisk  * disk = (m_services != nullptr) ? m_services->store->FindDisk (m_diskId) : nullptr;
    std::wstring      text = L"Reads every sector of the disk twice, and lists the tracks and files that have errors.";



    if (disk != nullptr)
    {
        text = std::format (L"Put the disk \"{}\" in the drive, then choose Start. ", TextEncoding::Utf8ToWide (DiskDiagnosisText::GetDiskLabel (*disk))) + text;
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadTestPage::ReadOther
//
////////////////////////////////////////////////////////////////////////////////

void ReadTestPage::ReadOther (const DriveRef & other)
{
    std::wstring  text   = std::format (L"Move the disk to the \"{}\" drive, with the same side up, then choose OK to continue the test.", other.drive.label);
    int           answer = m_context.messageBoxes.Show (m_host.GetHwnd(), m_context.theme, text, kTitle, MB_OKCANCEL | MB_ICONINFORMATION, {}, -1);



    if (answer != IDOK)
    {
        return;
    }

    m_nextFirst = First { ReadTestView::Side { m_run.GetData(), m_drive.drive.label }, m_savedRunId, FindSavedDisk() };
    m_pendingId = other.id;

    m_host.Invalidate();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadTestPage::SaveImage
//
//  The image goes where the user picks. Its sectors that weren't read have
//  zeros, and a message lists them.
//
////////////////////////////////////////////////////////////////////////////////

void ReadTestPage::SaveImage()
{
    HRESULT                hr        = S_OK;
    FileDialogSpec         spec;
    std::filesystem::path  picked;
    std::vector<Byte>      image;
    std::vector<size_t>    missing;
    bool                   isChosen  = false;
    bool                   isProDos  = false;



    BAIL_OUT_IF (!m_run.CanSave(), S_OK);

    spec.filters          = { FileDialogFilter { L"DOS-order images (*.dsk, *.do)", L"*.dsk;*.do" },
                              FileDialogFilter { L"ProDOS-order images (*.po)", L"*.po" } };
    spec.defaultExtension = L"dsk";
    spec.defaultFileName  = L"Disk.dsk";
    spec.title            = L"Save image";
    spec.content          = FileDialogContent::Images;

    hr = m_context.dialogs.PickFileToSave (m_host.GetHwnd(), spec, picked, isChosen);
    CHR (hr);
    BAIL_OUT_IF (!isChosen, S_OK);

    isProDos = _wcsicmp (picked.extension().c_str(), L".po") == 0;

    hr = m_run.BuildImage (isProDos ? DiskFormat::Po : DiskFormat::Dsk, image, missing);
    CHR (hr);

    hr = m_context.browser.GetOperations().GetFileIo().WriteAllBytes (TextEncoding::WideToNarrow (picked.wstring()), image);
    CHR (hr);

    if (!missing.empty())
    {
        m_context.messageBoxes.Show (m_host.GetHwnd(), m_context.theme, GetMissingText (m_run.GetData().GetCounts()), L"Save image", MB_OK | MB_ICONINFORMATION, {}, -1);
    }

Error:
    if (FAILED (hr))
    {
        m_context.messageBoxes.Show (m_host.GetHwnd(), m_context.theme, L"The image couldn't be saved.", L"Save image", MB_OK | MB_ICONERROR, {}, -1);
    }

    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadTestPage::GetMissingText
//
//  A stopped test has sectors that were never read, so its image is partial.
//  They are counted apart from the unreadable ones.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring ReadTestPage::GetMissingText (const ReadCounts & counts)
{
    bool          isPartial = counts.notRead > 0;
    int           missing   = counts.unreadable + counts.notRead;
    std::wstring  sectors;



    if (missing == 0)
    {
        return L"The image is saved.";
    }

    if (counts.unreadable > 0)
    {
        sectors = GetSectorsText (counts.unreadable, L"unreadable");
    }

    if (isPartial)
    {
        sectors += sectors.empty() ? L"" : L" and the ";
        sectors += GetSectorsText (counts.notRead, L"unread");
    }

    return std::format (L"{} The {} {} written as zeros.", isPartial ? L"A partial image is saved." : L"The image is saved.", sectors, missing == 1 ? L"was" : L"were");
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadTestPage::GetSectorsText
//
////////////////////////////////////////////////////////////////////////////////

std::wstring ReadTestPage::GetSectorsText (int count, const wchar_t * kind)
{
    return (count == 1) ? std::format (L"{} sector", kind) : std::format (L"{} {} sectors", count, kind);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadTestPage::PlaceControls
//
////////////////////////////////////////////////////////////////////////////////

void ReadTestPage::PlaceControls (int left, int right, int top)
{
    int                   gap    = ToPx (kRowGapDip);
    int                   rowH   = ToPx (kRowHeightDip);
    int                   x      = left;
    int                   start  = left;
    int                   width  = 0;
    int                   height = 0;
    ReadTestView::Placed  placed;



    if (m_title == nullptr)
    {
        return;
    }

    m_panel->PlaceChild (*m_title, RECT { left, top, right, top + ToPx (kHeadingHeightDip) });
    top += ToPx (kHeadingHeightDip);

    m_panel->PlaceChild (*m_note, RECT { left, top, right, top + ToPx (kHeadingHeightDip) });
    top += ToPx (kHeadingHeightDip) + gap;

    if (m_description != nullptr)
    {
        height = GetTextHeightPx (*m_description, right - left);

        m_panel->PlaceChild (*m_description, RECT { left, top, right, top + height });
        top += height + ToPx (kSectionGapDip);
    }
    else
    {
        placed = m_view.Place (*m_panel, left, right, top);
        start  = placed.columnLeft;
        top    = placed.columnBottom + gap;
        x      = start;

        if (m_diskView.IsShown())
        {
            top = m_diskView.Place (*m_panel, start, right, top) + ToPx (kSectionGapDip);
        }
    }

    for (const Button & button : m_buttons)
    {
        width = button.width;

        if (x > start && x + width > right)
        {
            x    = start;
            top += rowH + ToPx (kButtonGapDip);
        }

        m_panel->PlaceChild (*button.control, RECT { x, top, x + width, top + rowH });
        x += width + ToPx (kButtonGapDip);
    }
}





