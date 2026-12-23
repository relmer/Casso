#include "Pch.h"

#include "Shell/Components/ShellDisks.h"

#include "Devices/Disk/ISavedImageDrive.h"
#include "Shell/Components/ShellChrome.h"
#include "Shell/Components/ShellDeskScene.h"
#include "Shell/EmulatorShell.h"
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
//  A hard disk's new file is saved in the machine's settings. A changed file
//  that a resume put in a 3.5-inch drive isn't reported, as with a 5.25-inch
//  one.
//
////////////////////////////////////////////////////////////////////////////////

void ShellDisks::ReportRestoredImages (const std::vector<RestoredImage> & images)
{
    for (const RestoredImage & image : images)
    {
        std::unique_ptr<RestoredImage>  asked;



        if (!image.isHardDisk)
        {
            ApplyRealSpeed (FloppyMedium::ThreePointFiveInch, image.slot, image.drive);
        }
        else if (!image.newPath.empty())
        {
            PostHardDiskImage (image.slot, image.drive, image.newPath);
        }

        if (image.file == RestoredImageFile::Changed && m_shell.m_hwnd != nullptr)
        {
            asked = std::make_unique<RestoredImage> (image);

            if (PostMessageW (m_shell.m_hwnd, (UINT) AppMessage::ShellSavedDiskAsk, 0, reinterpret_cast<LPARAM> (asked.get())))
            {
                (void) asked.release();
            }
        }
        else if (image.file == RestoredImageFile::Unavailable && image.isInMemory)
        {
            ReportImageInMemory (image.isHardDisk, image.slot, image.drive, image.path);
        }
        else if (image.file == RestoredImageFile::Unavailable)
        {
            m_shell.m_chrome->PostNotice (std::format (L"\"{}\" couldn't be opened. The disk in the drive was saved as \"{}\".", GetUtf8FileName (image.path), GetUtf8FileName (image.newPath)));
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDisks::ReportImageInMemory
//
////////////////////////////////////////////////////////////////////////////////

void ShellDisks::ReportImageInMemory (bool isHardDisk, int slot, int drive, const std::string & path)
{
    if (isHardDisk)
    {
        PostHardDiskChange (AppMessage::ShellHardDiskLost, slot, drive, path);
    }
    else
    {
        OnFloppy35Lost (path);
    }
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
//  UI thread. The drive has the state's disk while the prompt is up. Closing
//  the prompt is the same as its second button.
//
////////////////////////////////////////////////////////////////////////////////

void ShellDisks::AskAboutSavedChange (const RestoredImage & image)
{
    ChangePrompt      prompt = ChangePrompt::ComposeSavedChange (GetUtf8FileName (image.path), GetImageDriveTitle (image.slot, image.drive),
                                                                 image.isHardDisk, GetUtf8FileName (image.newPath));
    DialogDefinition  def;
    int               choice = 0;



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

    m_shell.PostCommand (IDM_DISK_RESOLVE_SAVED,
                         std::format ("{} {} {} {} {}", image.isHardDisk ? 1 : 0, image.slot, image.drive, (int) prompt.answers[(size_t) choice].action, image.path));
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDisks::ResolveSavedChange
//
//  CPU thread. A file that doesn't go in is reported, and the drive has the
//  state's disk. That disk was saved to a new file before the prompt if it had
//  writes the first file didn't, and otherwise is saved to one here.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT ShellDisks::ResolveSavedChange (bool isHardDisk, int slot, int drive, int action, const std::string & path)
{
    HRESULT             hr       = S_OK;
    MachineStorage    & storage  = m_shell.m_machine.GetStorage();
    ISavedImageDrive  * target   = storage.FindImageDrive (isHardDisk, slot, drive);
    bool                hasDisk  = target != nullptr && target->HasImage();
    bool                isReload = action == (int) ChangeAction::ReloadInPlace;
    std::string         saved;
    std::wstring        error;



    CBREx (hasDisk, HRESULT_FROM_WIN32 (ERROR_NOT_FOUND));

    if (isReload)
    {
        hr = storage.ReloadImage (isHardDisk, slot, drive, path, error);

        if (!error.empty() || FAILED (hr))
        {
            m_shell.m_chrome->PostNotice (error.empty() ? std::wstring (L"The disk could not be inserted.") : error);
        }

        saved = path;
    }
    else if (target->IsInMemory())
    {
        hr = target->SaveBesideFile (storage.GetBlockMediaFileIo(), saved);

        if (SUCCEEDED (hr))
        {
            storage.MatchHardDiskImages();
            m_shell.m_chrome->PostNotice (std::format (L"Your disk was saved as \"{}\".", GetUtf8FileName (saved)));
        }
    }

    if (target->IsInMemory())
    {
        ReportImageInMemory (isHardDisk, slot, drive, path);
    }

    CHR (hr);

    if (isHardDisk && !saved.empty())
    {
        PostHardDiskImage (slot, drive, saved);
    }
    else if (!isHardDisk)
    {
        ApplyRealSpeed (FloppyMedium::ThreePointFiveInch, slot, drive);
    }

Error:
    return hr;
}





