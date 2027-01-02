#include "Pch.h"

#include "Devices/Disk/ChangePrompt.h"
#include "Devices/Disk/Store/DiskStoreMessages.h"
#include "EmuTests/RewoundShellRig.h"
#include "Shell/Components/ShellDisks.h"
#include "Shell/SavedImageLoader.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;
using namespace RewoundShellRig;





////////////////////////////////////////////////////////////////////////////////
//
//  RewoundCutTests
//
//  The machine goes on from a point in the past, with the history after it
//  discarded. A disk that is older than its file goes to a new file, and so do
//  the later writes that are in no file.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (RewoundCutTests)
{
public:

    TEST_METHOD_CLEANUP (ClearNotifyFunction)
    {
        SetNotifyFunction (nullptr);
    }


    //  A yes to the question about the later history.
    TEST_METHOD (AYesLeavesA525InchDisksNewerFile)       { CheckNewerFile (Drive::Floppy525, IDM_DEBUG_DIVERGE); }
    TEST_METHOD (AYesLeavesAHardDisksNewerFile)          { CheckNewerFile (Drive::HardDisk,  IDM_DEBUG_DIVERGE); }
    TEST_METHOD (AYesLeavesA35InchDisksNewerFile)        { CheckNewerFile (Drive::Floppy35,  IDM_DEBUG_DIVERGE); }
    TEST_METHOD (AYesLeavesAWozDisksNewerFile)           { CheckNewerFile (Drive::Woz35,     IDM_DEBUG_DIVERGE); }

    //  A debugger client's reset has no question.
    TEST_METHOD (AResetLeavesA525InchDisksNewerFile)     { CheckNewerFile (Drive::Floppy525, IDM_MACHINE_RESET); }
    TEST_METHOD (AResetLeavesAHardDisksNewerFile)        { CheckNewerFile (Drive::HardDisk,  IDM_MACHINE_RESET); }
    TEST_METHOD (AResetLeavesA35InchDisksNewerFile)      { CheckNewerFile (Drive::Floppy35,  IDM_MACHINE_RESET); }
    TEST_METHOD (AResetLeavesAWozDisksNewerFile)         { CheckNewerFile (Drive::Woz35,     IDM_MACHINE_RESET); }

    TEST_METHOD (AnEjectLeavesA525InchDisksNewerFile)    { CheckDiskChange (false); }
    TEST_METHOD (AnInsertLeavesA525InchDisksNewerFile)   { CheckDiskChange (true);  }

    TEST_METHOD (A525InchDiskThatMatchesItsFileStays)    { CheckMatchingDisk (Drive::Floppy525); }
    TEST_METHOD (AHardDiskThatMatchesItsFileStays)       { CheckMatchingDisk (Drive::HardDisk);  }
    TEST_METHOD (A35InchDiskThatMatchesItsFileStays)     { CheckMatchingDisk (Drive::Floppy35);  }
    TEST_METHOD (AWozDiskThatMatchesItsFileStays)        { CheckMatchingDisk (Drive::Woz35);     }

    //  The disk has every write, and its file doesn't.
    TEST_METHOD (A525InchDiskWithEveryWriteGoesToItsFile) { CheckUnsavedDisk (Drive::Floppy525); }
    TEST_METHOD (AHardDiskWithEveryWriteGoesToItsFile)    { CheckUnsavedDisk (Drive::HardDisk);  }
    TEST_METHOD (A35InchDiskWithEveryWriteGoesToItsFile)  { CheckUnsavedDisk (Drive::Floppy35);  }
    TEST_METHOD (AWozDiskWithEveryWriteGoesToItsFile)     { CheckUnsavedDisk (Drive::Woz35);     }

    //  A yes has no replay that failed.
    TEST_METHOD (TheNoticeForADiskInMemoryHasTheCause)
    {
        static const std::wstring  s_kInMemory = L"\"Disk 1.hdv\" has later changes than the disk in the drive. The disk in the drive is in memory only. Save the disk to a new file to keep it.";



        Assert::AreEqual (s_kInMemory, ChangePrompt::FormatNewerInMemory ("C:\\Disks\\Disk 1.hdv", false));
        Assert::AreEqual (L"The Wayback Machine couldn't replay part of its history, and " + s_kInMemory, ChangePrompt::FormatNewerInMemory ("C:\\Disks\\Disk 1.hdv", true));
    }


    //  The disk's file is locked, and its folder isn't.
    TEST_METHOD (A525InchDisksLaterWriteGoesToANewFile)  { CheckLockedFile (Drive::Floppy525); }
    TEST_METHOD (AHardDisksLaterWriteGoesToANewFile)     { CheckLockedFile (Drive::HardDisk);  }
    TEST_METHOD (A35InchDisksLaterWriteGoesToANewFile)   { CheckLockedFile (Drive::Floppy35);  }
    TEST_METHOD (AWozDisksLaterWriteGoesToANewFile)      { CheckLockedFile (Drive::Woz35);     }


    TEST_METHOD (OneNoticeHasTheNewFile)
    {
        Rig                        rig     (Drive::HardDisk);
        uint64_t                   before  = 0;
        std::vector<std::wstring>  notices;
        std::vector<std::string>   files;



        rig.GetStorage().SetImageListener ([&rig] (const RestoredImage & image) { rig.shell->GetDisks().ReportImage (image); });
        before = WriteToLockedFile (rig);
        rig.Seek (before);

        {
            NoticeWindow  window (*rig.shell);

            rig.GoOn();
            notices = window.TakeNotices();
        }

        files = GetNewFiles (rig);
        Assert::AreEqual ((size_t) 1, files.size());
        Assert::AreEqual ((size_t) 1, notices.size());
        Assert::AreEqual (DiskStoreMessages::FormatLaterChangesSaved (rig.GetPath (0), files.front()), notices.front());
    }


    //  A replay that didn't match its history cuts it too.
    TEST_METHOD (AFailedReplaysLaterWriteGoesToANewFile)
    {
        Rig                         rig     (Drive::HardDisk);
        uint64_t                    before  = 0;
        std::vector<RestoredImage>  images;
        std::vector<std::string>    files;



        rig.GetStorage().SetImageListener ([&images] (const RestoredImage & image) { images.push_back (image); });
        before = WriteToLockedFile (rig);
        rig.Seek (before);
        rig.DamageKeyframeAfter (before, false);
        rig.Run  (3 * kFrames);

        files = GetNewFiles (rig);
        Assert::IsFalse  (rig.GetHistory().IsBehindLive());
        Assert::AreEqual ((size_t) 1, files.size());
        Assert::AreEqual (kLaterMark, rig.ReadFile (files.front()));
        Assert::IsFalse  (HasLostWrite (images));
    }


private:

    //  The files other than the rig's two.
    static std::vector<std::string> GetNewFiles (const Rig & rig)
    {
        std::vector<std::string>  paths;



        for (const auto & [path, bytes] : rig.io.files)
        {
            if (path != rig.GetPath (0) && path != rig.GetPath (1))
            {
                paths.push_back (path);
            }
        }

        return paths;
    }


    static bool HasLostWrite (const std::vector<RestoredImage> & images)
    {
        return std::ranges::any_of (images, [] (const RestoredImage & image)
        {
            return image.file == RestoredImageFile::LostInHistory || image.file == RestoredImageFile::DiscardedWithHistory;
        });
    }


    //  The disk's file has a write from after the point the machine goes to.
    static void WriteAndGoBack (Rig & rig)
    {
        uint64_t  before = 0;



        rig.Run();
        before = rig.GetPosition();
        rig.Run();
        rig.Write (kLaterMark);
        rig.Run();

        rig.Seek (before);
        Assert::AreEqual (kFirstMark, rig.ReadDisk());
        Assert::AreEqual (kLaterMark, rig.ReadFile (rig.GetPath (0)), L"the write is in the file");
    }


    //  Returns a position before the write, which no file has.
    static uint64_t WriteToLockedFile (Rig & rig)
    {
        uint64_t  before = 0;



        rig.Run();
        before = rig.GetPosition();
        rig.Run();
        rig.io.lockedPath = rig.GetPath (0);
        rig.Write (kLaterMark, false);
        rig.Run();

        return before;
    }


    static void CheckNewerFile (Drive kind, WORD command)
    {
        Rig                         rig     (kind);
        std::vector<RestoredImage>  images;
        std::vector<std::wstring>   notices;
        std::vector<std::string>    files;



        rig.GetStorage().SetImageListener  ([&images]  (const RestoredImage & image)          { images.push_back (image); });
        rig.GetStore().SetChangeReportSink ([&notices] (int, int, const ChangePrompt & prompt) { notices.push_back (prompt.message); });

        WriteAndGoBack   (rig);
        rig.Dispatch     (command);
        Assert::IsFalse  (rig.GetHistory().IsBehindLive());
        Assert::AreEqual (kFirstMark, rig.ReadDisk());

        rig.Flush();
        Assert::AreEqual (kLaterMark, rig.ReadFile (rig.GetPath (0)), L"the file has the later write");

        rig.Write (kWrittenMark);
        Assert::AreEqual (kLaterMark, rig.ReadFile (rig.GetPath (0)), L"after the guest's next write too");

        if (kind == Drive::Floppy525)
        {
            files = GetNewFiles (rig);
            Assert::AreEqual ((size_t) 1, files.size(), L"one new file");
            Assert::AreEqual (files.front(), rig.GetDrivePath());
            Assert::AreEqual (kWrittenMark, rig.ReadFile (files.front()));
            Assert::AreEqual ((size_t) 1, notices.size());
            Assert::IsTrue   (notices.front().starts_with (L"\"Disk 1.dsk\" has later changes than the disk in the drive."), notices.front().c_str());
            return;
        }

        Assert::IsTrue   (rig.GetImageDrive().IsInMemory());
        Assert::AreEqual ((size_t) 1, images.size());
        Assert::IsTrue   (images.front().file == RestoredImageFile::FileNewer && images.front().isInMemory);

        rig.Insert (rig.GetPath (1));
        files = GetNewFiles (rig);
        Assert::AreEqual ((size_t) 1, files.size(), L"the replaced disk is in a new file");
        Assert::AreEqual (kWrittenMark, rig.ReadFile (files.front()));
        Assert::AreEqual (kLaterMark,   rig.ReadFile (rig.GetPath (0)));
    }


    //  The disk in the drive is replaced, or taken out, by a debugger client. The
    //  history is cut ahead of either.
    static void CheckDiskChange (bool isInsert)
    {
        Rig                       rig   (Drive::Floppy525);
        std::vector<std::string>  files;



        WriteAndGoBack   (rig);
        rig.GoOn();

        if (isInsert)
        {
            rig.Insert (rig.GetPath (1));
        }
        else
        {
            rig.Eject();
            Assert::AreEqual (std::string(), rig.GetDrivePath());
        }

        files = GetNewFiles (rig);
        Assert::AreEqual (kLaterMark, rig.ReadFile (rig.GetPath (0)), L"the file has the later write");
        Assert::AreEqual ((size_t) 1, files.size(), L"one new file");
        Assert::AreEqual (kFirstMark, rig.ReadFile (files.front()));
    }


    static void CheckMatchingDisk (Drive kind)
    {
        Rig       rig    (kind);
        uint64_t  before = 0;



        rig.Run();
        rig.Write (kWrittenMark);
        rig.Run();
        before = rig.GetPosition();
        rig.Run();

        rig.Seek (before);
        rig.GoOn();
        Assert::AreEqual (kWrittenMark, rig.ReadDisk());

        rig.Write (kLaterMark);
        Assert::AreEqual (kLaterMark, rig.ReadFile (rig.GetPath (0)));
        Assert::AreEqual (rig.GetPath (0), rig.GetDrivePath());
        Assert::AreEqual ((size_t) 0, GetNewFiles (rig).size());
    }


    static void CheckUnsavedDisk (Drive kind)
    {
        Rig                         rig    (kind);
        std::vector<RestoredImage>  images;
        uint64_t                    after  = 0;



        SetNotifyFunction ([] (const wchar_t *) {});
        rig.GetStorage().SetImageListener ([&images] (const RestoredImage & image) { images.push_back (image); });

        (void) WriteToLockedFile (rig);
        after = rig.GetPosition();
        rig.Run();

        rig.Seek (after);
        rig.GoOn();
        Assert::AreEqual (kLaterMark, rig.ReadDisk());
        Assert::AreEqual ((size_t) 0, images.size());

        rig.io.lockedPath.clear();
        rig.Flush();
        Assert::AreEqual (kLaterMark, rig.ReadFile (rig.GetPath (0)));
        Assert::AreEqual (rig.GetPath (0), rig.GetDrivePath());
        Assert::AreEqual ((size_t) 0, GetNewFiles (rig).size());
    }


    static void CheckLockedFile (Drive kind)
    {
        Rig                         rig    (kind);
        std::vector<RestoredImage>  images;
        std::vector<std::string>    files;
        uint64_t                    before = 0;



        SetNotifyFunction ([] (const wchar_t *) {});
        rig.GetStorage().SetImageListener ([&images] (const RestoredImage & image) { images.push_back (image); });

        before = WriteToLockedFile (rig);
        rig.Seek (before);
        rig.GoOn();

        files = GetNewFiles (rig);
        Assert::AreEqual ((size_t) 1, files.size(), L"one new file");
        Assert::AreEqual (kLaterMark, rig.ReadFile (files.front()), L"the later write");
        Assert::IsFalse  (HasLostWrite (images));

        Assert::AreEqual (kFirstMark, rig.ReadDisk(), L"the disk in the drive");
        Assert::AreEqual (kFirstMark, rig.ReadFile (rig.GetPath (0)), L"the disk's file");
        Assert::AreEqual (rig.GetPath (0), rig.GetDrivePath(), L"the disk in the drive is on its file");
    }
};
