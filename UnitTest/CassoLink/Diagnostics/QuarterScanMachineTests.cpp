#include "Pch.h"

#include "DriveTestRunRig.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  QuarterScanMachineTests
//
//  The quarter-track scan and the capture of one track in an emulated //c over
//  the link, and a scan whose line drops.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (QuarterScanMachineTests), public DriveTestRunRig
{
public:

    TEST_METHOD (Scan_WholeTracks_HasNoFindings_WritesNothing_InUnderFiveMinutes)
    {
        ProgramRig  rig (std::vector<Byte> {});
        ScanRun     run;



        MountFixture (rig, kWholeTracksFixture);
        RunScan (rig, run);

        for (int track = 0; track < QuarterTrackScan::kTrackCount; track++)
        {
            Assert::IsTrue (run.samples[(size_t) (track * QuarterTrackScan::kPositionsPerTrack)].strength >= QuarterTrackScan::kDataStrength,
                            std::format (L"track {} reads as data", track).c_str());
        }

        Assert::IsTrue (run.findings.empty(), L"no findings");
        Assert::IsTrue (run.elapsedMs < kScanLimitMs, std::format (L"the scan took {:.0f} ms", run.elapsedMs).c_str());

        AssertResultsAreaMatches (run);

        rig.machine.GetRunner().RunCycles (kSpinDownCycles);
        Assert::IsFalse (rig.machine.GetRefs().diskController->GetLines().IsMotorOn(), L"the motor is off at the end");
    }


    TEST_METHOD (Scan_OffCenterFixture_FlagsItsTrack_WritesNothing)
    {
        ProgramRig  rig (std::vector<Byte> {});
        ScanRun     run;



        MountFixture (rig, kOffCenterFixture);
        RunScan (rig, run);

        Assert::AreEqual<size_t> (1, run.findings.size(), L"one finding");
        Assert::AreEqual<int> ((int) QuarterTrackFindingKind::OffCenterTrack, (int) run.findings[0].kind, L"an off-center track");
        Assert::AreEqual (kOffCenterTrack,    run.findings[0].track,          L"the fixture's track");
        Assert::AreEqual (kOffCenterQuarters, run.findings[0].offsetQuarters, L"a quarter track out");
        Assert::IsTrue (run.elapsedMs < kScanLimitMs, std::format (L"the scan took {:.0f} ms", run.elapsedMs).c_str());
    }


    //  The capture of a whole track is the fixture's track, from wherever the
    //  read started: the same nibbles in the same order around the track. The
    //  WOZ it builds loads, and its track has every sector's address field.
    TEST_METHOD (Capture_Track_MatchesTheFixturesNibbles_AndOpens)
    {
        ProgramRig                 rig (std::vector<Byte> {});
        TrackCaptureResult         result;
        DiskImage                  captured;
        std::vector<Byte>          expected;
        std::vector<Byte>          actual;
        std::vector<Byte>          twice;
        FramedTrack                framed;
        std::vector<LocatedField>  fields;
        std::set<int>              sectors;
        HRESULT                    hr       = S_OK;
        size_t                     start    = 0;
        bool                       isFound  = false;



        MountFixture (rig, kNormalFixture);
        FrameTrack (*rig.machine.GetDiskStore().GetImage (ProgramRig::kSlot, 0), kCaptureTrack, expected);

        rig.stream->CloseAfter (rig.stream->GetCycles() + kCaptureCycles);

        hr = TrackCaptureTest::Capture (*rig.host, 1, kCaptureTrack * QuarterTrackScan::kPositionsPerTrack, result);
        Logger::WriteMessage (std::format ("capture: hr {:08X}, {} bytes, {} nibbles, {} bits\n", (uint32_t) hr, result.woz.size(), result.nibbleCount, result.bitCount).c_str());
        AssertSucceeded (hr);

        Assert::AreEqual (TrackCaptureTest::kReads, result.matchCount, L"every read is the same");
        Assert::IsTrue   (result.hasSectors);
        Assert::AreEqual (16, result.goodSectors);

        AssertSucceeded (WozLoader::Load (result.woz, captured));
        FrameTrack (captured, kCaptureTrack, actual);

        Logger::WriteMessage (std::format ("fixture {} nibbles, capture {} nibbles\n", expected.size(), actual.size()).c_str());
        Assert::IsFalse (expected.empty(), L"the fixture's track has nibbles");
        Assert::AreEqual (expected.size(), actual.size(), L"as many nibbles as the fixture's track");

        twice = expected;
        twice.insert (twice.end(), expected.begin(), expected.end());

        for (start = 0; start < expected.size() && !isFound; start++)
        {
            isFound = std::equal (actual.begin(), actual.end(), twice.begin() + (ptrdiff_t) start);
        }

        Assert::IsTrue (isFound, L"the capture is the fixture's track, rotated");

        LatchFramer::Frame   (*TrackCopy::MakeFromImage (captured, captured.GetMappedSlot (kCaptureTrack * QuarterTrackScan::kPositionsPerTrack)), framed);
        FieldLocator::Locate (framed, FieldMarks::MakeStandard(), fields);

        for (const LocatedField & field : fields)
        {
            if (field.role == FieldRole::Address && field.pairedField >= 0)
            {
                sectors.insert (field.sector);
            }
        }

        Assert::AreEqual<size_t> ((size_t) TrackVerifyTest::kSectorsPerTrack, sectors.size(), L"every sector's address and data field");
    }


    TEST_METHOD (Scan_LineDrops_AppleFinishes_ResultsMatchOnReconnect)
    {
        ProgramRig  rig      (std::vector<Byte> {});
        ProgramRig  wholeRig (std::vector<Byte> {});
        const Byte  request[] = { 1, 0, (Byte) kDropLastPosition };



        AssertDroppedRunMatches (rig, wholeRig, CassoLinkCodec::kDriveTestScan, request, kDropAfterGroups);
    }
};
