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
#include "CassoExplorer/CassoLinkDiskDialog.h"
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

        m_context.linkJobs.SetOffer (link, operation, [this, link, drive, woz]() { CaptureToImage (TextEncoding::NarrowToWide (link), drive, woz); }, [this, link, drive, picked, forceVerify, automatic]()
        {
            CassoExplorerActions::Outcome  again = m_context.actions.GetDriveImages().ReadDiskToImage (link, drive, picked.wstring(), true, forceVerify, nullptr, nullptr, automatic);

            if (!again.Succeeded())
            {
                m_context.window.ShowMessage (again.message, MB_ICONERROR);
            }

            m_context.cassoLinkManager.HandleConnectionChanged();
        });

        m_context.linkJobs.Update();
        m_context.linkJobs.Show (link, true);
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

    spec.filters        = { FileDialogFilter { L"Disk images (*.dsk, *.do, *.po, *.d13, *.woz, *.nib, *.nb2, *.app)", L"*.dsk;*.do;*.po;*.d13;*.woz;*.nib;*.nb2;*.app" },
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
                ? std::format (L"{} has the CassoLink disk this computer started from. Overwriting it does not end the connection, "
                               L"but the computer cannot start CassoLink from that disk again until you choose Write CassoLink to disk."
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
//  CassoLinkDriveManager::GetOverwriteTarget
//
//  A linked drive as an overwrite button lists it: "Slot 6, Drive 1", with
//  its volume in parentheses once known.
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
        target = drive.isBlockDevice ? TreeModel::GetBlockDeviceLabel (drive) : TreeModel::GetLinkDriveLabel (drive.slot, drive.drive);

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
//  CassoLinkDriveManager::TryFindLink
//
////////////////////////////////////////////////////////////////////////////////

bool CassoLinkDriveManager::TryFindLink (const std::string & name, CassoLinkSettings & outSettings) const
{
    bool  found = false;



    if (m_context.app.links == nullptr)
    {
        return false;
    }

    for (const CassoLinkSettings & settings : m_context.app.links->GetLinks())
    {
        if (settings.name == name)
        {
            outSettings = settings;
            found       = true;
        }
    }

    return found;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkDriveManager::WriteLinkDisk
//
//  A CassoLink disk onto a linked drive, chosen in the CassoLink disk dialog
//  and confirmed, since everything on the disk is replaced.
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkDriveManager::WriteLinkDisk (const Location & drive)
{
    HRESULT                  hr        = S_OK;
    Location                 target;
    std::wstring             link;
    int                      number    = 0;
    CassoLinkSettings        settings;
    LinkTreeEntry::Drive     entry;
    LinkDiskChoices::Target  where     = LinkDiskChoices::Target::FloppyDrive;
    LinkDiskChoices::Kind    kind      = LinkDiskChoices::Kind::AppleIIBoot;
    LinkDiskChoices::Size    size      = LinkDiskChoices::Size::Disk525;
    std::wstring             usersDisk;
    std::wstring             message;
    bool                     chosen    = false;



    BAIL_OUT_IF (!TryGetTargetDrive (drive, target, link, number), S_OK);
    BAIL_OUT_IF (!TryFindLink (TextEncoding::WideToNarrow (link), settings), S_OK);

    //  The drive sets the disk's size, so the dialog has no size row.
    if (m_context.browser.GetTreeModel().TryGetLinkDrive (target.path, entry) && entry.isBlockDevice)
    {
        where = LinkDiskChoices::Target::BlockDrive;
        size  = LinkDiskChoices::Size::Disk35;
    }

    chosen = ChooseLinkDisk (L"Write CassoLink disk", L"Write", true, LinkDiskChoices::Build (settings.transport, where), size, false, kind, usersDisk);
    BAIL_OUT_IF (!chosen, S_OK);

    message = std::format (L"Overwrite {} with the CassoLink disk?\n\nEverything on the disk is replaced.", m_context.browser.GetTreeModel().GetLinkDriveTitle (target.path));

    BAIL_OUT_IF (DxuiMessageBox (m_context.window.GetHwnd(), m_context.theme, message.c_str(), L"Write CassoLink disk",
                                 MB_OKCANCEL | MB_ICONWARNING | MB_DEFBUTTON2, { L"Overwrite", L"Cancel" }) != IDOK, S_OK);

    StartLinkDiskWrite (m_context.browser.GetTreeModel().GetLinkDriveTitle (target.path), settings.name, number, kind, usersDisk);

Error:
    IGNORE_RETURN_VALUE (hr, S_OK);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkDriveManager::StartLinkDiskWrite
//
//  The write job for the disk. A drive with no disk in it when the job runs
//  calls onNoDisk, or with none, gets an error with Try again, which starts
//  the write again, and Cancel. The error opens after the job's completion,
//  not during it.
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkDriveManager::StartLinkDiskWrite (
    const std::wstring     & title,
    const std::string      & link,
    int                      number,
    LinkDiskChoices::Kind    kind,
    const std::wstring     & usersDisk,
    std::function<void()>    onNoDisk,
    bool                     showJobWindow)
{
    CassoExplorerActions::Outcome  outcome;



    //  A write with no job window is the wizard's: the wizard reads its
    //  result and the empty drive, so no message box opens for either.
    if (!showJobWindow)
    {
        m_context.app.links->SetQuietWrite (link);

        if (!onNoDisk)
        {
            onNoDisk = []() {};
        }
    }

    if (!onNoDisk)
    {
        onNoDisk = [this, title, link, number, kind, usersDisk]()
        {
            m_context.cassoLinkManager.Defer ([this, title, link, number, kind, usersDisk]()
            {
                std::wstring  message = std::format (L"There's no disk in {}.\n\nPut a disk in the drive, then choose Try again.", title);

                if (DxuiMessageBox (m_context.window.GetHwnd(), m_context.theme, message.c_str(), L"Write CassoLink disk",
                                    MB_RETRYCANCEL | MB_ICONERROR, { L"Try again", L"Cancel" }) == IDRETRY)
                {
                    StartLinkDiskWrite (title, link, number, kind, usersDisk);
                }
            });
        };
    }

    switch (kind)
    {
        case LinkDiskChoices::Kind::AppleIIBoot:
            outcome = m_context.actions.GetLinkDisks().SaveLinkToDisk (link, number, std::move (onNoDisk));
            break;

        case LinkDiskChoices::Kind::ProDosVirtualDrives:
            outcome = m_context.actions.GetLinkDisks().SaveLinkProDosToDisk (link, number, usersDisk, std::move (onNoDisk));
            break;

        case LinkDiskChoices::Kind::Apple3Boot:
            outcome = m_context.actions.GetLinkDisks().SaveLinkSosToDisk (link, number, usersDisk, std::move (onNoDisk));
            break;
    }

    //  CassoLinkJobManager::Update reads the pending jobs on the window's
    //  thread, so the job just submitted isn't tracked yet.
    if (!showJobWindow && outcome.Succeeded())
    {
        m_context.linkJobs.HideNextJobWindow (link);
    }

    if (!outcome.Succeeded() && !showJobWindow)
    {
        m_context.app.links->FailWrite (link, outcome.message);
    }
    else if (!outcome.Succeeded())
    {
        m_context.window.ShowMessage (outcome.message, MB_ICONERROR);
    }

    m_context.cassoLinkManager.HandleConnectionChanged();
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkDriveManager::SaveLinkDisk
//
//  A CassoLink disk as an image file on the PC, for an emulator or to write
//  to a disk some other way: the disk and the file it goes to are chosen in
//  the CassoLink disk dialog, and Save makes it.
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkDriveManager::SaveLinkDisk (const std::string & name)
{
    CassoLinkSettings  settings;



    if (TryFindLink (name, settings))
    {
        SaveLinkDisk (m_context.app.links->GetDiskSettings (name));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkDriveManager::SaveLinkDisk
//
//  The default settings, a serial cable at 115,200 baud, make the disk for an
//  Apple with no connection yet.
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkDriveManager::SaveLinkDisk (const CassoLinkSettings & settings)
{
    HRESULT                        hr        = S_OK;
    LinkDiskChoices::Kind          kind      = LinkDiskChoices::Kind::AppleIIBoot;
    LinkDiskChoices::Size          size      = LinkDiskChoices::Size::Disk525;
    std::wstring                   usersDisk;
    std::wstring                   picked;
    bool                           chosen    = false;
    CassoExplorerActions::Outcome  outcome;



    chosen = ChooseLinkDisk (L"Save CassoLink disk image", L"Save", false, LinkDiskChoices::Build (settings.transport, LinkDiskChoices::Target::ImageFile), size, true, kind, usersDisk, &picked);
    BAIL_OUT_IF (!chosen, S_OK);

    switch (kind)
    {
        case LinkDiskChoices::Kind::AppleIIBoot:
            outcome = m_context.actions.GetLinkDisks().SaveLinkDiskImage (picked, size, settings);
            break;

        case LinkDiskChoices::Kind::ProDosVirtualDrives:
            outcome = m_context.actions.GetLinkDisks().SaveLinkProDosDisk (usersDisk, picked, size, settings);
            break;

        case LinkDiskChoices::Kind::Apple3Boot:
            outcome = m_context.actions.GetLinkDisks().SaveLinkSosDisk (usersDisk, picked, settings);
            break;
    }

    if (!outcome.Succeeded())
    {
        m_context.window.ShowMessage (outcome.message, MB_ICONERROR);
    }

Error:
    IGNORE_RETURN_VALUE (hr, S_OK);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkDriveManager::ChooseLinkDisk
//
//  Saving to a file, the size starts at ioSize and is chosen in the dialog.
//  Writing to a drive, ioSize is the drive's, shown disabled when showSize
//  is set.
//
////////////////////////////////////////////////////////////////////////////////

bool CassoLinkDriveManager::ChooseLinkDisk (const std::wstring & title, const std::wstring & confirm, bool destructive, const std::vector<LinkDiskChoices::Choice> & choices,
                                            LinkDiskChoices::Size & ioSize, bool showSize, LinkDiskChoices::Kind & outKind, std::wstring & outUsersDisk, std::wstring * outSavePath)
{
    CassoLinkDiskDialog::Request  request;
    CassoLinkDiskDialog::Result   result;
    bool                          chosen = false;



    request.title         = title;
    request.confirm       = confirm;
    request.destructive   = destructive;
    request.choices       = choices;
    request.size          = ioSize;
    request.showSize      = showSize;
    request.prodosHistory = m_context.prefs.linkProDosDisks;
    request.sosHistory    = m_context.prefs.linkSosDisks;
    request.browse        = [this] (HWND owner, LinkDiskChoices::Kind kind, LinkDiskChoices::Size size, std::wstring & ioDisk) { return BrowseUsersDisk (owner, kind, size, ioDisk); };
    request.checkDisk     = [this, showSize] (LinkDiskChoices::Kind kind, LinkDiskChoices::Size size, const std::wstring & disk)
    {
        return (kind == LinkDiskChoices::Kind::Apple3Boot) ? m_context.actions.GetLinkDisks().CheckLinkSosTemplate (disk)
                                                           : m_context.actions.GetLinkDisks().CheckLinkProDosTemplate (disk, size, showSize);
    };

    if (outSavePath != nullptr)
    {
        request.saveBrowse  = [this] (HWND owner, LinkDiskChoices::Kind kind, LinkDiskChoices::Size size, std::wstring & ioPath) { return BrowseSavePath (owner, kind, size, ioPath); };
        request.isDirectory = [] (const std::wstring & path)
        {
            std::error_code  ec;



            return std::filesystem::is_directory (path, ec);
        };
    }

    chosen = CassoLinkDiskDialog::Choose (m_context.window.GetHwnd(), m_context.theme, request, result);

    if (chosen && result.kind == LinkDiskChoices::Kind::ProDosVirtualDrives)
    {
        m_context.prefs.RememberLinkProDosDisk (result.usersDisk);
    }
    else if (chosen && result.kind == LinkDiskChoices::Kind::Apple3Boot)
    {
        m_context.prefs.RememberLinkSosDisk (result.usersDisk);
    }

    if (chosen)
    {
        outKind      = result.kind;
        outUsersDisk = result.usersDisk;
        ioSize       = result.size;
    }

    if (chosen && outSavePath != nullptr)
    {
        *outSavePath = result.savePath;
    }

    return chosen;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkDriveManager::BrowseUsersDisk
//
//  The file picker for the user's ProDOS or SOS disk that a CassoLink disk
//  is made from, filtered to the size's file types.
//
////////////////////////////////////////////////////////////////////////////////

bool CassoLinkDriveManager::BrowseUsersDisk (HWND owner, LinkDiskChoices::Kind kind, LinkDiskChoices::Size size, std::wstring & ioDisk)
{
    HRESULT                hr     = S_OK;
    FileDialogSpec         spec;
    std::filesystem::path  picked;
    bool                   picks  = false;
    bool                   sos    = kind == LinkDiskChoices::Kind::Apple3Boot;



    spec.filters       = { FileDialogFilter { LinkDiskChoices::GetFilterLabel (size), LinkDiskChoices::GetFilterPattern (size) },
                           FileDialogFilter { L"All files (*.*)", L"*.*" } };
    spec.clientGuid    = s_kLinkDiskPickerGuid;
    spec.title         = sos ? L"Choose your SOS disk, with SOS.KERNEL and SOS.DRIVER" : L"Choose your ProDOS disk, with PRODOS and BASIC.SYSTEM";
    spec.content       = FileDialogContent::Images;
    spec.startInCasso  = true;
    spec.initialSearch = sos ? L"sos" : L"prodos";

    hr = m_context.dialogs.PickFileToOpen (owner, spec, picked, picks);

    if (SUCCEEDED (hr) && picks)
    {
        ioDisk = picked.wstring();
    }

    return SUCCEEDED (hr) && picks;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkDriveManager::BrowseSavePath
//
//  The file picker for where a CassoLink disk is saved, filtered to the
//  size's file types.
//
////////////////////////////////////////////////////////////////////////////////

bool CassoLinkDriveManager::BrowseSavePath (HWND owner, LinkDiskChoices::Kind kind, LinkDiskChoices::Size size, std::wstring & ioPath)
{
    HRESULT                hr        = S_OK;
    FileDialogSpec         spec;
    std::filesystem::path  picked;
    bool                   picks     = false;
    const wchar_t        * extension = (size == LinkDiskChoices::Size::Disk35) ? L"po" : L"dsk";
    std::wstring           named     = (kind == LinkDiskChoices::Kind::ProDosVirtualDrives) ? L"CassoLink ProDOS"
                                     : (kind == LinkDiskChoices::Kind::Apple3Boot)          ? L"CassoLink SOS"
                                     :                                                        L"CassoLink";



    spec.filters          = { FileDialogFilter { LinkDiskChoices::GetFilterLabel (size), LinkDiskChoices::GetFilterPattern (size) } };
    spec.clientGuid       = s_kLinkDiskPickerGuid;
    spec.defaultFileName  = ioPath.empty() ? named + L"." + extension : std::filesystem::path (ioPath).filename().wstring();
    spec.defaultExtension = extension;
    spec.title            = L"Save CassoLink disk image";
    spec.content          = FileDialogContent::Images;

    hr = m_context.dialogs.PickFileToSave (owner, spec, picked, picks);

    if (SUCCEEDED (hr) && picks)
    {
        ioPath = picked.wstring();
    }

    return SUCCEEDED (hr) && picks;
}
