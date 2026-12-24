#include "Pch.h"

#include "../../EhmTestHelper.h"
#include "../../UiTests/InMemoryFileSystem.h"
#include "CassoLink/CassoLinkCodec.h"
#include "CassoLink/CassoLinkHost.h"
#include "CassoLink/Diagnostics/DiskRecoveryScan.h"
#include "CassoLink/Diagnostics/IDiskRecoveryLink.h"
#include "Devices/Disk/IDiskImage.h"
#include "Machines/Apple2/Common/SectorInterleave.h"
#include "RecoveryTestTrack.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  FakeRecoveryLink
//
//  An Apple with a disk whose tracks are RecoveryTestTracks. A sector in
//  `failures` fails that many reads before it reads, and its captures have
//  a different bit dropped on each pass, or with isSameEdit the same one.
//
////////////////////////////////////////////////////////////////////////////////

class FakeRecoveryLink : public IDiskRecoveryLink
{
public:
    static constexpr int   kNeverReads = INT_MAX;
    static constexpr Byte  kResultBad  = 3;

    struct CaptureCall
    {
        int   position       = 0;
        bool  isRecalibrated = false;
    };

    std::map<std::pair<int, int>, int>  failures;
    bool                                isSameEdit    = false;
    Byte                                error         = CassoLinkHost::kErrorNone;
    std::pair<int, int>                 badCrc        = { -1, -1 };
    HRESULT                             hrCapture     = S_OK;
    std::vector<std::vector<Byte>>      requests;
    std::vector<CaptureCall>            captures;
    int                                 cancels       = 0;


    static const RecoveryTestTrack  & GetTrack (int track)
    {
        static std::map<int, RecoveryTestTrack>  s_tracks;



        return s_tracks.try_emplace (track, track).first->second;
    }


    HRESULT  ReadDiskSectors (std::span<const Byte> request, const DiskReplyFn & reply, CassoLinkStatus & outStatus) override
    {
        int                                  first = request[1];
        int                                  last  = request[2];
        std::map<int, std::array<Byte, 16>>  results;



        requests.emplace_back (request.begin(), request.end());
        outStatus       = {};
        outStatus.error = error;
        m_isCanceled    = false;

        for (int retry = 0; error == CassoLinkHost::kErrorNone && retry <= request[3]; retry++)
        {
            for (int track = first; track <= last && !m_isCanceled; track++)
            {
                auto  & row = results.try_emplace (track, MakeUnread()).first->second;

                if (std::any_of (row.begin(), row.end(), [] (Byte each) { return each != 0; }))
                {
                    SendTrack (track, retry, row, reply);
                }
            }
        }

        return S_OK;
    }


    HRESULT  CancelDiskRead() override
    {
        cancels++;
        m_isCanceled = true;

        return S_OK;
    }


    HRESULT  CaptureDiskTrack (Byte, Byte position, bool isRecalibrated, std::vector<Byte> & outBytes, CassoLinkStatus & outStatus) override
    {
        static constexpr size_t  kStep = 613;

        int                        trackNumber = (position + 1) / 4;
        const RecoveryTestTrack  & track       = GetTrack (trackNumber);
        RecoveryTestTrack::Edits   passes[2];



        outStatus = {};

        for (RecoveryTestTrack::Edits & pass : passes)
        {
            size_t  at = isSameEdit ? 100 : 100 + (m_passes * kStep) % 2500;

            m_passes++;

            for (const auto & [place, count] : failures)
            {
                if (place.first == trackNumber && count > 0)
                {
                    pass.push_back ({ isSameEdit ? RecoveryTestTrack::EditKind::Flip : RecoveryTestTrack::EditKind::Drop, track.GetFieldAt (place.second) + at });
                }
            }
        }

        captures.push_back ({ position, isRecalibrated });
        outBytes = track.Capture (passes[0], passes[1]);

        return hrCapture;
    }


private:
    static std::array<Byte, 16>  MakeUnread()
    {
        std::array<Byte, 16>  row;



        row.fill (DiskRecoveryScan::kResultNotRead);

        return row;
    }


    void  SendTrack (int track, int retry, std::array<Byte, 16> & ioRow, const DiskReplyFn & reply)
    {
        CassoLinkPacket  packet;



        for (int sector = 0; sector < (int) ioRow.size(); sector++)
        {
            auto  failure = failures.find ({ track, sector });

            if (ioRow[(size_t) sector] == 0)
            {
                continue;
            }

            if (failure != failures.end() && failure->second > 0)
            {
                failure->second -= failure->second == kNeverReads ? 0 : 1;
                ioRow[(size_t) sector] = kResultBad;
                continue;
            }

            ioRow[(size_t) sector] = 0;
            SendPage (track, sector, reply);
        }

        packet.command = CassoLinkCodec::kDiskScanTrack;
        packet.payload.push_back ((Byte) track);
        packet.payload.insert (packet.payload.end(), ioRow.begin(), ioRow.end());
        packet.payload.push_back ((Byte) retry);
        reply (packet);
    }


    void  SendPage (int track, int sector, const DiskReplyFn & reply)
    {
        CassoLinkPacket                     packet;
        const SectorRecovery::SectorData  & data = GetTrack (track).GetData (sector);
        Word                                crc  = CassoLinkCodec::ComputeCrc (data);



        if (badCrc == std::pair (track, sector))
        {
            crc ^= 1;
        }

        packet.command = CassoLinkCodec::kDriveTestPage;
        packet.payload.push_back ((Byte) ((track << 4) | sector));
        packet.payload.insert (packet.payload.end(), data.begin(), data.end());
        packet.payload.push_back ((Byte) crc);
        packet.payload.push_back ((Byte) (crc >> 8));
        reply (packet);
    }


    size_t  m_passes     = 0;
    bool    m_isCanceled = false;
};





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


    TEST_METHOD (Scan_NeverWrites)
    {
        Assert::IsFalse (DiskRecoveryScan().WritesToDisk());
    }
};
