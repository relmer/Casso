#include "Pch.h"

#include "Shell/Components/ShellDisks.h"

#include "Devices/Disk/ISavedImageDrive.h"
#include "Devices/Disk/Store/DiskStoreMessages.h"
#include "Devices/Disk/UnsavedDiskReport.h"
#include "Shell/Components/ShellChrome.h"
#include "Shell/Components/ShellDeskScene.h"
#include "Shell/EmulatorShell.h"
#include "Shell/MachineStorage.h"
#include "Shell/SavedImageLoader.h"
#include "Ui/Dialogs/DialogDefinition.h"
#include "Ui/Scene/DeskDrivePlan.h"
#include "resource.h"





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDisks::GetUtf8FileName
//
////////////////////////////////////////////////////////////////////////////////

std::wstring ShellDisks::GetUtf8FileName (const std::string & path)
{
    return fs::path (TextEncoding::Utf8ToWide (path)).filename().wstring();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDisks::ReportRestoredImages
//
////////////////////////////////////////////////////////////////////////////////

void ShellDisks::ReportRestoredImages (const std::vector<RestoredImage> & images)
{
    ForgetLostImages();

    for (const RestoredImage & image : images)
    {
        if (!image.isHardDisk)
        {
            ApplyRealSpeed (FloppyMedium::ThreePointFiveInch, image.slot, image.drive);
        }

        ReportImage (image);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDisks::ReportImage
//
//  A disk's new file is saved in the machine's settings. A disk that another
//  one replaces isn't in the drive for a prompt to be about.
//
////////////////////////////////////////////////////////////////////////////////

void ShellDisks::ReportImage (const RestoredImage & image)
{
    RestoredImage                   question = image;
    std::unique_ptr<RestoredImage>  asked;



    //  The new file isn't the one the drive is on.
    if (image.file == RestoredImageFile::SavedFromHistory)
    {
        m_shell.m_chrome->PostNotice (DiskStoreMessages::FormatLaterChangesSaved (image.path, image.newPath));
        return;
    }

    //  An infobar has a button that saves them. At exit, SaveLostDisksAtExit does.
    if (image.lostId != 0)
    {
        ReportLostDisk (image.lostId);
        return;
    }

    question.imageId = m_shell.m_machine.GetStorage().GetImageId (image.isHardDisk, image.slot, image.drive);

    if (!image.isInDrive || !image.newPath.empty())
    {
        ReportImageSaved (image.isHardDisk, image.slot, image.drive);
    }

    if (!image.isInDrive)
    {
        m_shell.m_chrome->PostNotice (FormatMoved (image));
        return;
    }

    if (!image.newPath.empty())
    {
        SaveNewImagePath (image.isHardDisk, image.slot, image.drive, image.path, image.newPath, true);
    }

    //  For a debugger client the drive has the disk Casso had, saved to a new
    //  file, with no question.
    if (image.file == RestoredImageFile::Changed && m_shell.m_isUnattended)
    {
        PostSavedChangeAnswer (question, ChangeAction::KeepHeld, true);
    }
    else if (image.file == RestoredImageFile::Changed && m_shell.m_hwnd != nullptr)
    {
        asked = std::make_unique<RestoredImage> (question);

        if (PostMessageW (m_shell.m_hwnd, (UINT) AppMessage::ShellSavedDiskAsk, 0, reinterpret_cast<LPARAM> (asked.get())))
        {
            (void) asked.release();
        }
    }
    else if (image.file == RestoredImageFile::Unavailable && image.isInMemory)
    {
        ReportImageInMemory (image.isHardDisk, image.slot, image.drive, image.path);
    }
    else if (image.file == RestoredImageFile::Unavailable || image.file == RestoredImageFile::SavedBeside || image.file == RestoredImageFile::OnlyInMemory)
    {
        m_shell.m_chrome->PostNotice (FormatMoved (image));
    }
    else if (image.file == RestoredImageFile::FileNewer && !image.newPath.empty())
    {
        m_shell.m_chrome->PostNotice (FormatMoved (image));
    }
    else if (image.file == RestoredImageFile::FileNewer)
    {
        ReportImageInMemory (image.isHardDisk, image.slot, image.drive, image.path, true, image.isCut);
    }
    else if (image.file == RestoredImageFile::LostInHistory)
    {
        m_shell.m_chrome->PostNotice (std::format (L"The Wayback Machine couldn't replay part of its history. \"{}\" doesn't have the disk's latest changes, so any made after this point are lost.", GetUtf8FileName (image.path)));
    }
    else if (image.file == RestoredImageFile::LeftInBranch)
    {
        m_shell.m_chrome->PostNotice (DiskStoreMessages::FormatLaterChangesUnsaved (image.path, image.error));
    }
    else if (image.file == RestoredImageFile::LostUnsaved)
    {
        m_shell.m_chrome->PostNotice (std::format (L"\"{}\" doesn't have the disk's latest changes. They were only in the Wayback Machine, and it could not save them before its history was discarded, so they're lost.", GetUtf8FileName (image.path)));
    }
    else if (image.file == RestoredImageFile::NotWritten)
    {
        m_shell.m_chrome->PostNotice (ChangePrompt::FormatUnsaved (image.path));
    }
    else if (image.file == RestoredImageFile::NotEjected)
    {
        m_shell.m_chrome->PostNotice (ChangePrompt::FormatNotEjected (image.path));

        //  The infobar has the button that saves it to a file the user picks.
        if (image.isInMemory)
        {
            ReportImageInMemory (image.isHardDisk, image.slot, image.drive, image.path);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDisks::FormatMoved
//
////////////////////////////////////////////////////////////////////////////////

std::wstring ShellDisks::FormatMoved (const RestoredImage & image)
{
    std::wstring  file  = GetUtf8FileName (image.path);
    std::wstring  copy  = GetUtf8FileName (image.newPath);
    std::wstring  place = ChangePrompt::FormatPlace       (image.path, image.newPath);
    std::wstring  other = ChangePrompt::FormatOtherFolder (image.path, image.newPath);



    if (image.file == RestoredImageFile::Unavailable)
    {
        return std::format (L"\"{}\" couldn't be opened. The disk in the drive was saved as \"{}\"{}.", file, copy, other);
    }

    if (image.file == RestoredImageFile::SavedBeside)
    {
        return std::format (L"\"{}\" couldn't be written. The disk in the drive was saved as \"{}\" {}.", file, copy, place);
    }

    if (image.file == RestoredImageFile::OnlyInMemory)
    {
        return std::format (L"Changes to \"{}\" were only in memory. The disk in the drive was saved as \"{}\" {}, and no changes were made to \"{}\".", file, copy, place, file);
    }

    if (image.file == RestoredImageFile::FileNewer)
    {
        return ChangePrompt::FormatNewerFile (image.path, image.newPath, image.isCut);
    }

    return std::format (L"Another program modified \"{}\". The disk in the drive was saved as \"{}\"{}, and no changes were made to \"{}\".", file, copy, other, file);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDisks::FormatMoved
//
//  A 5.25-inch disk saved to a new file at exit.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring ShellDisks::FormatMoved (const UnsavedDiskReport & disk)
{
    RestoredImage  image;



    image.path    = disk.path;
    image.newPath = disk.copyPath;
    image.isCut   = disk.isCut;
    image.file    = disk.reason == ImageMoveReason::FileNewer     ? RestoredImageFile::FileNewer
                  : disk.reason == ImageMoveReason::NotWritten    ? RestoredImageFile::SavedBeside
                  : disk.reason == ImageMoveReason::FileNotOpened ? RestoredImageFile::Unavailable
                                                                  : RestoredImageFile::Changed;

    return FormatMoved (image);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDisks::FlushImages
//
////////////////////////////////////////////////////////////////////////////////

HRESULT ShellDisks::FlushImages (bool isStateSaved, std::string & outUnsavedPath)
{
    std::vector<MachineStorage::UnsavedImage>  unsaved;
    HRESULT                                    hr      = m_shell.m_machine.GetStorage().FlushImages (ImageFlush::Whole, unsaved);



    outUnsavedPath = unsaved.empty() ? std::string() : unsaved.front().path;

    for (const MachineStorage::UnsavedImage & image : unsaved)
    {
        if (isStateSaved)
        {
            m_shell.m_chrome->PostNotice (ChangePrompt::FormatUnsaved (image.path));
        }
        else if (image.isInMemory)
        {
            ReportImageInMemory (image.isHardDisk, image.slot, image.drive, image.path);
        }
    }

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDisks::FlushImagesAtExit
//
//  A disk's new file is saved in the machine's settings here, since no
//  message is handled after this.
//
////////////////////////////////////////////////////////////////////////////////

void ShellDisks::FlushImagesAtExit (ImageFlush flush, std::vector<MachineStorage::UnsavedImage> & outUnsaved)
{
    MachineStorage                             & storage = m_shell.m_machine.GetStorage();
    HRESULT                                      hr      = S_OK;



    storage.SetImageListener ([this] (const RestoredImage & image)
    {
        SaveNewImagePath (image.isHardDisk, image.slot, image.drive, image.path, image.newPath, false);
        m_shell.ReportAtExit (FormatMoved (image));
    });

    hr = storage.FlushImages (flush, outUnsaved);
    IGNORE_RETURN_VALUE (hr, S_OK);

    storage.SetImageListener (nullptr);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDisks::SaveImagesForDeploy
//
//  The hard disks and 3.5-inch disks, as at exit. Casso goes on running when the
//  deploy fails, so its listener is set again. Fails when a disk's writes are in
//  no file.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT ShellDisks::SaveImagesForDeploy()
{
    HRESULT                                    hr = S_OK;
    std::vector<MachineStorage::UnsavedImage>  unsaved;



    FlushImagesAtExit (ImageFlush::Whole, unsaved);

    hr = SaveUnsavedImagesAtExit (unsaved);

    m_shell.m_machine.GetStorage().SetImageListener ([this] (const RestoredImage & image) { ReportImage (image); });

    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDisks::ReportUnsavedAtExit
//
////////////////////////////////////////////////////////////////////////////////

void ShellDisks::ReportUnsavedAtExit (const std::vector<MachineStorage::UnsavedImage> & unsaved)
{
    for (const MachineStorage::UnsavedImage & image : unsaved)
    {
        m_shell.ReportAtExit (ChangePrompt::FormatUnsaved (image.path));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDisks::SaveUnsavedImagesAtExit
//
//  The file dialog that a 5.25-inch disk has at exit. It opens again when the
//  picked file can't be written. A disk whose dialog is canceled is reported,
//  and the result is then ERROR_CANCELLED, once every disk has had its dialog.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT ShellDisks::SaveUnsavedImagesAtExit (const std::vector<MachineStorage::UnsavedImage> & unsaved)
{
    HRESULT  hrUnsaved = S_OK;



    for (const MachineStorage::UnsavedImage & image : unsaved)
    {
        bool  isSaved  = false;
        bool  isPicked = true;



        while (!isSaved && isPicked)
        {
            std::wstring  chosen;
            std::wstring  error;
            std::string   path;
            HRESULT       hr = S_OK;



            isPicked = m_shell.GetExitPicker() ? m_shell.GetExitPicker() (image.path, chosen)
                                               : AskWhereToSaveLostDisk (image.path, std::string(), chosen, image.isHardDisk ? LostDiskKind::HardDisk : LostDiskKind::Floppy35);

            if (!isPicked)
            {
                break;
            }

            path    = TextEncoding::WideToUtf8 (chosen);
            hr      = m_shell.m_machine.GetStorage().SaveImageAtExit (image.isHardDisk, image.slot, image.drive, path, error);
            isSaved = SUCCEEDED (hr);

            if (!isSaved)
            {
                m_shell.ReportAtExit (error.empty() ? ChangePrompt::FormatNotSaved (chosen) : error);
            }
            else
            {
                SaveNewImagePath (image.isHardDisk, image.slot, image.drive, image.path, path, false);
            }
        }

        if (!isSaved)
        {
            hrUnsaved = HRESULT_FROM_WIN32 (ERROR_CANCELLED);
            ReportUnsavedAtExit ({ image });
        }
    }

    return hrUnsaved;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDisks::SaveLostDisksAtExit
//
////////////////////////////////////////////////////////////////////////////////

void ShellDisks::SaveLostDisksAtExit (bool isAskAllowed)
{
    MachineStorage                                    & storage = m_shell.m_machine.GetStorage();
    std::map<uint64_t, MachineStorage::UnsavedImage>    disks   = storage.GetLostDisks();



    for (const auto & [id, disk] : disks)
    {
        std::string            saved;
        std::wstring           error;
        std::wstring           chosen;
        LostImageQueue::Image  lost     = { disk.isHardDisk, disk.slot, disk.drive, disk.path };
        HRESULT                hr       = storage.SaveLostDisk (id, std::string(), saved, error);
        bool                   isPicked = isAskAllowed;



        lost.isFloppy525 = disk.isDiskIi;

        if (SUCCEEDED (hr))
        {
            m_shell.ReportAtExit (DiskStoreMessages::FormatLaterChangesSaved (disk.path, saved));
        }

        while (FAILED (hr) && isPicked)
        {
            isPicked = m_shell.GetExitPicker() ? m_shell.GetExitPicker() (disk.path, chosen)
                                               : AskWhereToSaveLostDisk (disk.path, GetLostDiskSavePath (disk.path, disk.isWoz), chosen, GetLostDiskKind (lost));

            if (isPicked)
            {
                hr = storage.SaveLostDisk (id, TextEncoding::WideToUtf8 (chosen), saved, error);
            }

            if (isPicked && FAILED (hr))
            {
                m_shell.ReportAtExit (error.empty() ? ChangePrompt::FormatNotSaved (chosen) : error);
            }
        }

        if (FAILED (hr))
        {
            m_shell.ReportAtExit (std::format (L"\"{}\" doesn't have the disk's latest changes. They couldn't be saved to a new file, so they're lost.", GetUtf8FileName (disk.path)));
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDisks::SaveForClientClose
//
//  The CPU thread, or the UI thread once the CPU thread has stopped. A disk's
//  new file is saved in the machine's settings.
//
////////////////////////////////////////////////////////////////////////////////

void ShellDisks::SaveForClientClose (UnsavedDisksChoice choice, std::vector<UnsavedDiskReport> & outDisks)
{
    MachineStorage                                    & storage       = m_shell.m_machine.GetStorage();
    std::vector<MachineStorage::ClosingImage>           images;
    std::map<uint64_t, MachineStorage::UnsavedImage>    lost          = storage.GetLostDisks();
    bool                                                isCopyAllowed = choice == UnsavedDisksChoice::Copy;



    outDisks.clear();

    m_shell.m_machine.GetDiskStore().GetFlusher().FlushAllForClose (isCopyAllowed, outDisks);
    m_shell.m_machine.GetStorage().FlushImagesForClose             (isCopyAllowed, images);

    for (const auto & [id, disk] : lost)
    {
        std::string   saved;
        std::wstring  error;
        HRESULT       hr = isCopyAllowed ? storage.SaveLostDisk (id, std::string(), saved, error) : E_FAIL;



        outDisks.push_back ({ disk.path, SUCCEEDED (hr) ? saved : std::string() });
    }

    for (const MachineStorage::ClosingImage & image : images)
    {
        outDisks.push_back ({ image.path, image.newPath });

        if (!image.newPath.empty())
        {
            ReportImageSaved (image.isHardDisk, image.slot, image.drive);
            SaveNewImagePath (image.isHardDisk, image.slot, image.drive, image.path, image.newPath, m_shell.m_cpuManager.IsRunning());
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDisks::ReportImageSaved
//
////////////////////////////////////////////////////////////////////////////////

void ShellDisks::ReportImageSaved (bool isHardDisk, int slot, int drive)
{
    PostHardDiskChange (AppMessage::ShellHardDiskLost, HardDiskImageChange { slot, drive, std::string(), isHardDisk });
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDisks::ForgetLostImages
//
////////////////////////////////////////////////////////////////////////////////

void ShellDisks::ForgetLostImages()
{
    PostHardDiskChange (AppMessage::ShellHardDiskLost, HardDiskImageChange { -1, 0, std::string() });
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDisks::ReportImageInMemory
//
////////////////////////////////////////////////////////////////////////////////

void ShellDisks::ReportImageInMemory (bool isHardDisk, int slot, int drive, const std::string & path, bool isFileNewer, bool isCut)
{
    uint64_t  imageId = m_shell.m_machine.GetStorage().GetImageId (isHardDisk, slot, drive);



    PostHardDiskChange (AppMessage::ShellHardDiskLost, HardDiskImageChange { slot, drive, path, isHardDisk, isFileNewer, false, isCut, imageId });
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDisks::ReportLostDisk
//
////////////////////////////////////////////////////////////////////////////////

void ShellDisks::ReportLostDisk (uint64_t id)
{
    const std::map<uint64_t, MachineStorage::UnsavedImage>  & disks = m_shell.m_machine.GetStorage().GetLostDisks();
    HardDiskImageChange                                       change;
    auto                                                      found = disks.find (id);



    if (found == disks.end())
    {
        return;
    }

    change.slot        = found->second.slot;
    change.drive       = found->second.drive;
    change.path        = found->second.path;
    change.isHardDisk  = found->second.isHardDisk;
    change.isFloppy525 = found->second.isDiskIi;
    change.isWoz       = found->second.isWoz;
    change.lostId      = id;
    change.error       = found->second.error;

    PostHardDiskChange (AppMessage::ShellHardDiskLost, change);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDisks::GetImageDriveTitle
//
////////////////////////////////////////////////////////////////////////////////

std::wstring ShellDisks::GetImageDriveTitle (int slot, int drive) const
{
    std::wstring  title = ChangePrompt::DriveLabel (drive);



    for (const DeskDrive & candidate : DeskDrivePlan::Collect (m_shell.m_machine.GetConfig(), 0, false))
    {
        if (candidate.slot == slot && candidate.drive == drive)
        {
            title = m_shell.m_scene->GetDriveTitle (candidate);
        }
    }

    return title;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDisks::AskAboutSavedChange
//
//  UI thread. The drive has the disk Casso had while the prompt is up. Closing
//  the prompt is the same as its second button.
//
////////////////////////////////////////////////////////////////////////////////

void ShellDisks::AskAboutSavedChange (const RestoredImage & image)
{
    ChangePrompt      prompt = ChangePrompt::ComposeQuestion (GetUtf8FileName (image.path), GetImageDriveTitle (image.slot, image.drive), image.isHardDisk,
                                                              GetUtf8FileName (image.newPath), !image.newPath.empty(), image.found);
    DialogDefinition  def;
    int               choice = 0;



    if (image.isMixed)
    {
        prompt.AddMixedWarning();
    }

    def.title          = prompt.title;
    def.icon           = DialogIcon::Warning;
    def.closeBoxResult = (int) prompt.safeAnswer;
    def.body.push_back (DialogTextRun { prompt.message, false, std::wstring() });

    for (size_t i = 0; i < prompt.answers.size(); i++)
    {
        bool  isSafe = i == prompt.safeAnswer;



        def.buttons.push_back (DialogButton { prompt.answers[i].label, (int) i, isSafe, isSafe, false });
    }

    choice = m_shell.ShowModalDialog (def);

    if (choice < 0 || choice >= (int) prompt.answers.size())
    {
        choice = (int) prompt.safeAnswer;
    }

    PostSavedChangeAnswer (image, prompt.answers[(size_t) choice].action);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDisks::PostSavedChangeAnswer
//
////////////////////////////////////////////////////////////////////////////////

void ShellDisks::PostSavedChangeAnswer (const RestoredImage & image, ChangeAction action, bool isUnattended)
{
    m_shell.m_cpuManager.PostCommand (IDM_DISK_RESOLVE_SAVED,
                                      std::format ("{} {} {} {} {} {}", image.isHardDisk ? 1 : 0, image.slot, image.drive, (int) action, image.imageId, image.path),
                                      isUnattended);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDisks::ResolveSavedChange
//
//  CPU thread. A file that doesn't go in is reported, and the drive has the
//  disk from before. That disk was saved to a new file before the prompt if it had
//  writes the first file didn't, and otherwise is saved to one here.
//
//  An answer about a disk that another one replaced is dropped. That disk was
//  saved when it left the drive, so only an insert that doesn't happen is
//  reported.
//
//  A save doesn't change the drive's state. A reload does, and history takes a
//  boundary keyframe after it.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT ShellDisks::ResolveSavedChange (bool isHardDisk, int slot, int drive, int action, uint64_t imageId, const std::string & path)
{
    HRESULT             hr         = S_OK;
    MachineStorage    & storage    = m_shell.m_machine.GetStorage();
    ISavedImageDrive  * target     = storage.FindImageDrive (isHardDisk, slot, drive);
    bool                hasDisk    = target != nullptr && target->HasImage();
    bool                isSameDisk = hasDisk && storage.GetImageId (isHardDisk, slot, drive) == imageId;
    bool                isReload   = action == (int) ChangeAction::ReloadInPlace;
    std::string         oldPath    = hasDisk ? target->GetImagePath() : std::string();
    std::string         saved;
    std::wstring        error;



    if (!isSameDisk && isReload)
    {
        m_shell.m_chrome->PostNotice (L"The disk could not be inserted.");
    }

    CBREx (isSameDisk, HRESULT_FROM_WIN32 (hasDisk ? ERROR_MEDIA_CHANGED : ERROR_NOT_FOUND));

    if (isReload)
    {
        hr = storage.ReloadImage (isHardDisk, slot, drive, path, error);

        if (!error.empty() || FAILED (hr))
        {
            m_shell.m_chrome->PostNotice (error.empty() ? std::wstring (L"The disk could not be inserted.") : error);
        }

        saved = path;
    }
    else if (target->IsInMemory() || target->HasChangedOnHost())
    {
        hr = target->SaveBesideFile (storage.GetBlockMediaFileIo(), saved);

        if (SUCCEEDED (hr))
        {
            storage.MatchHardDiskImages();
            m_shell.m_chrome->PostNotice (std::format (L"Your disk was saved as \"{}\"{}.", GetUtf8FileName (saved), ChangePrompt::FormatOtherFolder (path, saved)));
        }
        else if (!target->IsInMemory())
        {
            m_shell.m_chrome->PostNotice (std::format (L"\"{}\" couldn't be saved.", GetUtf8FileName (path)));
        }
    }

    if (target->IsInMemory())
    {
        ReportImageInMemory (isHardDisk, slot, drive, path);
    }

    CHR (hr);

    if (!saved.empty())
    {
        SaveNewImagePath (isHardDisk, slot, drive, oldPath, saved, true);
    }

    if (!isHardDisk)
    {
        ApplyRealSpeed (FloppyMedium::ThreePointFiveInch, slot, drive);
    }

Error:
    return hr;
}





