#include "Pch.h"

#include "../EhmTestHelper.h"
#include "Machines/Apple2/Common/Disk2Controller.h"
#include "VirtualTimeRig.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkSessionDriveTimeTests
//
//  When a session times an emulated //c's drive, on one virtual clock
//  (VirtualTimeRig). A read or a write times the drive before its first track,
//  so each is canceled once a track is done.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (CassoLinkSessionDriveTimeTests)
{
public:

    static constexpr const char *  kRead         = "C:\\Box\\read.woz";
    static constexpr const char *  kWritten      = "C:\\Box\\written.dsk";
    static constexpr const char *  kTimed        = "* D1 turns at ";
    static constexpr uint64_t      kLimitMs      = 2 * 60 * 1000;



    //  Runs the operation until its first track is done, and cancels it.
    static void  RunOneTrack (VirtualTimeRig & rig, const std::shared_ptr<LinkOperation> & operation)
    {
        bool  isPast = rig.WaitFor ([&operation] () { return operation->progress.load() > 0; }, kLimitMs);



        Assert::IsTrue (isPast, TextEncoding::NarrowToWide (std::format ("a track is done: {:08X} {}{}", (uint32_t) operation->result, operation->message, rig.Describe (0))).c_str());

        rig.session->Cancel();
        rig.Await (operation);
        Assert::AreEqual<uint32_t> ((uint32_t) HRESULT_FROM_WIN32 (ERROR_CANCELLED), (uint32_t) operation->result, L"the operation is canceled");
    }

    //  A read times the drive on track 0 as it is, so a write that follows
    //  formats track 0 and times the drive again. A second write reuses the
    //  timing of the first. The emulated drive's turn is its track's bits, so
    //  a track 0 written by a drive of another speed can't be modeled here.
    TEST_METHOD (AWrite_TimesTheDriveAgain_AfterARead)
    {
        VirtualTimeRig::Options  options;



        options.machineId = "Apple2c";
        options.disk      = VirtualTimeRig::MakeBlankDos33();

        VirtualTimeRig  rig (std::move (options));

        Assert::IsTrue (rig.isReady, L"the link is ready");
        rig.machine.GetRefs().diskController->SetDriveLag (false);
        rig.fileIo.files[kWritten]  = rig.options.disk;
        rig.fileIo.stamps[kWritten] = FileStamp { rig.options.disk.size(), 1 };

        RunOneTrack (rig, rig.session->ReadDisk (1, kRead, false));
        Assert::AreEqual<size_t> (1, rig.sink.CountLines (0, kTimed), L"the read times the drive");

        RunOneTrack (rig, rig.session->WriteDisk (1, kWritten));
        Assert::AreEqual<size_t> (2, rig.sink.CountLines (0, kTimed), L"the write times the drive again");

        RunOneTrack (rig, rig.session->WriteDisk (1, kWritten));
        Assert::AreEqual<size_t> (2, rig.sink.CountLines (0, kTimed), L"the second write reuses the timing");
    }

    //  An Apple on a network has a real drive too, and a raw write is laid out
    //  for one turn of it.
    TEST_METHOD (AWrite_TimesTheDrive_OverEthernet)
    {
        VirtualTimeRig::Options  options;



        options.machineId = "Apple2eEnhanced";
        options.medium    = VirtualTimeRig::Medium::Network;
        options.disk      = VirtualTimeRig::MakeBlankDos33();

        VirtualTimeRig  rig (std::move (options));

        Assert::IsTrue (rig.isReady, L"the link is ready");
        rig.machine.GetRefs().diskController->SetDriveLag (false);
        rig.fileIo.files[kWritten]  = rig.options.disk;
        rig.fileIo.stamps[kWritten] = FileStamp { rig.options.disk.size(), 1 };

        RunOneTrack (rig, rig.session->WriteDisk (1, kWritten));
        Assert::AreEqual<size_t> (1, rig.sink.CountLines (0, kTimed), L"the write times the drive");
    }
};
