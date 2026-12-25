#include "Pch.h"

#include "EmuTests/RewoundShellRig.h"
#include "../EhmTestHelper.h"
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
//  are made from, and none has a message box.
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


    TEST_METHOD (TheNoticeForAHardDiskHasTheFileAndTheCause)      { CheckNotice (Drive::HardDisk,  L"Disk 1.hdv"); }
    TEST_METHOD (TheNoticeForA525InchDiskHasTheFileAndTheCause)   { CheckNotice (Drive::Floppy525, L"Disk 1.dsk"); }


private:

    //  Counts reports through the listener in `lost`, and message boxes about
    //  history in s_boxes. A save that fails at live has a box too.
    static void CountLost (Rig & rig, int & lost)
    {
        s_boxes = 0;
        SetNotifyFunction ([] (const wchar_t * text) { s_boxes += (wcsstr (text, L"Wayback Machine") != nullptr) ? 1 : 0; });

        rig.GetStorage().SetImageListener ([&rig, &lost] (const RestoredImage & image)
        {
            lost += (image.file == RestoredImageFile::DiscardedWithHistory && image.path == rig.GetPath (0)) ? 1 : 0;
        });
    }


    static void WriteWithNoRoom (Rig & rig)
    {
        rig.io.isFull = true;
        rig.Write (kLaterMark, false);
        rig.Run();
    }


    static void CheckNotice (Drive kind, const std::wstring & fileName)
    {
        Rig                        rig     (kind);
        uint64_t                   before  = 0;
        std::vector<std::wstring>  notices;



        rig.GetStorage().SetImageListener ([&rig] (const RestoredImage & image) { rig.shell->GetDisks().ReportImage (image); });
        rig.Run();
        before = rig.GetPosition();
        rig.Run();
        WriteWithNoRoom (rig);
        rig.Seek (before);

        {
            NoticeWindow  window (*rig.shell);

            rig.GoOn();
            notices = window.TakeNotices();
        }

        Assert::AreEqual ((size_t) 1, notices.size());
        Assert::AreEqual (L"\"" + fileName + L"\" doesn't have the disk's latest changes. They were only in the Wayback Machine, and it could not save them before its history was discarded, so they're lost.", notices[0]);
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
