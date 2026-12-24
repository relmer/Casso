#include "Pch.h"

#include "../../EhmTestHelper.h"
#include "../PlacedProgramRig.h"
#include "CassoLink/Diagnostics/DiskRecoveryScan.h"
#include "CassoLink/LinkProgram.h"
#include "Devices/Disk/IDiskImage.h"
#include "Machines/Apple2/Common/Disk2Controller.h"
#include "Machines/Apple2/Common/DriveFaultModel.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  DiskRecoveryScanMachineTests
//
//  The read-only scan on the link program on an emulated //c, with the
//  drive's faults set, from the first sector read to the saved image.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (DiskRecoveryScanMachineTests)
{
public:

    static constexpr int     kTrack      = 1;
    static constexpr size_t  kTrackBytes = NibbleFormat::kSectorsPerTrack * NibbleFormat::kSectorByteSize;

    //  The assembler's cache has the program and the modules, so no test's
    //  time has their assembly in it.
    TEST_CLASS_INITIALIZE (AssembleTheProgramAndModules)
    {
        std::vector<Byte>  bytes;
        std::string        errors;



        AssertSucceeded (LinkProgram::AssembleProgram (bytes, errors));
        AssertSucceeded (LinkProgram::BuildDiskScanModule (bytes, LinkChip::Acia, false));
    }


    static std::vector<Byte>  MakeImage()
    {
        std::vector<Byte>  image (NibbleFormat::kImageByteSize, 0);
        uint32_t           seed  = 57;



        for (Byte & each : image)
        {
            seed = seed * 1664525u + 1013904223u;
            each = (Byte) (seed >> 24);
        }

        return image;
    }


    //  Runs a scan of kTrack with `faults`, and compares the track in its
    //  saved image with the disk's.
    static void  AssertScanMatches (const DriveFaultModel & faults, RecoveryCounts & outCounts)
    {
        std::vector<Byte>             original = MakeImage();
        PlacedProgramRig              rig (original);
        DiskRecoveryScan              scan;
        RecoveryScanOptions           options;
        std::vector<Byte>             before;
        std::vector<Byte>             after;
        std::vector<Byte>             image;
        std::vector<RecoveredSector>  missing;
        size_t                        first    = (size_t) kTrack * kTrackBytes;
        size_t                        last     = first + kTrackBytes;
        Byte                          id       = 0;
        Byte                          version  = 0;



        options.firstTrack          = kTrack;
        options.lastTrack           = kTrack;
        options.retries             = 1;
        options.revolutionsPerTrack = 12;

        before = rig.Sectors();

        AssertSucceeded (rig.host->QueryModule (id, version));
        rig.SetDriveRunning();
        rig.machine.GetRefs().diskController->SetDriveFaults (0, faults);

        AssertSucceeded (scan.Run (*rig.host, options));
        Assert::AreEqual<int> ((int) DiagnosticStatus::Complete, (int) scan.GetStatus());

        AssertSucceeded (scan.BuildImage (DiskFormat::Dsk, image, missing));
        outCounts = scan.GetCounts();

        Logger::WriteMessage (DiskRecoveryScan::GetSummaryText (outCounts).c_str());

        Assert::AreEqual<int> (0,  outCounts.unreadable, L"no sector is unreadable");
        Assert::AreEqual<int> (16, outCounts.good + outCounts.recovered + outCounts.reconstructed, L"every sector of the track has data");
        Assert::IsTrue (std::equal (original.begin() + (ptrdiff_t) first, original.begin() + (ptrdiff_t) last, image.begin() + (ptrdiff_t) first), L"the saved track is the disk's");

        after = rig.Sectors();
        Assert::IsTrue (before == after, L"the disk's sectors are the same");
        Assert::IsFalse (rig.machine.GetDiskStore().GetImage (ProgramRig::kSlot, 0)->IsDirty(), L"the disk has no writes");
    }


    //  The track reads wrong bits at random places, different ones on each
    //  revolution, at its center and a quarter step to each side. Most reads
    //  of a sector fail, so some sectors are recovered from a vote.
    TEST_METHOD (IntermittentTrack_IsSavedWhole_AndNothingIsWritten)
    {
        DriveFaultModel  faults;
        RecoveryCounts   counts;



        faults.SetReadFault (kTrack * 4 - 1, kTrack * 4 + 1, 0.0007);

        AssertScanMatches (faults, counts);
        Assert::IsTrue (counts.recovered > 0, L"some sectors are from a vote");
    }


    //  A stop after the first track: Cancel is sent to the Apple, which reads
    //  no more than the track it is on, and what was read can be saved.
    TEST_METHOD (Stop_EndsTheAppleScan_AndWhatWasReadCanBeSaved)
    {
        std::vector<Byte>             original  = MakeImage();
        PlacedProgramRig              rig (original);
        DiskRecoveryScan              scan;
        RecoveryScanOptions           options;
        std::vector<Byte>             image;
        std::vector<RecoveredSector>  missing;
        Byte                          id        = 0;
        Byte                          version   = 0;
        int                           lastTrack = 0;



        AssertSucceeded (rig.host->QueryModule (id, version));
        rig.SetDriveRunning();

        AssertSucceeded (scan.Run (*rig.host, options, DiskRecoveryScan::SectorFn(), [&] (const RecoveryProgress & progress)
        {
            if (progress.phase == RecoveryPhase::ReadingOnce)
            {
                lastTrack = progress.track;
                scan.RequestStop();
            }
        }));

        Assert::AreEqual<int> ((int) DiagnosticStatus::Canceled, (int) scan.GetStatus());
        Assert::IsTrue (lastTrack <= 2, std::format (L"the scan went on to track {}", lastTrack).c_str());

        AssertSucceeded (scan.BuildImage (DiskFormat::Dsk, image, missing));
        Assert::IsTrue (std::equal (image.begin(), image.begin() + (ptrdiff_t) kTrackBytes, original.begin()), L"track 0");
        Assert::AreEqual<size_t> ((size_t) (NibbleFormat::kTrackCount - 1 - lastTrack) * 16, missing.size());

        AssertSucceeded (rig.host->QueryModule (id, version));
        Assert::AreEqual<int> (LinkProgram::kDiskScanModuleId, id, L"the program runs after the stop");
    }


    //  A stretch of the track that reads as noise at its center and reads a
    //  quarter step to the side.
    TEST_METHOD (BadSpotAtTheCenter_IsReadFromTheSides_AndNothingIsWritten)
    {
        static constexpr size_t  kStartBit = 12000;
        static constexpr size_t  kBitCount = 300;

        DriveFaultModel  faults;
        RecoveryCounts   counts;



        faults.AddBadSpot ({ kTrack * 4, kStartBit, kBitCount });

        AssertScanMatches (faults, counts);
        Assert::AreEqual<int> (16, counts.good + counts.recovered, L"each has two separate results that match");
    }
};
