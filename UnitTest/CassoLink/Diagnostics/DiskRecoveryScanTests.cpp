#include "Pch.h"

#include "../../EhmTestHelper.h"
#include "../../UiTests/InMemoryFileSystem.h"
#include "CassoLink/CassoLinkCodec.h"
#include "CassoLink/CassoLinkHost.h"
#include "CassoLink/Diagnostics/DiskRecoveryScan.h"
#include "CassoLink/Diagnostics/RecoveryScanVerdict.h"
#include "CassoLink/Diagnostics/IDiskRecoveryLink.h"
#include "Devices/Disk/IDiskImage.h"
#include "Machines/Apple2/Common/SectorInterleave.h"
#include "FakeRecoveryLink.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  DiskRecoveryScanTests
//
//  The order of a scan's reads and captures, its limits, a stopped scan, and
//  the saved image and results.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (DiskRecoveryScanTests)
{
public:
    static constexpr int  kTrack  = 3;
    static constexpr int  kSector = 5;

    static RecoveryScanOptions  MakeOptions (int firstTrack, int lastTrack)
    {
        RecoveryScanOptions  options;



        options.firstTrack = firstTrack;
        options.lastTrack  = lastTrack;

        return options;
    }


    static void  AssertClass (SectorClass expected, const DiskRecoveryScan & scan, int track, int sector)
    {
        Assert::AreEqual<int> ((int) expected, (int) scan.GetSector (track, sector).sectorClass, std::format (L"track {}, sector {}", track, sector).c_str());
    }


    //  The tracks of an image, in file order.
    static std::vector<Byte>  MakeImage (int firstTrack, int lastTrack, const int (& order)[16])
    {
        std::vector<Byte>  image (NibbleFormat::kImageByteSize, 0);



        for (int track = firstTrack; track <= lastTrack; track++)
        {
            for (int sector = 0; sector < 16; sector++)
            {
                const auto  & data = FakeRecoveryLink::GetTrack (track).GetData (sector);

                std::copy (data.begin(), data.end(), image.begin() + (track * 16 + order[sector]) * 256);
            }
        }

        return image;
    }


    TEST_METHOD (GoodDisk_IsReadTwice_AndNoTrackIsCaptured)
    {
        FakeRecoveryLink   link;
        DiskRecoveryScan   scan;
        std::vector<Byte>  first  = { 1, 0, 34, 3 };
        std::vector<Byte>  second = { 1, 0, 34, 0 };



        AssertSucceeded (scan.Run (link, {}));

        Assert::AreEqual<size_t> (2, link.requests.size());
        Assert::IsTrue (link.requests[0] == first,  L"every track, with the retries");
        Assert::IsTrue (link.requests[1] == second, L"and once more");
        Assert::AreEqual<size_t> (0, link.captures.size());
        Assert::AreEqual<int> (560, scan.GetCounts().good);
        Assert::AreEqual<int> ((int) DiagnosticStatus::Complete, (int) scan.GetStatus());
    }


    //  Every sector is read once before any is read again, and sectors are
    //  read again before any capture.
    TEST_METHOD (Phases_AreInOrder_AndOnlyTheFailedTrackIsCaptured)
    {
        FakeRecoveryLink            link;
        DiskRecoveryScan            scan;
        std::vector<RecoveryPhase>  phases;
        std::vector<int>            capturedTracks;



        link.failures[{ kTrack, kSector }] = FakeRecoveryLink::kNeverReads;
        link.failures[{ kTrack + 1, 2 }]   = 1;

        AssertSucceeded (scan.Run (link, MakeOptions (0, 5), DiskRecoveryScan::SectorFn(), [&] (const RecoveryProgress & progress)
        {
            if (phases.empty() || phases.back() != progress.phase)
            {
                phases.push_back (progress.phase);
            }

            if (progress.phase == RecoveryPhase::Capturing)
            {
                capturedTracks.push_back (progress.track);
            }
        }));

        Assert::IsTrue (phases == std::vector<RecoveryPhase> { RecoveryPhase::ReadingOnce, RecoveryPhase::Rereading, RecoveryPhase::Confirming, RecoveryPhase::Capturing, RecoveryPhase::Finished });
        Assert::IsTrue (!capturedTracks.empty() && std::all_of (capturedTracks.begin(), capturedTracks.end(), [] (int track) { return track == kTrack; }), L"one track is captured");

        AssertClass (SectorClass::Recovered, scan, kTrack,     kSector);
        AssertClass (SectorClass::Good,      scan, kTrack,     0);
        AssertClass (SectorClass::Good,      scan, kTrack + 1, 2);
        Assert::IsTrue (scan.GetSector (kTrack, kSector).data == FakeRecoveryLink::GetTrack (kTrack).GetData (kSector), L"the recovered data");
    }


    //  The center, a quarter step out, a quarter step in, and again, with
    //  the arm sent to track 0 before the first alone, up to the limit.
    TEST_METHOD (Captures_TakeEachPositionInTurn_UpToTheLimit)
    {
        FakeRecoveryLink     link;
        DiskRecoveryScan     scan;
        RecoveryScanOptions  options = MakeOptions (kTrack, kTrack);
        int                  most    = 0;



        link.failures[{ kTrack, kSector }] = FakeRecoveryLink::kNeverReads;
        link.isSameEdit                    = true;

        AssertSucceeded (scan.Run (link, options, DiskRecoveryScan::SectorFn(), [&most] (const RecoveryProgress & progress) { most = std::max (most, progress.revolutions); }));

        Assert::AreEqual<int> (RecoveryScanOptions::kDefaultRevolutions, most, L"the revolutions");
        Assert::AreEqual<size_t> (RecoveryScanOptions::kDefaultRevolutions / DiskRecoveryScan::kRevolutionsPerCapture, link.captures.size());

        for (size_t at = 0; at < link.captures.size(); at++)
        {
            static constexpr int  kOffsets[] = { 0, -1, 1 };

            Assert::AreEqual<int>  (kTrack * 4 + kOffsets[at % 3], link.captures[at].position);
            Assert::AreEqual<bool> (at == 0, link.captures[at].isRecalibrated);
        }

        AssertClass (SectorClass::Unreadable, scan, kTrack, kSector);
        AssertClass (SectorClass::Good,       scan, kTrack, kSector + 1);
    }


    TEST_METHOD (Track0_HasNoPositionOutsideIt)
    {
        FakeRecoveryLink     link;
        DiskRecoveryScan     scan;
        RecoveryScanOptions  options = MakeOptions (0, 0);



        link.failures[{ 0, 0 }] = FakeRecoveryLink::kNeverReads;
        link.isSameEdit         = true;
        options.revolutionsPerTrack = 8;

        AssertSucceeded (scan.Run (link, options));

        Assert::AreEqual<size_t> (4, link.captures.size());
        Assert::IsTrue (std::all_of (link.captures.begin(), link.captures.end(), [] (const auto & each) { return each.position == 0 || each.position == 1; }));
    }


    TEST_METHOD (PageWithABadCrc_IsNotUsed)
    {
        FakeRecoveryLink     link;
        DiskRecoveryScan     scan;
        RecoveryScanOptions  options = MakeOptions (kTrack, kTrack);



        link.badCrc                 = { kTrack, kSector };
        options.revolutionsPerTrack = 0;

        AssertSucceeded (scan.Run (link, options));

        AssertClass (SectorClass::Unreadable, scan, kTrack, kSector);
    }


    //  A stop in the first pass: the tracks read so far can be saved, and the
    //  rest are listed.
    TEST_METHOD (StopInTheFirstPass_LeavesWhatWasRead)
    {
        FakeRecoveryLink              link;
        DiskRecoveryScan              scan;
        std::vector<Byte>             image;
        std::vector<RecoveredSector>  missing;
        bool                          canSaveEarly = false;



        AssertSucceeded (scan.Run (link, {}, DiskRecoveryScan::SectorFn(), [&] (const RecoveryProgress & progress)
        {
            if (progress.phase == RecoveryPhase::ReadingOnce && progress.track == 4)
            {
                canSaveEarly = scan.CanSave();
                scan.RequestStop();
            }
        }));

        Assert::IsFalse (canSaveEarly, L"not while the first pass runs");
        Assert::AreEqual<int> (1, link.cancels, L"one Cancel");
        Assert::AreEqual<size_t> (1, link.requests.size());
        Assert::AreEqual<int> ((int) DiagnosticStatus::Canceled, (int) scan.GetStatus());
        AssertClass (SectorClass::ReadOnce, scan, 4, 0);
        AssertClass (SectorClass::NotRead,  scan, 5, 0);

        Assert::IsTrue (scan.CanSave());
        AssertSucceeded (scan.BuildImage (DiskFormat::Dsk, image, missing));
        Assert::IsTrue (image == MakeImage (0, 4, SectorInterleave::kDsk_PhysicalToFile));
        Assert::AreEqual<size_t> (30 * 16, missing.size());
    }


    TEST_METHOD (StopWhileCapturing_EndsAfterTheCapture_AndKeepsTheReads)
    {
        FakeRecoveryLink  link;
        DiskRecoveryScan  scan;
        bool              canSave = false;



        link.failures[{ kTrack, kSector }] = FakeRecoveryLink::kNeverReads;
        link.isSameEdit                    = true;

        AssertSucceeded (scan.Run (link, MakeOptions (0, 5), DiskRecoveryScan::SectorFn(), [&] (const RecoveryProgress & progress)
        {
            if (progress.phase == RecoveryPhase::Capturing)
            {
                canSave = scan.CanSave();
                scan.RequestStop();
            }
        }));

        Assert::AreEqual<size_t> (1, link.captures.size());
        Assert::AreEqual<int> (0, link.cancels, L"no sector read to cancel");
        Assert::IsTrue (canSave, L"an image can be saved while the scan captures");
        Assert::AreEqual<int> ((int) DiagnosticStatus::Canceled, (int) scan.GetStatus());
        AssertClass (SectorClass::Good, scan, 5, 0);
    }


    TEST_METHOD (NoDiskAndNoDrive_EndTheScan)
    {
        const std::pair<Byte, DiagnosticStatus>  cases[] = { { CassoLinkHost::kErrorNotFound, DiagnosticStatus::NoDisk }, { CassoLinkHost::kErrorDrive, DiagnosticStatus::NoDrive } };



        for (const auto & [error, status] : cases)
        {
            FakeRecoveryLink  link;
            DiskRecoveryScan  scan;

            link.error = error;

            AssertSucceeded (scan.Run (link, {}));
            Assert::AreEqual<int> ((int) status, (int) scan.GetStatus());
            Assert::AreEqual<size_t> (1, link.requests.size());
            Assert::IsFalse (scan.CanSave(), L"nothing was read");
        }
    }


    TEST_METHOD (NoDisk_AfterEveryTrackFailed_HasNoUnreadableSectors)
    {
        FakeRecoveryLink  link;
        DiskRecoveryScan  scan;



        for (int sector = 0; sector < DiskRecoveryScan::kSectorsPerTrack; sector++)
        {
            for (int track = 0; track < DiskRecoveryScan::kTrackCount; track++)
            {
                link.failures[{ track, sector }] = FakeRecoveryLink::kNeverReads;
            }
        }

        link.error               = CassoLinkHost::kErrorNotFound;
        link.isErrorAfterTheRead = true;

        AssertSucceeded (scan.Run (link, {}));
        Assert::AreEqual<int> ((int) DiagnosticStatus::NoDisk, (int) scan.GetStatus());

        for (int track = 0; track < DiskRecoveryScan::kTrackCount; track++)
        {
            AssertClass (SectorClass::NotRead, scan, track, 0);
            AssertClass (SectorClass::NotRead, scan, track, 15);
        }
    }


    TEST_METHOD (LinkFailureWhileCapturing_Fails_AndTheReadsCanBeSaved)
    {
        FakeRecoveryLink  link;
        DiskRecoveryScan  scan;
        HRESULT           hr = S_OK;



        link.failures[{ kTrack, kSector }] = FakeRecoveryLink::kNeverReads;
        link.hrCapture                     = HRESULT_FROM_WIN32 (ERROR_TIMEOUT);

        hr = scan.Run (link, MakeOptions (0, 5));

        Assert::AreEqual<HRESULT> (HRESULT_FROM_WIN32 (ERROR_TIMEOUT), hr);
        Assert::AreEqual<int> ((int) DiagnosticStatus::Failed, (int) scan.GetStatus());
        Assert::IsTrue (scan.CanSave());
    }


    //  The unreadable sector has zeros at its place in each file order, and
    //  is listed.
    TEST_METHOD (SavedImage_HasZerosInTheUnreadableSector_InBothOrders)
    {
        FakeRecoveryLink   link;
        DiskRecoveryScan   scan;
        InMemoryFileSystem fileSystem;



        link.failures[{ kTrack, kSector }] = FakeRecoveryLink::kNeverReads;
        link.isSameEdit                    = true;

        AssertSucceeded (scan.Run (link, {}));

        for (DiskFormat format : { DiskFormat::Dsk, DiskFormat::Po })
        {
            const int                  (& order)[16] = format == DiskFormat::Po ? SectorInterleave::kPo_PhysicalToFile : SectorInterleave::kDsk_PhysicalToFile;
            std::vector<Byte>             expected   = MakeImage (0, 34, order);
            std::vector<RecoveredSector>  missing;
            std::string                   saved;
            auto                          zeros      = expected.begin() + (kTrack * 16 + order[kSector]) * 256;

            std::fill (zeros, zeros + 256, (Byte) 0);

            AssertSucceeded (scan.SaveImage (fileSystem, L"C:\\Recovered.dsk", format, missing));
            AssertSucceeded (fileSystem.ReadAllText (L"C:\\Recovered.dsk", saved));

            Assert::AreEqual<size_t> (NibbleFormat::kImageByteSize, saved.size());
            Assert::IsTrue (std::equal (expected.begin(), expected.end(), saved.begin(), [] (Byte a, char b) { return a == (Byte) b; }));
            Assert::AreEqual<size_t> (1, missing.size());
            Assert::AreEqual<int> (kTrack,  missing[0].track);
            Assert::AreEqual<int> (kSector, missing[0].sector);
        }
    }


    TEST_METHOD (BuildImage_BeforeARun_IsNotReady)
    {
        DiskRecoveryScan              scan;
        std::vector<Byte>             image;
        std::vector<RecoveredSector>  missing;



        Assert::AreEqual<HRESULT> (HRESULT_FROM_WIN32 (ERROR_NOT_READY), scan.BuildImage (DiskFormat::Dsk, image, missing));
    }


    TEST_METHOD (SavedResults_DecodeToTheSameClasses)
    {
        FakeRecoveryLink             link;
        DiskRecoveryScan             scan;
        std::vector<Byte>            results;
        DiskRecoveryScan::ClassList  classes = {};
        DiagnosticReport             report;



        link.failures[{ kTrack, kSector }] = FakeRecoveryLink::kNeverReads;
        link.failures[{ kTrack, 0 }]       = 2;

        AssertSucceeded (scan.Run (link, {}));
        scan.BuildResults (6, 1, results);

        AssertSucceeded (DiskRecoveryScan::DecodeClasses (results, classes));

        for (const RecoveredSector & sector : scan.GetSectors())
        {
            Assert::AreEqual<int> ((int) sector.sectorClass, (int) classes[(size_t) (sector.track * 16 + sector.sector)]);
        }

        AssertSucceeded (scan.Decode (results, report));
        Assert::AreEqual<std::string> ("Sectors: 559 good, 1 recovered, 0 reconstructed, 0 unreadable", report.summary);
        Assert::AreEqual<int> (2, results[DiskRecoveryScan::kResultsHeaderSize + kTrack * DiskRecoveryScan::kRowSize + 16], L"the retries of the sector that read on its second");
        Assert::AreEqual<int> (3, results[DiskRecoveryScan::kResultsHeaderSize + kTrack * DiskRecoveryScan::kRowSize + 16 + kSector], L"and of the one that never did");
    }


    TEST_METHOD (SavedResults_HaveTheAngles_AndAnOlderRunHasNone)
    {
        FakeRecoveryLink   link;
        DiskRecoveryScan   scan;
        std::vector<Byte>  results;
        DiagnosticReport   report;
        RecoveryScanData   data;



        link.angles[4] = { 3, 8, 400 };

        AssertSucceeded (scan.Run (link, {}));
        scan.BuildResults (6, 1, results);
        AssertSucceeded (scan.Decode (results, report));

        AssertSucceeded (RecoveryScanData::Decode (report, data));
        Assert::IsTrue        (data.angles[4].IsTimed());
        Assert::AreEqual<int> (400, data.angles[4].nibbles);
        Assert::IsFalse       (data.angles[5].IsTimed());

        report.results.resize (DiskRecoveryScan::kResultsAreaSize);

        AssertSucceeded (RecoveryScanData::Decode (report, data));
        Assert::IsFalse       (data.angles[4].IsTimed(), L"a run saved with no angles");
        Assert::AreEqual<int> (560, data.GetCounts().good);
    }


    TEST_METHOD (SavedResults_HaveTheDataAndHowManyTimesItWasRead)
    {
        FakeRecoveryLink              link;
        DiskRecoveryScan              scan;
        std::vector<Byte>             results;
        std::vector<Byte>             image;
        std::vector<Byte>             saved;
        std::vector<RecoveredSector>  missing;
        DiagnosticReport              report;
        RecoveryScanData              data;



        link.failures[{ kTrack, kSector }] = FakeRecoveryLink::kNeverReads;
        link.isSameEdit                    = true;

        AssertSucceeded (scan.Run (link, {}));
        scan.BuildResults (6, 1, results);
        AssertSucceeded (scan.Decode (results, report));
        AssertSucceeded (RecoveryScanData::Decode (report, data));

        for (DiskFormat format : { DiskFormat::Dsk, DiskFormat::Po })
        {
            AssertSucceeded (scan.BuildImage (format, image, missing));
            AssertSucceeded (DiskRecoveryScan::ToImage (data.sectors, format, saved));
            Assert::IsTrue  (image == saved);
        }

        Assert::AreEqual<int> (1,  data.GetMissing().unreadable);
        Assert::AreEqual<int> (3,  data.effort.retries[RecoveryScanData::GetIndex (kTrack, kSector)]);
        Assert::AreEqual<int> (50, data.effort.turns[kTrack]);
        Assert::AreEqual<int> (0,  data.effort.turns[kTrack + 1]);

        report.results.resize (DiskRecoveryScan::kOffsetTurns);

        AssertSucceeded (RecoveryScanData::Decode (report, data));
        Assert::IsTrue        (data.sectors.empty(), L"a run saved with no data");
        Assert::AreEqual<int> (0, data.effort.turns[kTrack]);
    }


    TEST_METHOD (Scan_NeverWrites)
    {
        Assert::IsFalse (DiskRecoveryScan().WritesToDisk());
    }
};
