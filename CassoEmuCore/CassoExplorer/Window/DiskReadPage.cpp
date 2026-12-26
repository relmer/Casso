#include "Pch.h"

#include "CassoExplorer/Window/DiskReadPage.h"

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
//  DiskReadPage::DiskReadPage
//
////////////////////////////////////////////////////////////////////////////////

DiskReadPage::DiskReadPage (ExplorerContext & context, IDriveTestHost & host)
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
//  DiskReadPage::Submit
//
////////////////////////////////////////////////////////////////////////////////

bool DiskReadPage::Submit (int drive, const ReadTestRun::WorkFn & work, const wchar_t * failure)
{
    HRESULT  hr        = S_OK;
    bool     hasLinks  = m_context.app.links != nullptr;
    bool     isStarted = false;



    CBREx (hasLinks, HRESULT_FROM_WIN32 (ERROR_NOT_READY));

    hr = m_context.app.links->Submit (m_drive.link, [drive, work] (CassoLinkSession & session)
    {
        return session.RunDriveTest (drive, [work] (CassoLinkHost & host, LinkOperation &, const std::function<void (int)> & report, const std::function<bool()> & isCanceled)
        {
            return work (host, report, isCanceled);
        });
    },
    m_guard.Guard ([] (const LinkOperation &) { return std::wstring(); }));
    CHR (hr);

    isStarted = true;

Error:
    m_failure = isStarted ? L"" : failure;

    return isStarted;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskReadPage::CancelSession
//
////////////////////////////////////////////////////////////////////////////////

void DiskReadPage::CancelSession()
{
    CassoLinkSession  * session = (m_context.app.links != nullptr) ? m_context.app.links->GetSession (m_drive.link) : nullptr;



    if (session != nullptr)
    {
        session->Cancel();
    }

    m_host.Invalidate();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskReadPage::BeginControls
//
////////////////////////////////////////////////////////////////////////////////

void DiskReadPage::BeginControls (const std::wstring & title)
{
    m_view.Clear();
    m_diskView.Clear();
    m_buttons.clear();

    m_description = nullptr;

    m_title = CreateHeading (title + L": " + m_drive.drive.label);
    m_note  = CreateLabel   (kNeverWrites, DxuiTextRole::Muted);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskReadPage::CreateSetup
//
////////////////////////////////////////////////////////////////////////////////

void DiskReadPage::CreateSetup (const std::wstring & text, std::function<void()> onStart)
{
    const TestDisk  * disk = (m_services != nullptr) ? m_services->store->FindDisk (m_diskId) : nullptr;
    std::wstring      full = text;



    if (disk != nullptr)
    {
        full = std::format (L"Put the disk \"{}\" in the drive, then choose Start. ", TextEncoding::Utf8ToWide (DiskDiagnosisText::GetDiskLabel (*disk))) + text;
    }

    m_description = CreateLabel (m_failure.empty() ? full : m_failure, m_failure.empty() ? DxuiTextRole::Body : DxuiTextRole::Error);

    AddButton (L"Start", true, std::move (onStart));
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskReadPage::AddButton
//
////////////////////////////////////////////////////////////////////////////////

void DiskReadPage::AddButton (const std::wstring & label, bool isPrimary, std::function<void()> onClick)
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
//  DiskReadPage::AddGridButton
//
//  The view's button, last in the row.
//
////////////////////////////////////////////////////////////////////////////////

void DiskReadPage::AddGridButton()
{
    AddStop (*m_view.GetGridButton());
    m_buttons.push_back (Button { m_view.GetGridButton(), ToPx (ReadTestView::kButtonWidDip) });
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskReadPage::AddViewStops
//
////////////////////////////////////////////////////////////////////////////////

void DiskReadPage::AddViewStops()
{
    for (IDxuiControl * stop : m_view.GetStops())
    {
        AddStop (*stop);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskReadPage::CreateDiskView
//
////////////////////////////////////////////////////////////////////////////////

void DiskReadPage::CreateDiskView()
{
    if (m_services != nullptr)
    {
        m_diskView.Create (*m_panel, *m_services, m_savedRunId);
    }

    for (IDxuiControl * stop : m_diskView.GetStops())
    {
        AddStop (*stop);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskReadPage::FindSavedDisk
//
//  The disk of the saved test, which can be picked after it ends.
//
////////////////////////////////////////////////////////////////////////////////

std::string DiskReadPage::FindSavedDisk() const
{
    const DiagnosticRun  * run = (m_services != nullptr) ? DiskAssignment::FindRun (m_services->getRuns(), m_savedRunId) : nullptr;



    return (run != nullptr && !run->diskId.empty()) ? run->diskId : m_diskId;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskReadPage::SaveImage
//
//  The image goes where the user picks. Its sectors that weren't read have
//  zeros, and a message lists them.
//
////////////////////////////////////////////////////////////////////////////////

void DiskReadPage::SaveImage (const BuildFn & build, const ReadCounts & counts)
{
    HRESULT                hr        = S_OK;
    FileDialogSpec         spec;
    std::filesystem::path  picked;
    std::vector<Byte>      image;
    bool                   isChosen  = false;
    bool                   isProDos  = false;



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

    hr = build (isProDos ? DiskFormat::Po : DiskFormat::Dsk, image);
    CHR (hr);

    hr = m_context.browser.GetOperations().GetFileIo().WriteAllBytes (TextEncoding::WideToNarrow (picked.wstring()), image);
    CHR (hr);

    if (counts.unreadable + counts.notRead > 0)
    {
        m_context.messageBoxes.Show (m_host.GetHwnd(), m_context.theme, GetMissingText (counts), L"Save image", MB_OK | MB_ICONINFORMATION, {}, -1);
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
//  DiskReadPage::GetMissingText
//
//  A stopped test has sectors that were never read, so its image is partial.
//  They are counted apart from the unreadable ones.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DiskReadPage::GetMissingText (const ReadCounts & counts)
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
//  DiskReadPage::GetSectorsText
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DiskReadPage::GetSectorsText (int count, const wchar_t * kind)
{
    return (count == 1) ? std::format (L"{} sector", kind) : std::format (L"{} {} sectors", count, kind);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskReadPage::PlaceControls
//
////////////////////////////////////////////////////////////////////////////////

void DiskReadPage::PlaceControls (int left, int right, int top)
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
