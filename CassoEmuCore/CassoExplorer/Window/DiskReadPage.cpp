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
    : DriveTestAreaPane (host),
      m_context         (context),
      m_view            (host, [this] (const DxuiLabel & label, int widthPx) { return GetTextHeightPx (label, widthPx); }),
      m_diskView        (host, DiskChoiceView::Callbacks { [this] (const DxuiLabel & label, int widthPx) { return GetTextHeightPx (label, widthPx); },
                                                     [this] (const std::wstring & label) { return GetButtonWidthPx (label); },
                                                     [this]() { RequestRebuild(); },
                                                     [this]() { Layout (m_content); } })
{
    m_view.SetHeadingShown (false);
    m_view.SetOnResized    ([this]() { LayoutAgain(); });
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
//  DiskReadPage::UpdateTimes
//
////////////////////////////////////////////////////////////////////////////////

void DiskReadPage::UpdateTimes()
{
    if (m_isVisible && IsRunning())
    {
        ApplyStatus();
        m_host.Invalidate();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskReadPage::CreateSettings
//
//  What the test does. With a disk chosen, the disk to put in the drive is first.
//
////////////////////////////////////////////////////////////////////////////////

void DiskReadPage::CreateSettings()
{
    const TestDisk  * disk = (m_services != nullptr) ? m_services->store->FindDisk (m_diskId) : nullptr;
    std::wstring      text = GetIntroText();



    m_view.Clear();
    m_diskView.Clear();

    if (disk != nullptr)
    {
        text = std::format (L"Put the disk \"{}\" in the drive, then choose Start. ", TextEncoding::Utf8ToWide (DiskDiagnosisText::GetDiskLabel (*disk))) + text;
    }

    m_intro = CreateLabel (text, DxuiTextRole::Muted);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskReadPage::PlaceSettings
//
////////////////////////////////////////////////////////////////////////////////

int DiskReadPage::PlaceSettings (int left, int right, int top)
{
    return PlaceText (*m_intro, left, right, top);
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
    spec.title            = L"Save disk image";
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
        m_context.messageBoxes.Show (m_host.GetHwnd(), m_context.theme, GetMissingText (counts), L"Save disk image", MB_OK | MB_ICONINFORMATION, {}, -1);
    }

Error:
    if (FAILED (hr))
    {
        m_context.messageBoxes.Show (m_host.GetHwnd(), m_context.theme, L"The image couldn't be saved.", L"Save disk image", MB_OK | MB_ICONERROR, {}, -1);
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
    if (m_view.GetPicture (0) == nullptr)
    {
        return;
    }

    if (m_diskView.IsShown())
    {
        top = m_diskView.Place (*m_panel, left, right, top) + ToPx (kSectionGapDip);
    }

    m_view.Place (*m_panel, left, right, top);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskReadPage::HandleKey
//
////////////////////////////////////////////////////////////////////////////////

bool DiskReadPage::HandleKey (const DxuiKeyEvent & ev)
{
    return (m_isVisible && m_diskView.HandleKey (GetFocusedControl(), ev)) || DriveTestAreaPane::HandleKey (ev);
}
