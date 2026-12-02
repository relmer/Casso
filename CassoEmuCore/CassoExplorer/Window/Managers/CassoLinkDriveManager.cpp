#include "Pch.h"

#include "CassoExplorer/Window/Managers/CassoLinkDriveManager.h"
#include "CassoExplorer/Window/Managers/CassoLinkManager.h"
#include "CassoExplorer/Window/Managers/CassoLinkJobManager.h"
#include "CassoExplorer/Window/Managers/ExplorerCommandManager.h"
#include "CassoExplorer/Window/Managers/ExplorerImageTools.h"
#include "CassoExplorer/Window/Panes/ExplorerAddressBar.h"
#include "CassoExplorer/Actions/ActionsTypes.h"
#include "CassoExplorer/CassoExplorerBrowser.h"
#include "CassoExplorer/Model/CassoLinkConnections.h"
#include "CassoExplorer/CassoExplorerNewDiskDialog.h"
#include "CassoExplorer/CassoExplorerOptionsDialog.h"
#include "CassoExplorer/CassoExplorerShell.h"
#include "CassoExplorer/CassoLinkProDosDialog.h"
#include "CassoExplorer/KrunchMapDialog.h"
#include "CassoLink/FullSend/FullSendProtection.h"
#include "Core/TextEncoding.h"
#include "Seams/IHostDialogs.h"





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkDriveManager::CassoLinkDriveManager
//
////////////////////////////////////////////////////////////////////////////////

CassoLinkDriveManager::CassoLinkDriveManager (ExplorerContext & context)
    : m_context (context)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkDriveManager::~CassoLinkDriveManager
//
////////////////////////////////////////////////////////////////////////////////

