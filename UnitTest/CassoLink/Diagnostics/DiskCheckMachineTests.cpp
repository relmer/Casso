#include "Pch.h"

#include "DiskCheckRunRig.h"
#include "Machines/Apple2/Common/CpmVolume.h"
#include "Machines/Apple2/Common/Dos33Skeleton.h"
#include "Machines/Apple2/Common/PascalVolume.h"
#include "Machines/Apple2/Common/ProDosSkeleton.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  DiskCheckMachineTests
//
//  The disk check before a format and verify, run in an emulated //c over the
//  link through the real host, on built disks. Every disk with data and an
//  unformatted disk are declined, so the disk must have no writes; a
//  write-protected disk ends before any confirmation.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (DiskCheckMachineTests), public DiskCheckRunRig
{
public:

    TEST_METHOD (Dos33Disk_IsConfirmed_AndDeclinedWritesNothing)
    {
        std::vector<Byte>  image = MakeBlankImage();



        AssertSucceeded (Dos33Skeleton::Write (image, NibbleFormat::kDefaultVolume));

        ProgramRig  rig (image);

        AssertDeclined (rig, "a DOS 3.3 disk, volume 254");
    }


    TEST_METHOD (ProDosDisk_IsConfirmed_AndDeclinedWritesNothing)
    {
        std::vector<Byte>  image = MakeBlankImage();



        AssertSucceeded (ProDosSkeleton::Write (image, "WORK"));

        ProgramRig  rig (image);

        AssertDeclined (rig, "a ProDOS disk, /WORK");
    }


    TEST_METHOD (PascalDisk_IsConfirmed_AndDeclinedWritesNothing)
    {
        std::vector<Byte>  image = MakeBlankImage();



        PascalVolume::WriteBlank ("WORK", PascalVolume::MakeDate (2026, 12, 13), image);

        ProgramRig  rig (image);

        AssertDeclined (rig, "an Apple Pascal disk, WORK:");
    }


    TEST_METHOD (CpmDisk_IsConfirmed_AndDeclinedWritesNothing)
    {
        std::vector<Byte>  image = MakeBlankImage();



        CpmVolume::WriteBlank (image);

        ProgramRig  rig (image);

        AssertDeclined (rig, "a CP/M disk");
    }


    TEST_METHOD (DataOnOneTrack_IsConfirmed_AndDeclinedWritesNothing)
    {
        std::vector<Byte>  image = MakeBlankImage();



        AssertSucceeded (Dos33Skeleton::Write (image, NibbleFormat::kDefaultVolume));

        ProgramRig  rig (image);

        EraseTracks (rig, kOneDataTrack);

        AssertDeclined (rig, "This is a DOS 3.3 disk, volume 254.");
    }


    TEST_METHOD (UnformattedDisk_IsConfirmed_AndDeclinedWritesNothing)
    {
        ProgramRig  rig (MakeBlankImage());



        EraseTracks (rig, -1);

        AssertDeclined (rig, "Casso Drive Test can't read this disk. It may be unformatted or copy-protected. Erase it and run the test?");
    }


    TEST_METHOD (UnformattedDisk_Confirmed_GoesAhead)
    {
        ProgramRig  rig (MakeBlankImage());
        CheckRun    run;



        EraseTracks (rig, -1);

        RunCheck (rig, true, run);

        Assert::IsTrue (run.outcome == DiskCheckOutcome::Go, L"the outcome");
        Assert::IsTrue (run.log == std::vector<std::string> { "confirm" }, L"one prompt");
        Assert::AreEqual<int> (0, run.status.error, L"the verify's Status");
        Assert::AreEqual<size_t> (1, run.tracks, L"the track is tested");
    }


    TEST_METHOD (WriteProtectedDisk_EndsBeforeAConfirmation)
    {
        std::vector<Byte>  image = MakeBlankImage();



        AssertSucceeded (Dos33Skeleton::Write (image, NibbleFormat::kDefaultVolume));

        ProgramRig  rig (image);
        CheckRun    run;

        rig.machine.GetDiskStore().GetImage (ProgramRig::kSlot, 0)->SetWriteProtected (true);

        RunCheck (rig, true, run);

        Assert::IsTrue (run.outcome == DiskCheckOutcome::WriteProtected, L"the outcome");
        Assert::IsTrue (run.log == std::vector<std::string> { "protected" }, L"the write-protected message, with no confirmation");
    }
};
