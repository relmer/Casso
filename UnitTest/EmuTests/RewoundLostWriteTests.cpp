#include "Pch.h"

#include "EmuTests/RewoundShellRig.h"
#include "../EhmTestHelper.h"
#include "Debugger/ExitRequest.h"
#include "Devices/Disk/ChangePrompt.h"
#include "Devices/Disk/Store/DiskStoreMessages.h"
#include "Shell/Components/ShellDisks.h"
#include "Shell/SavedImageLoader.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;
using namespace RewoundShellRig;





////////////////////////////////////////////////////////////////////////////////
//
//  RewoundLostWriteTests
//
//  A write that no file could take, as on a full drive, is only in the disk in
//  memory. When the machine goes back before it and on from there, the write is
//  lost. Each lost write has one report, through the listener that the infobars
//  are made from, and none has a message box. The write can be saved to a file
//  the user picks from the infobar or at exit.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (RewoundLostWriteTests)
{
public:

    static inline int  s_boxes = 0;



    TEST_METHOD_CLEANUP (ClearNotifyFunction)
    {
        SetNotifyFunction (nullptr);
    }


    TEST_METHOD (GoingOnReportsA525InchDisksLostWrite)     { CheckGoingOn (Drive::Floppy525, true); }
    TEST_METHOD (GoingOnReportsAHardDisksLostWrite)        { CheckGoingOn (Drive::HardDisk,  true); }
    TEST_METHOD (GoingOnReportsA35InchDisksLostWrite)      { CheckGoingOn (Drive::Floppy35,  true); }
    TEST_METHOD (GoingOnReportsAWozDisksLostWrite)         { CheckGoingOn (Drive::Woz35,     true); }

    TEST_METHOD (A525InchDisksWriteFromBeforeIsNotLost)    { CheckGoingOn (Drive::Floppy525, false); }
    TEST_METHOD (AHardDisksWriteFromBeforeIsNotLost)       { CheckGoingOn (Drive::HardDisk,  false); }
    TEST_METHOD (A35InchDisksWriteFromBeforeIsNotLost)     { CheckGoingOn (Drive::Floppy35,  false); }
    TEST_METHOD (AWozDisksWriteFromBeforeIsNotLost)        { CheckGoingOn (Drive::Woz35,     false); }


    //  The write is in the drive again, and a later change at live isn't a cut.
    TEST_METHOD (GoingLiveReportsNothing)
    {
        Rig       rig    (Drive::HardDisk);
        int       lost   = 0;
        uint64_t  before = 0;



        CountLost (rig, lost);
        rig.Run();
        before = rig.GetPosition();
        rig.Run();
        WriteWithNoRoom (rig);

        rig.Seek (before);
        rig.GetHistory().RunCommand (ReverseCommand::GoLive, 0);
        Assert::AreEqual (kLaterMark, rig.ReadDisk());

        rig.Write (kWrittenMark, false);
        rig.Run();
        Assert::AreEqual (0, lost);
        Assert::AreEqual (0, s_boxes);
    }


    //  The changes are offered for a save, and the drive's disk is the one from
    //  before them.
    TEST_METHOD (A525InchDisksLostWriteIsSavedToThePickedFile)   { CheckPickedFile (Drive::Floppy525, ".dsk"); }
    TEST_METHOD (AHardDisksLostWriteIsSavedToThePickedFile)      { CheckPickedFile (Drive::HardDisk,  ".hdv"); }
    TEST_METHOD (A35InchDisksLostWriteIsSavedToThePickedFile)    { CheckPickedFile (Drive::Floppy35,  ".po"); }
    TEST_METHOD (AWozDisksLostWriteIsSavedToThePickedFile)       { CheckPickedFile (Drive::Woz35,     ".woz"); }

    TEST_METHOD (A525InchDisksLostWriteIsSavedAtExit)            { CheckExit (Drive::Floppy525); }
    TEST_METHOD (AHardDisksLostWriteIsSavedAtExit)               { CheckExit (Drive::HardDisk); }
    TEST_METHOD (A35InchDisksLostWriteIsSavedAtExit)             { CheckExit (Drive::Floppy35); }

    TEST_METHOD (A525InchDisksLostWriteHasAFileDialogAtExit)     { CheckExitDialog (Drive::Floppy525); }
    TEST_METHOD (AHardDisksLostWriteHasAFileDialogAtExit)        { CheckExitDialog (Drive::HardDisk); }

    TEST_METHOD (AClientsCloseSavesA525InchDisksLostWrite)       { CheckClientClose (Drive::Floppy525); }
    TEST_METHOD (AClientsCloseSavesAHardDisksLostWrite)          { CheckClientClose (Drive::HardDisk); }


    //  No dialog opens as Windows signs out.
    TEST_METHOD (LostWritesAreSavedAsWindowsSignsOut)
    {
        for (Drive kind : { Drive::Floppy525, Drive::HardDisk, Drive::Floppy35 })
        {
            Rig                       rig (kind);
            std::vector<std::string>  files;



            LoseAWrite (rig);
            rig.io.isFull = false;
            rig.shell->GetMachine().GetConfig().isTemporary = true;
            rig.shell->SetExitPicker ([] (const std::string &, std::wstring &) { Assert::Fail (L"a file dialog"); return false; });
            rig.shell->SetExitReport ([] (const std::wstring &) { Assert::Fail (L"a message box"); });

            rig.shell->SaveAtSessionEnd();
            rig.shell->SaveAtSessionEnd();

            files = GetNewFiles (rig);
            Assert::AreEqual ((size_t) 1, files.size(), L"saved once");
            Assert::AreEqual (kLaterMark, rig.ReadFile (files.front()));
        }
    }


    //  The changes in the drive's disk go to its file, as at any exit.
    TEST_METHOD (ADisksChangesAreSavedAsWindowsSignsOut)
    {
        for (Drive kind : { Drive::Floppy525, Drive::HardDisk, Drive::Floppy35, Drive::Woz35 })
        {
            Rig  rig (kind);



            rig.shell->GetMachine().GetConfig().isTemporary = true;
            rig.Run();
            rig.Write (kLaterMark, false);
            rig.shell->SaveAtSessionEnd();

            Assert::AreEqual (kLaterMark, rig.ReadFile (rig.GetPath (0)));
            Assert::AreEqual ((size_t) 0, GetNewFiles (rig).size());
        }
    }


    //  The bytes are in the order of a .dsk file.
    TEST_METHOD (APickedNameWithAnotherExtensionHasTheDisksOwn)
    {
        const std::string  other = "C:\\Picked\\Saved.po";
        const std::string  saved = "C:\\Picked\\Saved.dsk";
        Rig                rig     (Drive::Floppy525);



        LoseAWrite (rig);
        rig.io.isFull = false;
        rig.Dispatch (IDM_DISK_SAVE_LOST, std::format ("{} {}", GetLostId (rig), other));

        Assert::IsFalse  (rig.io.files.contains (other));
        Assert::AreEqual (kLaterMark, rig.ReadFile (saved));
    }


    TEST_METHOD (TheDisksFileInADriveIsNotPicked)
    {
        for (Drive kind : { Drive::Floppy525, Drive::HardDisk, Drive::Floppy35 })
        {
            Rig                rig    (kind);
            std::vector<Byte>  before;



            LoseAWrite (rig);
            rig.io.isFull = false;
            before        = rig.io.files.at (rig.GetDrivePath());
            rig.Dispatch (IDM_DISK_SAVE_LOST, std::format ("{} {}", GetLostId (rig), rig.GetDrivePath()));

            Assert::IsTrue   (before == rig.io.files.at (rig.GetDrivePath()), L"the file isn't written");
            Assert::AreEqual ((size_t) 1, rig.GetStorage().GetLostDisks().size(), L"the changes can be saved again");
        }
    }


    //  The branch that the machine went on from has the write that no file
    //  could take, so a switch to that branch puts it back on the disk.
    TEST_METHOD (TheBranchLeftHasTheLostChanges)
    {
        for (Drive kind : { Drive::Floppy525, Drive::HardDisk, Drive::Floppy35 })
        {
            Rig                          rig      (kind);
            std::vector<KeyframeBranch>  branches;



            LoseAWrite (rig);
            Assert::AreEqual (kFirstMark, rig.ReadDisk());

            rig.GetKeyframes().GetArena().GetBranches (branches);
            Assert::AreEqual ((size_t) 1, branches.size());

            rig.io.isFull = false;
            rig.GetHistory().RunCommand (ReverseCommand::SwitchBranch, branches[0].id);
            Assert::AreEqual (kLaterMark, rig.ReadDisk());
        }
    }


    //  The report has the error of the save that failed at live.
    TEST_METHOD (ALostWritesReportHasTheSavesError)
    {
        for (Drive kind : { Drive::Floppy525, Drive::HardDisk, Drive::Floppy35, Drive::Woz35 })
        {
            Rig       rig    (kind);
            HRESULT   error  = S_OK;
            uint64_t  before = 0;



            rig.io.nextWriteError = HRESULT_FROM_WIN32 (ERROR_DISK_FULL);
            SetNotifyFunction ([] (const wchar_t *) {});
            rig.GetStorage().SetImageListener ([&error] (const RestoredImage & image) { error = (image.file == RestoredImageFile::LeftInBranch) ? image.error : error; });

            rig.Run();
            before = rig.GetPosition();
            rig.Run();
            WriteWithNoRoom (rig);
            rig.Seek (before);
            rig.GoOn();

            Assert::AreEqual (rig.io.nextWriteError, error);
        }
    }


    //  After a save to a file the user picked fails, the infobar has that error.
    TEST_METHOD (TheInfobarHasTheReasonOfTheLastSave)
    {
        constexpr HRESULT  kFull   = HRESULT_FROM_WIN32 (ERROR_DISK_FULL);
        constexpr HRESULT  kDenied = HRESULT_FROM_WIN32 (ERROR_WRITE_PROTECT);



        for (Drive kind : { Drive::Floppy525, Drive::HardDisk, Drive::Floppy35, Drive::Woz35 })
        {
            Rig           rig    (kind);
            NoticeWindow  window (*rig.shell);
            std::string   picked = (kind == Drive::HardDisk) ? "C:\\Picked\\Saved.hdv" : "C:\\Picked\\Saved.po";



            rig.io.nextWriteError = kFull;
            LoseAWrite (rig);
            CheckInfobar (rig, window.window, kFull);

            rig.io.nextWriteError = kDenied;
            rig.Dispatch (IDM_DISK_SAVE_LOST, std::format ("{} {}", GetLostId (rig), picked));
            CheckInfobar (rig, window.window, kDenied);
        }
    }


    //  With no contents to save, there is a notice and no infobar.
    TEST_METHOD (TheNoticeHasTheReasonTheChangesWerentSaved)
    {
        constexpr HRESULT          kFull  = HRESULT_FROM_WIN32 (ERROR_DISK_FULL);
        Rig                        rig    (Drive::HardDisk);
        std::wstring               text   = L"The latest changes to \"Disk 1.hdv\" couldn't be saved to a file. They're only in the branch of history you left.";
        std::vector<std::wstring>  notices;
        RestoredImage              image;



        image.path  = rig.GetPath (0);
        image.slot  = 7;
        image.file  = RestoredImageFile::LeftInBranch;
        image.error = kFull;

        {
            NoticeWindow  window (*rig.shell);

            rig.shell->GetDisks().ReportImage (image);
            notices = window.TakeNotices();
        }

        Assert::AreEqual ((size_t) 1, notices.size());
        Assert::AreEqual (text + L"\n\nError: " + ChangePrompt::DescribeError (kFull), notices.front());
        Assert::AreEqual (text, DiskStoreMessages::FormatLaterChangesUnsaved (image.path, S_OK));
    }


    TEST_METHOD (AClosedInfobarDropsTheChanges)
    {
        Rig  rig (Drive::HardDisk);



        LoseAWrite (rig);
        rig.Dispatch (IDM_DISK_SAVE_LOST, std::to_string (GetLostId (rig)));

        Assert::IsTrue (rig.GetStorage().GetLostDisks().empty());
    }


private:

    //  Counts reports through the listener in `lost`, and message boxes about
    //  history in s_boxes. A save that fails at live has a box too.
    static void CountLost (Rig & rig, int & lost)
    {
        s_boxes = 0;
        SetNotifyFunction ([] (const wchar_t * text) { s_boxes += (wcsstr (text, L"Wayback Machine") != nullptr) ? 1 : 0; });

        rig.GetStorage().SetImageListener ([&rig, &lost] (const RestoredImage & image)
        {
            lost += (image.file == RestoredImageFile::LeftInBranch && image.path == rig.GetPath (0)) ? 1 : 0;
        });
    }


    static void WriteWithNoRoom (Rig & rig)
    {
        rig.io.isFull = true;
        rig.Write (kLaterMark, false);
        rig.Run();
    }


    //  The machine goes on from before a write that no file could take.
    static void LoseAWrite (Rig & rig)
    {
        uint64_t  before = 0;



        s_boxes = 0;
        SetNotifyFunction ([] (const wchar_t *) {});

        rig.GetStorage().SetImageListener ([&rig] (const RestoredImage & image) { rig.shell->GetDisks().ReportImage (image); });
        rig.Run();
        before = rig.GetPosition();
        rig.Run();
        WriteWithNoRoom (rig);
        rig.Seek (before);
        rig.GoOn();
    }


    static uint64_t GetLostId (Rig & rig)
    {
        Assert::AreEqual ((size_t) 1, rig.GetStorage().GetLostDisks().size());
        return rig.GetStorage().GetLostDisks().begin()->first;
    }


    //  Each infobar about lost changes that the shell posted.
    static int TakeInfobars (HWND window)
    {
        static constexpr UINT  kLost   = (UINT) AppMessage::ShellHardDiskLost;
        MSG                    message = {};
        int                    count   = 0;



        while (PeekMessageW (&message, window, kLost, kLost, PM_REMOVE))
        {
            std::unique_ptr<ShellDisks::HardDiskImageChange>  change (reinterpret_cast<ShellDisks::HardDiskImageChange *> (message.lParam));

            count += (change->lostId != 0) ? 1 : 0;
        }

        return count;
    }


    static void CheckInfobar (Rig & rig, HWND window, HRESULT error)
    {
        static constexpr UINT  kLost    = (UINT) AppMessage::ShellHardDiskLost;
        MSG                    message  = {};
        std::wstring           file     = std::filesystem::path (rig.GetPath (0)).filename().wstring();
        std::wstring           expected = L"\"" + file + L"\" doesn't have the disk's latest changes, and they couldn't be saved to a new file. Error: " +
                                          ChangePrompt::DescribeErrorAsSentence (error) + L" Save them to another file to keep them.";



        Assert::IsTrue (PeekMessageW (&message, window, kLost, kLost, PM_REMOVE));

        {
            std::unique_ptr<ShellDisks::HardDiskImageChange>  change (reinterpret_cast<ShellDisks::HardDiskImageChange *> (message.lParam));

            //  With no window there is no layout to update.
            rig.shell->SetMainWindowForTest (nullptr);
            rig.shell->GetDisks().OnLostImage (*change);
            rig.shell->SetMainWindowForTest (window);
        }

        Assert::AreEqual (expected, rig.shell->GetDisks().GetChangeBanner().GetText());
        Assert::AreEqual (0, TakeInfobars (window));
    }


    static void CheckPickedFile (Drive kind, const char * extension)
    {
        std::string   picked = std::string ("C:\\Picked\\Saved") + extension;
        Rig           rig      (kind);
        NoticeWindow  window   (*rig.shell);
        uint64_t      id     = 0;



        LoseAWrite (rig);
        id = GetLostId (rig);
        Assert::AreEqual ((size_t) 0, window.TakeNotices().size());
        Assert::AreEqual (1, TakeInfobars (window.window));

        rig.Dispatch (IDM_DISK_SAVE_LOST, std::format ("{} {}", id, picked));
        Assert::AreEqual ((size_t) 1, window.TakeNotices().size(), L"the save failed");
        Assert::AreEqual (1, TakeInfobars (window.window), L"the infobar is up again");

        rig.io.isFull = false;
        rig.Dispatch (IDM_DISK_SAVE_LOST, std::format ("{} {}", id, picked));

        Assert::AreEqual (kLaterMark, rig.ReadFile (picked));
        Assert::AreEqual (kFirstMark, rig.ReadDisk());
        Assert::AreEqual (rig.GetPath (0), rig.GetDrivePath());
        Assert::IsTrue   (rig.GetStorage().GetLostDisks().empty());
        Assert::AreEqual ((size_t) 0, window.TakeNotices().size());
        Assert::AreEqual (0, TakeInfobars (window.window));
    }


    //  The files other than the rig's two. A write that failed can have left part
    //  of a file.
    static std::vector<std::string> GetNewFiles (Rig & rig)
    {
        std::vector<std::string>  paths;



        for (const auto & [path, bytes] : rig.io.files)
        {
            if (path != rig.GetPath (0) && path != rig.GetPath (1) && bytes.size() >= rig.io.files.at (rig.GetPath (1)).size())
            {
                paths.push_back (path);
            }
        }

        return paths;
    }


    static void Exit (Rig & rig, std::vector<std::wstring> & outReports)
    {
        rig.shell->GetMachine().GetConfig().isTemporary = true;
        rig.shell->SetExitReport ([&outReports] (const std::wstring & text) { outReports.push_back (text); });

        rig.shell->StopHistoryAtExit();
        rig.shell->SaveAtExit();
    }


    static void CheckExit (Drive kind)
    {
        Rig                        rig     (kind);
        std::vector<std::wstring>  reports;
        std::vector<std::string>   files;



        LoseAWrite (rig);
        rig.io.isFull = false;
        rig.shell->SetExitPicker ([] (const std::string &, std::wstring &) { Assert::Fail (L"a file dialog"); return false; });
        Exit (rig, reports);

        files = GetNewFiles (rig);
        Assert::AreEqual ((size_t) 1, files.size());
        Assert::AreEqual (kLaterMark, rig.ReadFile (files.front()));
        Assert::AreEqual ((size_t) 1, reports.size());
        Assert::AreEqual (DiskStoreMessages::FormatLaterChangesSaved (rig.GetPath (0), files.front()), reports.front());
    }


    static void CheckExitDialog (Drive kind)
    {
        const std::string          picked  = (kind == Drive::HardDisk) ? "C:\\Picked\\Saved.hdv" : "C:\\Picked\\Saved.dsk";
        std::vector<std::wstring>  reports;
        int                        asked   = 0;
        Rig                        rig       (kind);



        LoseAWrite (rig);

        rig.shell->SetExitPicker ([&] (const std::string & path, std::wstring & outPath)
        {
            Assert::AreEqual (rig.GetPath (0), path);
            asked++;
            rig.io.isFull = false;
            outPath       = TextEncoding::Utf8ToWide (picked);
            return true;
        });

        Exit (rig, reports);

        Assert::AreEqual (1, asked);
        Assert::AreEqual (kLaterMark, rig.ReadFile (picked));
        Assert::AreEqual ((size_t) 0, reports.size());
    }


    static void CheckClientClose (Drive kind)
    {
        Rig                       rig     (kind);
        ExitOutcome               outcome;
        std::vector<std::string>  files;



        LoseAWrite (rig);

        outcome = rig.shell->SaveBeforeClientClose (UnsavedDisksChoice::Copy);
        Assert::IsFalse (outcome.problem.empty(), L"Casso doesn't close with the changes in no file");

        rig.io.isFull = false;
        outcome       = rig.shell->SaveBeforeClientClose (UnsavedDisksChoice::Copy);
        files         = GetNewFiles (rig);

        Assert::IsTrue   (outcome.problem.empty());
        Assert::AreEqual ((size_t) 1, files.size());
        Assert::AreEqual (kLaterMark, rig.ReadFile (files.front()));
        Assert::AreEqual ((size_t) 1, outcome.lines.size());
        Assert::AreEqual (std::format ("\"{}\" was saved as \"{}\".", rig.GetPath (0), files.front()), outcome.lines.front());
    }


    static void CheckGoingOn (Drive kind, bool isBeforeTheWrite)
    {
        Rig       rig   (kind);
        int       lost  = 0;
        uint64_t  point = 0;



        CountLost (rig, lost);
        rig.Run();
        point = rig.GetPosition();
        rig.Run();
        WriteWithNoRoom (rig);

        if (!isBeforeTheWrite)
        {
            point = rig.GetPosition();
            rig.Run();
        }

        rig.Seek (point);
        Assert::AreEqual (0, lost, L"nothing is lost until the machine goes on");

        rig.GoOn();
        Assert::AreEqual (isBeforeTheWrite ? 1 : 0, lost);
        Assert::AreEqual (isBeforeTheWrite ? kFirstMark : kLaterMark, rig.ReadDisk());

        rig.GetStore().NotifyMediaChanged();
        rig.Run();
        Assert::AreEqual (isBeforeTheWrite ? 1 : 0, lost, L"reported once");
        Assert::AreEqual (0, s_boxes, L"no message box");
    }
};