CassoLinkDriveManager::~CassoLinkDriveManager() = default;





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkDriveManager::ReadDiskToImage
//
//  A linked Apple drive's disk into an image file the user picks, in the
//  format of its extension: a WOZ is captured raw, and any other is the
//  disk's sectors. A name without an image extension is Automatic, which
//  picks the format as Full Send does. The drive is the one given, else the
//  open drive, else the drive row selected on its machine; the list stays
//  where it is. When sectors cannot be read, the user may read the disk
//  again with them written as zeros.
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkDriveManager::ReadDiskToImage (const Location & drive, bool forceVerify)
{
    HRESULT                                   hr        = S_OK;
    std::filesystem::path                     picked;
    bool                                      chosen    = false;
    Location                                  target;
    std::wstring                              link;
    int                                       number    = 0;
    bool                                      found     = false;
    FileDialogSpec                            spec;
    CassoExplorerActions::Outcome             outcome;
    bool                                      isAuto    = false;
    bool                                      exists    = false;
    std::wstring                              taken;
    std::optional<FullSendProtectionChoices>  automatic;
    bool                                      verify    = forceVerify;
    bool                                      is13      = false;
    std::wstring                              name;



    found = TryGetTargetDrive (drive, target, link, number);
    BAIL_OUT_IF (!found, S_OK);

    if (number >= CassoLinkBlockDevices::kFirstDrive)
    {
        ReadBlockDeviceToImage (target, link, number, forceVerify);
        BAIL_OUT_IF (true, S_OK);
    }

    is13 = m_context.browser.GetTreeModel().IsThirteenSectorDrive (target.path);
    name = ActionsDriveImage::GetDriveImageName (m_context.browser.GetLinks(), TextEncoding::WideToNarrow (link), 6, number);

    if (name.size() > 4 && _wcsicmp (name.c_str() + name.size() - 4, L".dsk") == 0)
    {
        name.resize (name.size() - 4);
    }

    //  The Full Send page's list. A 13-sector disk fits only a .d13, which
    //  Full Send doesn't save, or a raw capture.
    if (is13)
    {
        spec.filters = { FileDialogFilter { L".d13: 13 sectors a track, for DOS 3.2 and earlier", L"*.d13", std::wstring(),
                                            L"A Model T. It starts with a crank, and only on dirt or cobblestone roads." } };

        for (const FileDialogFilter & filter : CassoExplorerFullSendPage::GetFormatFilters())
        {
            if (filter.pattern == L"*.woz")
            {
                spec.filters.push_back (filter);
            }
        }

        name += L".d13";
    }
    else
    {
        spec.filters = CassoExplorerFullSendPage::GetFormatFilters();
    }

    spec.verify           = &verify;
    spec.verifyLabel      = L"Verify: read each track again and compare";
    spec.clientGuid       = s_kLinkDiskPickerGuid;
    spec.defaultFileName  = name;
    spec.askToReplace     = false;
    spec.title            = std::format (L"Create image from {}", m_context.browser.GetTreeModel().GetLinkDriveTitle (target.path));
    spec.content          = FileDialogContent::Images;

    //  The picker's own replace prompt is Win32's; this one follows the theme,
    //  and No goes back to the picker.
    while (!chosen)
    {
        hr = m_context.dialogs.PickFileToSave (m_context.window.GetHwnd(), spec, picked, chosen);
        CHR (hr);
        BAIL_OUT_IF (!chosen, S_OK);

        forceVerify = verify;
        isAuto      = std::none_of (std::begin (s_kImageExtensions), std::end (s_kImageExtensions), [&picked] (const wchar_t * extension) { return _wcsicmp (picked.extension().c_str(), extension) == 0; });
        exists      = false;

        //  A 13-sector disk's name without an image extension is a .d13.
        if (is13 && isAuto)
        {
            picked += L".d13";
            isAuto  = false;
        }

        //  Automatic's file can have any of its extensions.
        for (const wchar_t * extension : isAuto ? std::initializer_list<const wchar_t *> { L".dsk", L".po", L".woz" } : std::initializer_list<const wchar_t *> { L"" })
        {
            if (!exists && GetFileAttributesW ((picked.wstring() + extension).c_str()) != INVALID_FILE_ATTRIBUTES)
            {
                exists = true;
                taken  = picked.filename().wstring() + extension;
            }
        }

        if (exists &&
            DxuiMessageBox (m_context.window.GetHwnd(), m_context.theme, (taken + L" already exists. Overwrite it?").c_str(),
                            L"Confirm save as", MB_OKCANCEL | MB_ICONWARNING | MB_DEFBUTTON2, { L"Overwrite", L"Cancel" }) != IDOK)
        {
            spec.initialFolder   = picked.parent_path();
            spec.defaultFileName = picked.filename().wstring();
            chosen               = false;
        }
    }

    if (_wcsicmp (picked.extension().c_str(), L".woz") == 0)
    {
        CaptureToImage (link, number, picked);
        BAIL_OUT_IF (true, S_OK);
    }

    if (isAuto)
    {
        automatic = m_context.prefs.fullSendProtection;
    }

    //  The second read goes to the link and drive the first one read, not to
    //  whatever drive the window has open by the time the first one fails.
    outcome = m_context.actions.GetDriveImages().ReadDiskToImage (TextEncoding::WideToNarrow (link), number, picked.wstring(), false, forceVerify, [this, picked, forceVerify, automatic] (const LinkOperation & operation, const std::string & link, int drive)
    {
        std::filesystem::path  woz = picked;

        //  The job window's tab for the read offers what to do next.
        woz.replace_extension (L".woz");

        m_context.linkJobs.SetOffer (link, [this, link, drive, woz]() { CaptureToImage (TextEncoding::NarrowToWide (link), drive, woz); }, [this, link, drive, picked, forceVerify, automatic]()
        {
            CassoExplorerActions::Outcome  again = m_context.actions.GetDriveImages().ReadDiskToImage (link, drive, picked.wstring(), true, forceVerify, nullptr, nullptr, automatic);

            if (!again.Succeeded())
            {
                m_context.window.ShowMessage (again.message, MB_ICONERROR);
            }

            m_context.cassoLinkManager.HandleConnectionChanged();
        });
    }, isAuto ? std::function<void()>() : [this, target, picked] () { OfferRawCapture (target, picked); }, automatic);

    if (!outcome.Succeeded())
    {
        m_context.window.ShowMessage (outcome.message, MB_ICONERROR);
    }

    m_context.cassoLinkManager.HandleConnectionChanged();

Error:
    IGNORE_RETURN_VALUE (hr, S_OK);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkDriveManager::OfferRawCapture
//
//  After Create image saves a sector image, a disk with a sign of copy
//  protection that the Full Send options check is offered a raw capture,
//  as a WOZ beside the sector image, which isn't removed.
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkDriveManager::OfferRawCapture (const Location & drive, const std::filesystem::path & image)
{
    HRESULT                hr       = S_OK;
    std::vector<Byte>      bytes;
    std::wstring           question;
    std::filesystem::path  woz      = image;
    bool                   isLikely = false;



    hr = m_context.browser.GetOperations().GetFileIo().ReadAllBytes (TextEncoding::WideToNarrow (image.wstring()), bytes);
    BAIL_OUT_IF (FAILED (hr), S_OK);

    isLikely = FullSendProtection::IsLikelyProtected (bytes, TextEncoding::WideToNarrow (image.filename().wstring()), m_context.prefs.fullSendProtection);
    BAIL_OUT_IF (!isLikely, S_OK);

    question = std::format (L"This disk may be copy-protected and may not boot successfully as a {} image. Would you like to capture in raw mode, which is compatible with copy protection?",
                            image.extension().wstring());

    if (DxuiMessageBox (m_context.window.GetHwnd(), m_context.theme, question.c_str(), L"Create image", MB_YESNO | MB_ICONQUESTION, { L"Yes", L"No" }) == IDYES)
    {
        CaptureRawDisk (drive, woz.replace_extension (L".woz").filename().wstring());
    }

Error:
    IGNORE_RETURN_VALUE (hr, S_OK);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkDriveManager::CaptureRawDisk
//
//  A linked drive's disk captured raw into a WOZ the user picks, for a
//  copy-protected disk, and the tracks whose reads differ reported when
//  it's done.
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkDriveManager::CaptureRawDisk (const Location & drive, const std::wstring & suggested)
{
    HRESULT                        hr     = S_OK;
    std::filesystem::path          picked;
    bool                           chosen = false;
    Location                       target;
    std::wstring                   link;
    int                            number = 0;
    bool                           found  = false;
    FileDialogSpec                 spec;
    CassoExplorerActions::Outcome  outcome;
    HWND                           owner  = m_context.window.GetHwnd();



    found = TryGetTargetDrive (drive, target, link, number);
    BAIL_OUT_IF (!found, S_OK);

    spec.filters          = { FileDialogFilter { L"WOZ disk images (*.woz)", L"*.woz" } };
    spec.clientGuid       = s_kLinkDiskPickerGuid;
    spec.defaultFileName  = !suggested.empty() ? suggested : std::filesystem::path (ActionsDriveImage::GetDriveImageName (m_context.browser.GetLinks(), TextEncoding::WideToNarrow (link), 6, number)).replace_extension (L".woz").wstring();
    spec.defaultExtension = L"woz";
    spec.title            = std::format (L"Capture raw disk from {}", m_context.browser.GetTreeModel().GetLinkDriveTitle (target.path));
    spec.content          = FileDialogContent::Images;

    hr = m_context.dialogs.PickFileToSave (owner, spec, picked, chosen);
    CHR (hr);
    BAIL_OUT_IF (!chosen, S_OK);

    CaptureToImage (link, number, picked);

Error:
    IGNORE_RETURN_VALUE (hr, S_OK);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkDriveManager::CaptureToImage
//
//  The tracks whose reads differ are reported when the capture is done.
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkDriveManager::CaptureToImage (const std::wstring & link, int number, const std::filesystem::path & image)
{
    CassoExplorerActions::Outcome  outcome;



    //  The job window opens on the capture's tab when it ends, with what it
    //  found.
    outcome = m_context.actions.GetDriveImages().CaptureDisk (TextEncoding::WideToNarrow (link), number, image.wstring(), [this] (const std::wstring &) { m_context.linkJobs.Update(); });

    //  A capture that ran and failed has its reason in the job window.
    if (!outcome.Succeeded() && m_context.linkJobs.HasJobs())
    {
        m_context.linkJobs.ShowWindow();
    }
    else if (!outcome.Succeeded())
    {
        m_context.window.ShowMessage (outcome.message, MB_ICONERROR);
    }

    m_context.cassoLinkManager.HandleConnectionChanged();
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkDriveManager::WriteImageToDisk
//
//  An image file onto the open Apple drive's disk, once the user confirms,
//  since everything on the disk is replaced.
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkDriveManager::WriteImageToDisk (const Location & drive, bool forceVerify)
{
    HRESULT                hr     = S_OK;
    std::filesystem::path  picked;
    bool                   chosen = false;
    bool                   found  = false;
    Location               target;
    std::wstring           link;
    int                    number = 0;
    FileDialogSpec         spec;
    bool                   verify = forceVerify;



    found = TryGetTargetDrive (drive, target, link, number);
    BAIL_OUT_IF (!found, S_OK);

    if (number >= CassoLinkBlockDevices::kFirstDrive)
    {
        WriteImageToBlockDevice (target, link, number, forceVerify);
        BAIL_OUT_IF (true, S_OK);
    }

    spec.filters        = { FileDialogFilter { L"Disk images (*.dsk, *.do, *.po, *.d13, *.woz, *.nib, *.nb2)", L"*.dsk;*.do;*.po;*.d13;*.woz;*.nib;*.nb2" },
                            FileDialogFilter { L"All files (*.*)", L"*.*" } };
    spec.clientGuid     = s_kLinkDiskPickerGuid;
    spec.title          = std::format (L"Write image to {}", m_context.browser.GetTreeModel().GetLinkDriveTitle (target.path));
    spec.content        = FileDialogContent::Images;
    spec.verify         = &verify;
    spec.verifyLabel    = L"Verify: read the disk back and compare";
    spec.receivingDrive = ReceivingDrive { ReceivingDriveKind::Floppy525, 0, true };
    spec.listedTerms    = { L"5.25\"", L"140K (16-sector)", L"114K (13-sector)" };

    hr = m_context.dialogs.PickFileToOpen (m_context.window.GetHwnd(), spec, picked, chosen);
    CHR (hr);
    BAIL_OUT_IF (!chosen, S_OK);

    StartImageWrite (target, picked.wstring(), verify);

Error:
    IGNORE_RETURN_VALUE (hr, S_OK);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkDriveManager::StartImageWrite
//
//  The drive's boot sector is read first, so the one confirmation can warn
//  when the disk is the link disk the Apple started from: writing over it
//  does not end the link, but no disk is left to start it from again.
//
//  An image onto a linked Apple's drive: the drive is checked for the
//  link disk, the user confirms, and the write is queued.
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkDriveManager::StartImageWrite (const Location & drive, const std::wstring & imagePath, bool forceVerify)
{
    HRESULT       hr     = S_OK;
    std::wstring  link;
    int           slot   = 0;
    int           number = 0;
    std::wstring  title  = m_context.browser.GetTreeModel().GetLinkDriveTitle (drive.path);
    std::wstring  file   = std::filesystem::path (imagePath).filename().wstring();
    std::string   name;



    if (!TreeModel::TryParseLinkId (drive.path, link, slot, number) || number == 0)
    {
        return;
    }

    if (number >= CassoLinkBlockDevices::kFirstDrive)
    {
        StartBlockImageWrite (drive, link, number, imagePath, forceVerify);
        return;
    }

    name = TextEncoding::WideToNarrow (link);

    if (IsDriveBusy (name, number, slot))
    {
        return;
    }

    hr = m_context.actions.GetAppleDrive().CheckLinkDisk (name, number, [this, name, number, slot, link, title, file, imagePath, forceVerify] (bool linkDisk, HRESULT result)
    {
        std::wstring                   message;
        std::wstring                   quoted  = file.find (L' ') != std::wstring::npos ? std::format (L"\"{}\"", file) : file;
        CassoExplorerActions::Outcome  outcome;

        if (FAILED (result))
        {
            m_context.window.ShowMessage (std::format (L"The disk in {} could not be read, so it was not written.", title), MB_ICONERROR);
            return;
        }

        message = linkDisk
                ? std::format (L"{} has the CassoLink disk this Apple started from. Overwriting it does not end the connection, "
                               L"but the Apple cannot start CassoLink from that disk again until you choose Write CassoLink to disk."
                               L"\n\nOverwrite {} with {}?", title, title, file)
                : std::format (L"Write {} to {} on {}?\n\nEverything on that disk will be overwritten.", quoted, TreeModel::GetLinkDriveLabel (slot, number), DescribeConnection (link));

        if (DxuiMessageBox (m_context.window.GetHwnd(), m_context.theme, message.c_str(), L"Write image",
                            MB_OKCANCEL | MB_ICONWARNING | MB_DEFBUTTON2, { L"Write", L"Cancel" }) != IDOK)
        {
            return;
        }

        if (IsDriveBusy (name, number, slot))
        {
            return;
        }

        outcome = m_context.actions.GetDriveImages().WriteImageToAppleDrive (name, number, imagePath, forceVerify);

        if (!outcome.Succeeded())
        {
            m_context.window.ShowMessage (outcome.message, MB_ICONERROR);
        }
    });

    if (FAILED (hr))
    {
        m_context.window.ShowMessage (L"CassoLink could not be started.", MB_ICONERROR);
    }

    m_context.cassoLinkManager.HandleConnectionChanged();
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkDriveManager::IsDriveBusy
//
//  A busy drive starts nothing and queues nothing: the disk in it could
//  change before a queued write ran.
//
////////////////////////////////////////////////////////////////////////////////

bool CassoLinkDriveManager::IsDriveBusy (const std::string & name, int number, int slot)
{
    CassoLinkConnections  * links = m_context.browser.GetLinks();
    bool                    busy  = links != nullptr && links->IsDriveBusy (name, number);



    if (busy)
    {
        m_context.window.ShowMessage (std::format (L"Can't write the image now, {} is busy.", TreeModel::GetLinkDriveLabel (slot, number)), MB_ICONWARNING);
    }

    return busy;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkDriveManager::TryGetSelectedLinkDrive
//
//  A drive row's path is the drive's id.
//
//  The drive of the one drive row selected while the list is on a linked
//  machine. The image commands run on it, and dragging it drags its disk,
//  as for the drive's node in the tree.
//
////////////////////////////////////////////////////////////////////////////////

bool CassoLinkDriveManager::TryGetSelectedLinkDrive (Location & outDrive) const
{
    const std::vector<int>  & selected = m_context.browser.GetSelectedRows();
    std::wstring              link;
    std::wstring              id;
    int                       slot     = 0;
    int                       drive    = 0;
    bool                      found    = IsOnLinkedMachine() && selected.size() == 1 && selected[0] >= 0 && (size_t) selected[0] < m_context.browser.GetRows().size();



    if (found)
    {
        id    = m_context.browser.GetRows()[(size_t) selected[0]].hostPath;
        found = TreeModel::TryParseLinkId (id, link, slot, drive) && drive != 0;
    }

    if (found)
    {
        outDrive = Location::MakeAppleDrive (id, std::string());
    }

    return found;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkDriveManager::TryGetTargetDrive
//
//  The drive a whole-disk command works on: the one given, as from a drive's
//  menu, else the open drive, else the drive row selected on its machine.
//  The list stays where it is.
//
////////////////////////////////////////////////////////////////////////////////

bool CassoLinkDriveManager::TryGetTargetDrive (const Location & drive, Location & outDrive, std::wstring & outLink, int & outNumber) const
{
    int  slot = 0;



    outDrive = drive;

    if (outDrive.path.empty() && m_context.browser.IsAppleDriveOpen())
    {
        outDrive = Location::MakeAppleDrive (m_context.browser.GetLocation().path, std::string());
    }
    else if (outDrive.path.empty() && !TryGetSelectedLinkDrive (outDrive))
    {
        return false;
    }

    return TreeModel::TryParseLinkId (outDrive.path, outLink, slot, outNumber) && outNumber != 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkDriveManager::IsOnLinkedMachine
//
//  The list on a linked Apple, which lists its drives, rather than on one of
//  the drives.
//
////////////////////////////////////////////////////////////////////////////////

bool CassoLinkDriveManager::IsOnLinkedMachine() const
{
    Location      shown = m_context.browser.GetLocation();
    std::wstring  link;
    int           slot  = 0;
    int           drive = 0;



    return shown.kind == Location::Kind::Root && TreeModel::TryParseLinkId (shown.path, link, slot, drive) && drive == 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkDriveManager::OpenSelectedLinkDrive
//
//  The image commands run on the open drive, so a drive selected on its
//  machine is opened first, as its context menu opens it.
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkDriveManager::OpenSelectedLinkDrive()
{
    Location  drive;



    if (!m_context.browser.IsAppleDriveOpen() && TryGetSelectedLinkDrive (drive))
    {
        m_context.addressBar.GoToLocation (drive);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkDriveManager::SaveLinkToDisk
//
//  The link's boot disk onto the open Apple drive, once the user confirms,
//  since everything on the disk is replaced.
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkDriveManager::SaveLinkToDisk (const Location & drive)
{
    std::wstring                   message;
    Location                       target;
    std::wstring                   link;
    int                            number  = 0;
    CassoExplorerActions::Outcome  outcome;



    if (!TryGetTargetDrive (drive, target, link, number))
    {
        return;
    }

    message = std::format (L"Overwrite {} with CassoLink?\n\nEverything on the disk is replaced, and the Apple then starts CassoLink when it boots from the disk.",
                           m_context.browser.GetTreeModel().GetLinkDriveTitle (target.path));

    if (DxuiMessageBox (m_context.window.GetHwnd(), m_context.theme, message.c_str(), L"Write CassoLink to disk",
                        MB_OKCANCEL | MB_ICONWARNING | MB_DEFBUTTON2, { L"Overwrite", L"Cancel" }) != IDOK)
    {
        return;
    }

    outcome = m_context.actions.GetLinkDisks().SaveLinkToDisk (TextEncoding::WideToNarrow (link), number);

    if (!outcome.Succeeded())
    {
        m_context.window.ShowMessage (outcome.message, MB_ICONERROR);
    }

    m_context.cassoLinkManager.HandleConnectionChanged();
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkDriveManager::FormatAppleDisk
//
//  A linked drive's disk formatted, from the format dialog's choices, once
//  the user confirms that everything on it is erased. The list stays where
//  it is; the drive's row shows the new disk when the write finishes.
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkDriveManager::FormatAppleDisk (const Location & location)
{
    wchar_t                              temp[MAX_PATH] = {};
    std::wstring                         link;
    int                                  slot           = 0;
    int                                  number         = 0;
    std::wstring                         drive;
    std::wstring                         message;
    CassoExplorerNewDiskDialog::Outcome  choice;
    CassoExplorerActions::Outcome        outcome;



    if (!TreeModel::TryParseLinkId (location.path, link, slot, number) || number == 0 || GetTempPathW (MAX_PATH, temp) == 0)
    {
        return;
    }

    drive  = m_context.browser.GetTreeModel().GetLinkDriveTitle (location.path);
    choice = CassoExplorerNewDiskDialog::Ask (m_context.window.GetHwnd(), m_context.theme, true, {}, CassoExplorerNewDiskChoices::kFormatDos33, drive, true);

    if (!choice.confirmed || !m_context.imageTools.TryPrepareBootDisk (choice.request))
    {
        return;
    }

    message = std::format (L"Format the disk in {}? Everything on it will be erased.", drive);

    if (DxuiMessageBox (m_context.window.GetHwnd(), m_context.theme, message.c_str(), L"Format", MB_OKCANCEL | MB_ICONWARNING | MB_DEFBUTTON2, { L"Format", L"Cancel" }) != IDOK)
    {
        return;
    }

    outcome = m_context.actions.GetDriveImages().FormatAppleDrive (TextEncoding::WideToNarrow (link), number, choice.request, std::wstring (temp).substr (0, wcslen (temp) - 1));

    if (!outcome.Succeeded())
    {
        m_context.window.ShowMessage (outcome.message, MB_ICONERROR);
    }

    m_context.cassoLinkManager.HandleConnectionChanged();
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkDriveManager::KrunchAppleDisk
//
//  A linked drive's Apple Pascal disk krunched, with no confirmation, as an
//  image's is: no file is lost, and the files move on the Apple, so the disk
//  is whole after a link that drops partway.
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkDriveManager::KrunchAppleDisk (const Location & location)
{
    std::wstring                    link;
    int                             slot      = 0;
    int                             number    = 0;
    std::string                     name;
    std::shared_ptr<LinkOperation>  operation;
    CassoExplorerActions::Outcome   outcome;



    if (!TreeModel::TryParseLinkId (location.path, link, slot, number) || number == 0)
    {
        return;
    }

    name    = TextEncoding::WideToNarrow (link);
    outcome = m_context.actions.GetDriveImages().KrunchAppleDrive (name, number, &operation);

    if (!outcome.Succeeded())
    {
        m_context.window.ShowMessage (outcome.message, MB_ICONERROR);
    }
    else if (operation != nullptr)
    {
        m_krunchMap = KrunchMapDialog::Open (m_context.window.GetHwnd(), m_context.theme, operation, m_context.browser.GetTreeModel().GetLinkDriveTitle (location.path), [this, name]()
        {
            CassoLinkSession  * session = (m_context.app.links != nullptr) ? m_context.app.links->GetSession (name) : nullptr;

            if (session != nullptr)
            {
                session->Cancel();
            }
        });
    }

    m_context.cassoLinkManager.HandleConnectionChanged();
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkDriveManager::SaveLinkDiskImage
//
//  The link's boot disk as an image file on the PC, for an emulator, at the
//  link's speed.
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkDriveManager::SaveLinkDiskImage (const std::string & name)
{
    HRESULT                        hr     = S_OK;
    std::filesystem::path          picked;
    bool                           chosen = false;
    FileDialogSpec                 spec;
    CassoLinkSettings              link;
    CassoExplorerActions::Outcome  outcome;



    for (const CassoLinkSettings & settings : m_context.app.links->GetLinks())
    {
        if (settings.name == name)
        {
            link = settings;
        }
    }

    spec.filters          = { FileDialogFilter { L"5.25-inch disk images (*.dsk)", L"*.dsk" },
                              FileDialogFilter { L"3.5-inch disk images (*.po)",   L"*.po" } };
    spec.clientGuid       = s_kLinkDiskPickerGuid;
    spec.defaultFileName  = L"CassoLink.dsk";
    spec.defaultExtension = L"dsk";
    spec.title            = L"Save CassoLink disk image";
    spec.content          = FileDialogContent::Images;

    hr = m_context.dialogs.PickFileToSave (m_context.window.GetHwnd(), spec, picked, chosen);
    CHR (hr);
    BAIL_OUT_IF (!chosen, S_OK);

    outcome = m_context.actions.GetLinkDisks().SaveLinkDiskImage (picked.wstring(), link);

    if (!outcome.Succeeded())
    {
        m_context.window.ShowMessage (outcome.message, MB_ICONERROR);
    }

Error:
    IGNORE_RETURN_VALUE (hr, S_OK);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkDriveManager::SaveLinkProDosDisk
//
//  The user's ProDOS disk and the file the new disk is saved to are chosen
//  in one dialog, and Save makes the disk.
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkDriveManager::SaveLinkProDosDisk (const std::string & name)
{
    std::filesystem::path          users;
    std::filesystem::path          picked;
    bool                           chosen = false;
    CassoLinkSettings              link;
    CassoExplorerActions::Outcome  outcome;



    for (const CassoLinkSettings & settings : m_context.app.links->GetLinks())
    {
        if (settings.name == name)
        {
            link = settings;
        }
    }

    chosen = ChooseProDosDisk (L"Make CassoLink virtual drives disk", GetProDosDiskNote(), L"Save", false, users, &picked);

    if (chosen)
    {
        outcome = m_context.actions.GetLinkDisks().SaveLinkProDosDisk (users.wstring(), picked.wstring(), link);
    }

    if (chosen && !outcome.Succeeded())
    {
        m_context.window.ShowMessage (outcome.message, MB_ICONERROR);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkDriveManager::GetProDosDiskNote
//
////////////////////////////////////////////////////////////////////////////////

std::wstring CassoLinkDriveManager::GetProDosDiskNote()
{
    return L"This boot disk contains a ProDOS driver that allows an Apple to access virtual drives via a CassoLink connection to "
           L"Casso Explorer. Edit the CassoLink connection to configure the virtual drives connected to it.\n\n"
           L"Select a ProDOS disk with PRODOS and BASIC.SYSTEM to use as the template for the virtual drives disk.";
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkDriveManager::GetOverwriteTarget
//
//  A linked drive as an overwrite button lists it: "5.25 drive (140K)
//  S6,D1", with its volume in parentheses once known.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring CassoLinkDriveManager::GetOverwriteTarget (const std::wstring & driveId) const
{
    LinkTreeEntry::Drive  drive;
    std::wstring          name;
    int                   slot   = 0;
    int                   number = 0;
    std::wstring          target;



    if (m_context.browser.GetTreeModel().TryGetLinkDrive (driveId, drive))
    {
        target = TreeModel::GetLinkDriveName (drive);

        if (!drive.empty && !drive.thirteenSector && !drive.volume.empty())
        {
            target += L" (" + drive.volume + L")";
        }
    }
    else if (TreeModel::TryParseLinkId (driveId, name, slot, number))
    {
        target = TreeModel::GetLinkDriveLabel (slot, number);
    }

    return target;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkDriveManager::ChooseProDosDisk
//
//  The user's ProDOS disk that a CassoLink virtual drives disk is made from,
//  from the disks used before or by Browse. A chosen disk is put first in the
//  list. With outSavePath, the same dialog also has the file the new disk is
//  saved to. False when canceled.
//
////////////////////////////////////////////////////////////////////////////////

bool CassoLinkDriveManager::ChooseProDosDisk (const std::wstring & title, const std::wstring & note, const std::wstring & confirm, bool destructive, std::filesystem::path & outDisk, std::filesystem::path * outSavePath)
{
    CassoLinkProDosDialog::Request  request;
    std::wstring                    disk;
    std::wstring                    savePath;
    bool                            chosen = false;



    request.title   = title;
    request.note    = note;
    request.confirm     = confirm;
    request.destructive = destructive;
    request.history = m_context.prefs.linkProDosDisks;

    request.checkDisk   = [this] (const std::wstring & path) { return m_context.actions.GetLinkDisks().CheckLinkProDosTemplate (path); };
    request.isDirectory = [] (const std::wstring & path)
    {
        std::error_code  ec;



        return std::filesystem::is_directory (path, ec);
    };
    request.browse  = [this] (HWND owner, std::wstring & ioDisk)
    {
        HRESULT                hr     = S_OK;
        FileDialogSpec         spec;
        std::filesystem::path  picked;
        bool                   picks  = false;



        spec.filters       = { FileDialogFilter { L"ProDOS disk images (*.dsk, *.do, *.po, *.2mg, *.hdv)", L"*.dsk;*.do;*.po;*.2mg;*.hdv" },
                               FileDialogFilter { L"All files (*.*)", L"*.*" } };
        spec.clientGuid    = s_kLinkDiskPickerGuid;
        spec.title         = L"Choose your ProDOS disk, with PRODOS and BASIC.SYSTEM";
        spec.content       = FileDialogContent::Images;
        spec.startInCasso  = true;
        spec.initialSearch = L"prodos";

        hr = m_context.dialogs.PickFileToOpen (owner, spec, picked, picks);

        if (SUCCEEDED (hr) && picks)
        {
            ioDisk = picked.wstring();
        }

        return SUCCEEDED (hr) && picks;
    };

    if (outSavePath != nullptr)
    {
        request.saveBrowse = [this] (HWND owner, std::wstring & ioPath)
        {
            HRESULT                hr     = S_OK;
            FileDialogSpec         spec;
            std::filesystem::path  picked;
            bool                   picks  = false;



            spec.filters          = { FileDialogFilter { L"5.25-inch disk images (*.dsk)", L"*.dsk" },
                                      FileDialogFilter { L"3.5-inch disk images (*.po)",   L"*.po" } };
            spec.clientGuid       = s_kLinkDiskPickerGuid;
            spec.defaultFileName  = ioPath.empty() ? std::wstring (L"CassoLink ProDOS.dsk") : std::filesystem::path (ioPath).filename().wstring();
            spec.defaultExtension = L"dsk";
            spec.title            = L"Save CassoLink virtual drives disk";
            spec.content          = FileDialogContent::Images;

            hr = m_context.dialogs.PickFileToSave (owner, spec, picked, picks);

            if (SUCCEEDED (hr) && picks)
            {
                ioPath = picked.wstring();
            }

            return SUCCEEDED (hr) && picks;
        };
    }

    chosen = CassoLinkProDosDialog::Choose (m_context.window.GetHwnd(), m_context.theme, request, disk, savePath);

    if (chosen)
    {
        m_context.prefs.RememberLinkProDosDisk (disk);
        outDisk = disk;

        if (outSavePath != nullptr)
        {
            *outSavePath = savePath;
        }
    }

    return chosen;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkDriveManager::SaveLinkProDosToDisk
//
//  The CassoLink ProDOS disk, made from the user's ProDOS disk, onto the
//  open Apple drive once the user confirms, with no image file saved
//  first.
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkDriveManager::SaveLinkProDosToDisk (const Location & drive)
{
    HRESULT                        hr      = S_OK;
    std::filesystem::path          users;
    std::wstring                   title;
    Location                       target;
    std::wstring                   link;
    int                            number  = 0;
    CassoExplorerActions::Outcome  outcome;



    BAIL_OUT_IF (!TryGetTargetDrive (drive, target, link, number), S_OK);

    title = L"Overwrite " + GetOverwriteTarget (target.path);

    BAIL_OUT_IF (!ChooseProDosDisk (L"Write CassoLink virtual drives disk", GetProDosDiskNote(), title, true, users), S_OK);

    outcome = m_context.actions.GetLinkDisks().SaveLinkProDosToDisk (TextEncoding::WideToNarrow (link), number, users.wstring());

    if (!outcome.Succeeded())
    {
        m_context.window.ShowMessage (outcome.message, MB_ICONERROR);
    }

    m_context.cassoLinkManager.HandleConnectionChanged();

Error:
    IGNORE_RETURN_VALUE (hr, S_OK);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkDriveManager::SaveLinkSosDisk
//
//  The user's SOS disk is picked first, then where the new disk goes.
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkDriveManager::SaveLinkSosDisk (const std::string & name)
{
    HRESULT                        hr     = S_OK;
    std::filesystem::path          users;
    std::filesystem::path          picked;
    bool                           chosen = false;
    FileDialogSpec                 spec;
    CassoLinkSettings              link;
    CassoExplorerActions::Outcome  outcome;



    for (const CassoLinkSettings & settings : m_context.app.links->GetLinks())
    {
        if (settings.name == name)
        {
            link = settings;
        }
    }

    spec.filters       = { FileDialogFilter { L"140K disk images (*.dsk, *.do, *.po)", L"*.dsk;*.do;*.po" },
                           FileDialogFilter { L"All files (*.*)", L"*.*" } };
    spec.clientGuid    = s_kLinkDiskPickerGuid;
    spec.title         = L"Choose your SOS disk, with SOS.KERNEL and SOS.DRIVER";
    spec.content       = FileDialogContent::Images;
    spec.startInCasso  = true;
    spec.initialSearch = L"sos";

    hr = m_context.dialogs.PickFileToOpen (m_context.window.GetHwnd(), spec, users, chosen);
    CHR (hr);
    BAIL_OUT_IF (!chosen, S_OK);

    spec                  = FileDialogSpec();
    spec.filters          = { FileDialogFilter { L"Disk images (*.dsk)", L"*.dsk" } };
    spec.clientGuid       = s_kLinkDiskPickerGuid;
    spec.defaultFileName  = L"CassoLink SOS.dsk";
    spec.defaultExtension = L"dsk";
    spec.title            = L"Save CassoLink SOS disk";
    spec.content          = FileDialogContent::Images;

    hr = m_context.dialogs.PickFileToSave (m_context.window.GetHwnd(), spec, picked, chosen);
    CHR (hr);
    BAIL_OUT_IF (!chosen, S_OK);

    outcome = m_context.actions.GetLinkDisks().SaveLinkSosDisk (users.wstring(), picked.wstring(), link);

    if (!outcome.Succeeded())
    {
        m_context.window.ShowMessage (outcome.message, MB_ICONERROR);
    }

Error:
    IGNORE_RETURN_VALUE (hr, S_OK);
}
