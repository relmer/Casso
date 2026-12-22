#include "Pch.h"

#include "EhmTestHelper.h"
#include "FixtureProvider.h"
#include "GuestSession.h"
#include "TestMachine.h"
#include "CassoLink/CassoLinkHost.h"
#include "CassoLink/LinkProgram.h"
#include "CassoLink/ProgramRig.h"
#include "CassoLink/Session/CassoLinkCapture.h"
#include "CassoLink/Session/RawWritePass.h"
#include "CassoLink/Session/RawWriteStream.h"
#include "Core/TextEncoding.h"
#include "DiskCheck/BootCheck.h"
#include "Devices/Disk/DiskImage.h"
#include "Machines/Apple2/Common/Disk2Controller.h"
#include "Machines/Apple2/Common/SectorDecodeReport.h"
#include "Machines/Apple2/Common/VolumeImage.h"
#include "Machines/Apple2/Common/WozLoader.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  DelayedByteStream
//
//  The PC's end of the link, which runs the machine a pseudorandom count of
//  cycles, up to a revolution, before each request is written, so each read
//  starts at another angle. The counts depend only on the seed. Time on the
//  link is the inner stream's, so a timeout is the machine's time too.
//
////////////////////////////////////////////////////////////////////////////////

class DelayedByteStream : public IByteStream
{
public:
    DelayedByteStream (TestMachine & machine, std::shared_ptr<IByteStream> inner, uint32_t seed) : m_machine (machine), m_inner (std::move (inner)), m_state (seed * 2654435761u + 12345u) {}

    HRESULT  Write (const Byte * data, size_t count) override
    {
        m_state = m_state * 1664525u + 1013904223u;
        m_machine.RunCycles ((m_state >> 8) % s_kMostCycles);

        return m_inner->Write (data, count);
    }

    HRESULT  Read (Byte * buffer, size_t capacity, DWORD timeoutMs, size_t & outRead) override { return m_inner->Read (buffer, capacity, timeoutMs, outRead); }
    size_t   GetReadableCount() override                                                    { return m_inner->GetReadableCount(); }
    bool     IsClosed() const override                                                      { return m_inner->IsClosed(); }
    void     Close() override                                                               { m_inner->Close(); }
    uint64_t GetTickMs() override                                                           { return m_inner->GetTickMs(); }
    void     Pause (uint64_t microseconds) override                                         { m_inner->Pause (microseconds); }
    bool     IsClockedByReads() const override                                              { return m_inner->IsClockedByReads(); }

private:
    static constexpr uint32_t  s_kMostCycles = 204'000;   // a revolution

    TestMachine                   & m_machine;
    std::shared_ptr<IByteStream>    m_inner;
    uint32_t                        m_state;
};





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkCaptureScenarioTests
//
//  A WOZ mounted in an emulated //c and captured raw over the link, every
//  quarter-track position: each whole and half track the source has data at
//  reads the same in the capture, as a rotation of the source's stream.
//  Casso's drive steps by half tracks, so the odd quarter tracks a real drive
//  steps to with two phases on aren't compared. The disks are
//  CiderPress II's samples, fetched by scripts/FetchCiderPressTestFiles.ps1,
//  and a copy-protected game from the game images, whose capture is booted.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (CassoLinkCaptureScenarioTests)
{
public:

    static std::vector<uint8_t>  GetBits (const DiskImage & image, int quarterTrack)
    {
        std::vector<uint8_t>  bits;
        int                   slot = image.ResolveQuarterTrack (quarterTrack);



        for (size_t at = 0; slot >= 0 && at < image.GetTrackBitCount (slot); at++)
        {
            bits.push_back (image.ReadBit (slot, at));
        }

        return bits;
    }

    static bool  IsRotationOf (const std::vector<uint8_t> & captured, const std::vector<uint8_t> & track)
    {
        size_t  n = track.size();



        for (size_t start = 0; captured.size() == n && start < n; start++)
        {
            size_t  at = 0;

            while (at < n && track[(start + at) % n] == captured[at])
            {
                at++;
            }

            if (at == n)
            {
                return true;
            }
        }

        return false;
    }

    //  Captures the fixture and compares each quarter track; returns the
    //  positions that differ, and the capture in outResult.
    static std::vector<int>  CaptureAndCompare (const char * fixture, CassoLinkCapture::Result & outResult)
    {
        FixtureProvider            fixtures;
        std::vector<Byte>          source;
        std::vector<Byte>          module;
        DiskImage                  original;
        DiskImage                  captured;
        CassoLinkCapture::Result   result;
        std::vector<int>           differ;
        std::string                log;



        AssertSucceeded (fixtures.OpenFixture (fixture, source));

        ProgramRig  rig (std::vector<Byte> (143360, 0));

        AssertSucceeded (rig.machine.GetDiskStore().MountFromBytes (ProgramRig::kSlot, 0, "", DiskFormat::Woz, source));
        AssertSucceeded (WozLoader::Load (source, original));

        AssertSucceeded (LinkProgram::BuildCaptureModule (module));
        AssertSucceeded (CassoLinkCapture::Capture (*rig.host, 1, module, "2026-11-11T00:00:00Z", {}, result));
        AssertSucceeded (WozLoader::Load (result.woz, captured));

        for (int quarter = 0; quarter <= CassoLinkCapture::kLastPosition; quarter += 2)
        {
            std::vector<uint8_t>  fromSource = GetBits (original, quarter);
            std::vector<uint8_t>  got        = GetBits (captured, quarter);

            if (!fromSource.empty() && !IsRotationOf (got, fromSource))
            {
                differ.push_back (quarter);
                log += std::format ("quarter {}: source {} bits, capture {} bits\n", quarter, fromSource.size(), got.size());
            }
        }

        {
            std::vector<Byte>   fromSource;
            std::vector<Byte>   got;
            SectorDecodeReport  sourceReport;
            SectorDecodeReport  captureReport;

            AssertSucceeded (VolumeImage::Load (source, "source.woz", fromSource, sourceReport));
            AssertSucceeded (VolumeImage::Load (result.woz, "capture.woz", got, captureReport));

            Assert::IsTrue (fromSource == got, L"The capture decodes to the source's sectors");
            Assert::AreEqual (sourceReport.GetUnrecoveredCount(), captureReport.GetUnrecoveredCount(), L"and has every sector the source has");
        }

        log += std::format ("{} reads, {} streams, {} weak, {} unstable, {} positions differ in bits\n", result.reads, result.streams.size(), result.weak.size(), result.unstable.size(), differ.size());
        Logger::WriteMessage (log.c_str());

        outResult = std::move (result);

        return differ;
    }


    //  The saved reads of a DOS 3.2.1 master a real //c captured, in
    //  Downloads. They have Apple's software, so they aren't committed; the
    //  test fails on a machine without them.
    static std::vector<Byte>  LoadDos321Reads()
    {
        char                 * profile = nullptr;
        size_t                 length  = 0;
        std::filesystem::path  path;
        std::vector<Byte>      file;



        if (_dupenv_s (&profile, &length, "USERPROFILE") == 0 && profile != nullptr)
        {
            path = std::filesystem::path (profile) / L"Downloads" / L"Casso Full Send" / L"DOS 3.2.1 Master (13-sector).reads";
        }

        free (profile);

        {
            std::ifstream  in (path, std::ios::binary);

            file.assign (std::istreambuf_iterator<char> (in), std::istreambuf_iterator<char>());
        }

        Assert::IsFalse (file.empty(), (L"The saved reads are at " + path.wstring()).c_str());

        return file;
    }


    //  A DOS 3.2.1 master's saved reads, with each plain track's cut to its
    //  whole reads, as in a new capture, make an image with every sector of
    //  the disk from about a fifth of the reads. The track that isn't
    //  plain, 20, has an address field of an earlier format before sector 0.
    TEST_METHOD (Dos321SavedReads_PlainTracksFromThreeReads_HaveEverySector)
    {
        static constexpr int     kTracks     = 35;
        static constexpr size_t  kSavedReads = 625;
        static constexpr size_t  kMostReads  = 121;

        FixtureProvider                          fixtures;
        std::vector<Byte>                        disk;
        std::vector<Byte>                        sectors;
        std::vector<CassoLinkCapture::Position>  positions;
        CassoLinkCapture::Result                 result;
        SectorDecodeReport                       report;
        std::string                              log;
        size_t                                   saved = 0;
        size_t                                   reads = 0;



        AssertSucceeded (fixtures.OpenFixture ("CiderPress/dos32/3.2.1-master.d13", disk));
        AssertSucceeded (CassoLinkCapture::ParseReads (LoadDos321Reads(), positions));
        Assert::AreEqual ((size_t) kTracks, positions.size(), L"A position a track");

        for (CassoLinkCapture::Position & position : positions)
        {
            saved += position.reads.size();

            if (CassoLinkCapture::IsPlainTrack (position))
            {
                position.reads.resize  (CassoLinkCapture::kWholeReads);
                position.delays.resize (CassoLinkCapture::kWholeReads);
            }
            else
            {
                log += std::format ("track {} isn't plain: {} reads\n", position.position / 4, position.reads.size());
            }

            reads += position.reads.size();
        }

        Logger::WriteMessage ((log + std::format ("{} saved reads, {} with plain tracks cut\n", saved, reads)).c_str());

        AssertSucceeded (CassoLinkCapture::BuildWoz (positions, (kTracks - 1) * 4, "2026-12-21T00:00:00Z", 2, result));
        AssertSucceeded (VolumeImage::Load (result.woz, "capture.woz", sectors, report));

        Assert::AreEqual (kSavedReads, saved, L"The capture's reads");
        Assert::AreEqual (0, report.GetUnrecoveredCount(), L"Every sector decodes");
        Assert::IsTrue   (sectors == disk, L"To the disk's bytes");
        Assert::IsTrue   (reads <= kMostReads, std::format (L"{} reads", reads).c_str());
    }


    //  The captures run in Release only. Unoptimized, they take most of an
    //  hour, and the capture code is the same in both builds.
#ifdef NDEBUG

    //  A ][+ with the 13-sector boot ROM on its Disk II card.
    static HRESULT  BuildThirteenFromFixtures (const std::string & machineId, BootCheck::Built & outBuilt, std::string & outError)
    {
        std::string                   suffix  = BootCheck::kThirteen;
        std::shared_ptr<TestMachine>  machine;



        if (!machineId.ends_with (suffix))
        {
            return E_FAIL;
        }

        machine = std::make_shared<TestMachine> (machineId.substr (0, machineId.size() - suffix.size()), [] (MachineConfig & config)
        {
            FixtureProvider  fixtures;

            for (SlotConfig & slot : config.slots)
            {
                if (slot.slot == BootProbe::kDiskSlot)
                {
                    slot.rom             = BootCheck::kRom13;
                    slot.resolvedRomPath = (fs::path (fixtures.GetRoot()) / BootCheck::kRom13).string();
                }
            }
        });

        outError.clear();

        outBuilt.builder = &machine->GetBuilder();
        outBuilt.host    = machine;

        return S_OK;
    }


    //  A 13-sector disk's tracks are plain, so each is read kWholeReads times
    //  and no more, and the capture boots.
    TEST_METHOD (Dos32Master_IsCapturedTrackForTrack)
    {
        static constexpr int  kTracks = 35;

        CassoLinkCapture::Result   result;
        BootReport                 report;
        std::string                machine;
        std::vector<std::string>   missing;
        std::vector<int>           differ = CaptureAndCompare ("CiderPress/woz/dos32master_2.woz", result);



        Assert::IsTrue   (differ.size() <= (size_t) kTracks, L"At most each whole track differs, by a sync bit");
        Assert::AreEqual (kTracks * CassoLinkCapture::kWholeReads, (int) result.reads, L"Each track is read as a plain one");

        AssertSucceeded (BootCheck::Run (result.woz, DiskFormat::Woz, "Apple ][+", {}, BuildThirteenFromFixtures, report, machine, missing));
        Assert::IsTrue (report.verdict == BootVerdict::Booted, TextEncoding::NarrowToWide (report.reason).c_str());
    }


    TEST_METHOD (RdosGame_IsCapturedTrackForTrack)
    {
        CassoLinkCapture::Result  result;
        std::vector<int>          differ = CaptureAndCompare ("CiderPress/rdos/rdos3-rss-save.woz", result);



        Assert::IsTrue (differ.size() <= 35, L"At most each whole track differs, by a sync bit");
    }


    static HRESULT  BuildFromFixtures (const std::string & machineId, BootCheck::Built & outBuilt, std::string & outError)
    {
        std::shared_ptr<TestMachine>  machine = std::make_shared<TestMachine> (machineId);



        outError.clear();

        outBuilt.builder = &machine->GetBuilder();
        outBuilt.host    = machine;

        return S_OK;
    }

    //  A copy-protected disk captured raw on an emulated //c: returns how
    //  many of its whole tracks with data are in the capture and how many
    //  it has, and the capture's boot verdict. Its sectors aren't compared,
    //  as its tracks aren't standard.
    //  With a seed, each request is delayed (DelayedByteStream), so the reads
    //  start at other angles.
    static void  CaptureGame (const wchar_t * name, uint32_t seed, int & outFound, int & outTracks, BootVerdict & outVerdict)
    {
        std::vector<Byte>          source  = GuestSession::FindGameImage (name);
        std::vector<Byte>          module;
        DiskImage                  original;
        DiskImage                  captured;
        CassoLinkCapture::Result   result;
        BootReport                 report;
        std::string                machine;
        std::vector<std::string>   missing;



        outFound  = 0;
        outTracks = 0;

        Assert::IsFalse (source.empty(), (std::wstring (name) + L" is in the game images").c_str());

        ProgramRig  rig (std::vector<Byte> (143360, 0));

        if (seed != 0)
        {
            rig.host = std::make_unique<CassoLinkHost> (std::make_shared<DelayedByteStream> (rig.machine, rig.stream, seed), rig.folder, [] () { return std::array<Byte, 4> {}; });
        }

        AssertSucceeded (rig.machine.GetDiskStore().MountFromBytes (ProgramRig::kSlot, 0, "", DiskFormat::Woz, source));
        AssertSucceeded (WozLoader::Load (source, original));
        AssertSucceeded (LinkProgram::BuildCaptureModule (module));
        AssertSucceeded (CassoLinkCapture::Capture (*rig.host, 1, module, "2026-11-17T00:00:00Z", {}, result));
        AssertSucceeded (WozLoader::Load (result.woz, captured));


        for (int quarter = 0; quarter <= CassoLinkCapture::kLastPosition; quarter += 4)
        {
            std::vector<uint8_t>  fromSource = GetBits (original, quarter);
            std::vector<uint8_t>  got        = GetBits (captured, quarter);
            bool                  hasData    = !fromSource.empty();

            outTracks += hasData ? 1 : 0;
            outFound  += (hasData && !got.empty()) ? 1 : 0;

            if (hasData && !got.empty() && !IsRotationOf (got, fromSource))
            {
                Logger::WriteMessage (std::format ("  track {}: source {} bits, capture {} bits, not a rotation\n", quarter / 4, fromSource.size(), got.size()).c_str());
            }
        }

        AssertSucceeded (BootCheck::Run (result.woz, DiskFormat::Woz, "Apple //e enhanced", {}, BuildFromFixtures, report, machine, missing));

        outVerdict = report.verdict;

        Logger::WriteMessage (std::format ("{} (seed {}): {} of {} whole tracks captured, {} weak, {} unstable, {} reads; boot {}\n", TextEncoding::WideToUtf8 (name), seed, outFound, outTracks,
                                           result.weak.size(), result.unstable.size(), result.reads, BootProbe::GetVerdictName (outVerdict)).c_str());
    }


    //  A copy-protected disk captured, every whole track with data in the
    //  capture, and the capture booted, as the disk is (SC-055).
    static void  AssertCapturedAndBoots (const wchar_t * name, uint32_t seed = 0)
    {
        int           found   = 0;
        int           tracks  = 0;
        BootVerdict   verdict = BootVerdict::Unclear;
        std::wstring  label   = std::format (L"{} (seed {})", name, seed);



        CaptureGame (name, seed, found, tracks, verdict);

        Assert::AreEqual (tracks, found, (label + L": every whole track with data is in the capture").c_str());
        Assert::IsTrue   (verdict == BootVerdict::Booted, (label + L": the capture boots").c_str());
    }


    TEST_METHOD (CopyProtectedDisks_AreCapturedTrackForTrack_AndBoot)
    {
        AssertCapturedAndBoots (L"HardHatMack.woz");
        AssertCapturedAndBoots (L"AppleStellarInvaders.woz");
    }


    //  Choplifter's tracks are 4-and-4 bytes with no sync bytes and long
    //  stretches with no flux, which the drive reads as random bits, so each
    //  revolution is a different count of bytes.
    TEST_METHOD (Choplifter_TracksWithNoFlux_AreCaptured_AndBoot)
    {
        AssertCapturedAndBoots (L"Choplifter.woz");
    }


    //  Choplifter's track 0 has stretches with no flux, whose length in a
    //  capture is an estimate, so the drive can't be timed across them. Its
    //  first tracks are captured as long as the disk's to within kSpread,
    //  and the capture has no revolution.
    TEST_METHOD (Choplifter_TracksWithNoFlux_AreCapturedAtTheirLength)
    {
        static constexpr int     kLastTrack = 1;
        static constexpr double  kSpread    = 0.03;

        std::vector<Byte>          source = GuestSession::FindGameImage (L"Choplifter.woz");
        std::vector<Byte>          module;
        DiskImage                  original;
        DiskImage                  captured;
        CassoLinkCapture::Result   result;



        Assert::IsFalse (source.empty(), L"Choplifter.woz is in the game images");

        ProgramRig  rig (std::vector<Byte> (143360, 0));

        AssertSucceeded (rig.machine.GetDiskStore().MountFromBytes (ProgramRig::kSlot, 0, "", DiskFormat::Woz, source));
        AssertSucceeded (WozLoader::Load (source, original));
        AssertSucceeded (LinkProgram::BuildCaptureModule (module));
        AssertSucceeded (CassoLinkCapture::Capture (*rig.host, 1, module, "2026-12-19T00:00:00Z", {}, result, kLastTrack));
        AssertSucceeded (WozLoader::Load (result.woz, captured));

        for (int quarter = 0; quarter <= kLastTrack * 4; quarter += 4)
        {
            double  disk = (double) GetBits (original, quarter).size();
            double  got  = (double) GetBits (captured, quarter).size();

            Logger::WriteMessage (std::format ("quarter {}: disk {:.0f} bits, capture {:.0f} bits\n", quarter, disk, got).c_str());
            Assert::IsTrue (std::abs (got - disk) <= kSpread * disk, std::format (L"Track {} is as long as the disk's", quarter / 4).c_str());
        }

        Logger::WriteMessage (std::format ("revolution {:.0f} cycles\n", result.revolutionCycles).c_str());
        Assert::IsTrue (result.revolutionCycles == 0.0, L"The drive isn't timed across a stretch with no flux");
    }


    //  Choplifter with track 0 made a clean track of bytes with no address
    //  fields, and that stream at the half track after it too, as a track
    //  written wide is, or one arc of a spiral that the whole track's head
    //  also reads: the half track is read kWholeReads times, not once, and
    //  has a stream apart from track 0's in the capture.
    TEST_METHOD (HalfTrack_WithTheWholeTracksStream_IsReadAgain_AndHasAStream)
    {
        static constexpr int     kLastTrack  = 1;
        static constexpr int     kHalfTrack  = 2;
        static constexpr size_t  kSyncBytes  = 64;
        static constexpr size_t  kDataBytes  = 6200;
        static constexpr size_t  kSyncBits   = 10;
        static constexpr Byte    kValues[]   = { 0x96, 0x97, 0x9A, 0x9B, 0x9D, 0x9E, 0x9F, 0xA6, 0xA7, 0xAB, 0xAC, 0xAD, 0xAE, 0xAF, 0xB2, 0xB3 };

        std::vector<Byte>          source = GuestSession::FindGameImage (L"Choplifter.woz");
        std::vector<Byte>          edited;
        std::vector<Byte>          module;
        std::vector<uint8_t>       bits;
        DiskImage                  disk;
        DiskImage                  captured;
        CassoLinkCapture::Result   result;
        uint32_t                   seed   = 12345;
        size_t                     reads  = 0;
        int                        slot   = 0;



        Assert::IsFalse (source.empty(), L"Choplifter.woz is in the game images");
        AssertSucceeded (WozLoader::Load (source, disk));

        for (size_t each = 0; each < kSyncBytes + kDataBytes; each++)
        {
            Byte    value = each < kSyncBytes ? (Byte) 0xFF : kValues[(seed = seed * 1664525u + 1013904223u) >> 28];
            size_t  count = each < kSyncBytes ? kSyncBits : 8;

            for (size_t bit = 0; bit < count; bit++)
            {
                bits.push_back (bit < 8 ? (uint8_t) ((value >> (7 - bit)) & 1) : (uint8_t) 0);
            }
        }

        slot = disk.ResolveQuarterTrack (0);
        disk.ResizeTrack (slot, bits.size());

        {
            std::vector<Byte> &  packed = disk.GetTrackBitsForWrite (slot);

            std::fill (packed.begin(), packed.end(), (Byte) 0);

            for (size_t bit = 0; bit < bits.size(); bit++)
            {
                packed[bit / 8] |= (Byte) (bits[bit] << (7 - bit % 8));
            }
        }

        disk.SetQuarterTrackSlot (1, slot);
        disk.SetQuarterTrackSlot (kHalfTrack, slot);
        AssertSucceeded (WozLoader::Serialize (disk, edited));

        ProgramRig  rig (std::vector<Byte> (143360, 0));

        AssertSucceeded (rig.machine.GetDiskStore().MountFromBytes (ProgramRig::kSlot, 0, "", DiskFormat::Woz, edited));
        AssertSucceeded (LinkProgram::BuildCaptureModule (module));
        AssertSucceeded (CassoLinkCapture::Capture (*rig.host, 1, module, "2026-12-19T00:00:00Z", {}, result, kLastTrack));
        AssertSucceeded (WozLoader::Load (result.woz, captured));

        for (const CassoLinkCapture::Position & position : result.positions)
        {
            reads = position.position == kHalfTrack ? position.reads.size() : reads;
        }

        Logger::WriteMessage (std::format ("half track: {} reads, slot {}; track 0: slot {}\n", reads, captured.ResolveQuarterTrack (kHalfTrack), captured.ResolveQuarterTrack (0)).c_str());

        Assert::IsTrue (reads >= (size_t) CassoLinkCapture::kWholeReads,                               L"The half track is read as often as a whole track");
        Assert::IsTrue (captured.ResolveQuarterTrack (kHalfTrack) >= 0,                                L"and has a stream");
        Assert::IsTrue (captured.ResolveQuarterTrack (kHalfTrack) != captured.ResolveQuarterTrack (0), L"apart from track 0's");
    }


    //  The reads of a track of `count` bytes with no zero bits between them,
    //  the second begun s_kSelfSyncCycles after the marker passed, as a read
    //  that waited on the track's marker is: a turn of 32 cycles a byte.
    static CassoLinkCapture::Position  MakeTimedTrack (size_t count)
    {
        static constexpr size_t  kMarkerAt     = 100;
        static constexpr size_t  kMarkerBytes  = 3;
        static constexpr size_t  kDelayBytes   = 802;      // s_kSelfSyncCycles at 32 cycles a byte
        static constexpr size_t  kReadBytes    = 14000;
        static constexpr size_t  kThirdAt      = 3000;
        static constexpr Byte    kValues[]     = { 0x96, 0x97, 0x9A, 0x9B, 0x9D, 0x9E, 0x9F, 0xA6, 0xA7, 0xAB, 0xAC, 0xAD, 0xAE, 0xAF, 0xB2, 0xB3 };

        CassoLinkCapture::Position  position;
        std::vector<Byte>           track;
        uint32_t                    seed     = 12345;
        size_t                      starts[] = { 0, kMarkerAt + kMarkerBytes + kDelayBytes, kThirdAt };



        for (size_t each = 0; each < count; each++)
        {
            seed = seed * 1664525u + 1013904223u;
            track.push_back (kValues[(seed >> 28) % std::size (kValues)]);
        }

        track[kMarkerAt]     = 0xD5;
        track[kMarkerAt + 1] = 0xAA;
        track[kMarkerAt + 2] = 0xB5;

        for (size_t start : starts)
        {
            std::vector<Byte>  read;

            for (size_t each = 0; each < kReadBytes; each++)
            {
                read.push_back (track[(start + each) % count]);
            }

            position.reads.push_back (read);
        }

        position.position   = 0;
        position.delays     = { 0, 1, 0 };
        position.syncFrom   = 0;
        position.syncMarker = { 0xD5, 0xAA, 0xB5 };

        return position;
    }


    //  The capture's revolution is the timing of a track read at a 300 rpm
    //  drive's turn. A timing 8% longer, more than a drive's speed is off
    //  by, isn't used: the stream's length is wrong, not the drive.
    TEST_METHOD (ARevolution_FarFromADrivesTurn_IsNotTheDrivesTiming)
    {
        static constexpr size_t  kTurnBytes = 6375;     // 204,000 cycles
        static constexpr size_t  kLongBytes = 6875;     // 220,000 cycles

        CassoLinkCapture::Result  usual;
        CassoLinkCapture::Result  longer;



        AssertSucceeded (CassoLinkCapture::BuildWoz ({ MakeTimedTrack (kTurnBytes) }, 0, "2026-12-21T00:00:00Z", 1, usual));
        AssertSucceeded (CassoLinkCapture::BuildWoz ({ MakeTimedTrack (kLongBytes) }, 0, "2026-12-21T00:00:00Z", 1, longer));

        Logger::WriteMessage (std::format ("revolution {:.0f} and {:.0f} cycles\n", usual.revolutionCycles, longer.revolutionCycles).c_str());

        Assert::IsTrue (usual.revolutionCycles > 0.0,   L"A turn of a drive's length is the revolution");
        Assert::IsTrue (longer.revolutionCycles == 0.0, L"A turn 8% longer isn't");
    }


    //  The emulated drive's track at a quarter-track position, a bit to a byte.
    static std::vector<uint8_t>  ReadDriveBits (ProgramRig & rig, int quarter)
    {
        DiskImage             * image = rig.machine.GetDiskStore().GetImage (ProgramRig::kSlot, 0);
        int                     slot  = image->ResolveQuarterTrack (quarter);
        std::vector<uint8_t>    bits;



        for (size_t at = 0; slot >= 0 && at < image->GetTrackBitCount (slot); at++)
        {
            bits.push_back (image->ReadBit (slot, at));
        }

        return bits;
    }


    //  The first bit `bits` starts at in `track`, which repeats, or -1.
    static ptrdiff_t  FindInTrack (const std::vector<uint8_t> & bits, const std::vector<uint8_t> & track)
    {
        size_t  n = track.size();



        for (size_t start = 0; start < n; start++)
        {
            size_t  at = 0;

            while (at < bits.size() && track[(start + at) % n] == bits[at])
            {
                at++;
            }

            if (at == bits.size())
            {
                return (ptrdiff_t) start;
            }
        }

        return -1;
    }


    //  Choplifter written raw over the link to a blank emulated disk, as a
    //  write from Casso Explorer is: each arc of its spiral is on the disk at
    //  its half track, at its angle from the arc before to within a few
    //  cells, and the written disk boots.
    TEST_METHOD (Choplifter_Spiral_IsWrittenAtItsAngles_AndBoots)
    {
        static constexpr size_t  kWindowAt  = 4000;
        static constexpr size_t  kWindow    = 256;
        static constexpr double  kTolerance = 16.0;

        struct Written
        {
            int                     position = 0;
            size_t                  start    = 0;
            size_t                  turn     = 0;
            std::vector<uint8_t>    window;
        };

        std::vector<Byte>          source = GuestSession::FindGameImage (L"Choplifter.woz");
        std::vector<Byte>          module;
        std::vector<Byte>          saved;
        std::vector<RawWriteTrack> tracks;
        std::vector<RawWriteSkip>  skipped;
        std::vector<Written>       spiral;
        RawWriteFit                fit;
        RawWritePass               pass;
        RawWriteStream             before;
        RawWriteFit                fitBefore;
        RawWriteStream             whole;
        RawWriteFit                fitWhole;
        CassoLinkStatus            status;
        BootReport                 report;
        std::string                machine;
        std::vector<std::string>   missing;
        const RawWriteArcPlan    * piece    = nullptr;
        int                        tooLong  = -1;
        int                        beforeAt = -1;
        int                        wholeAt  = -1;
        int                        linedUp  = 0;
        int                        missed   = 0;
        size_t                     turn     = 0;
        double                     worst    = 0.0;



        Assert::IsFalse (source.empty(), L"Choplifter.woz is in the game images");

        ProgramRig  rig (std::vector<Byte> (143360, 0));

        //  The program waits by counting cycles, so the drive turns at the
        //  nominal cell.
        rig.machine.GetRefs().diskController->SetDriveLag (false);

        AssertSucceeded (RawWriteStream::GetImageTracks (source, tracks, skipped, tooLong));
        AssertSucceeded (LinkProgram::BuildRawWriteModule (module));
        AssertSucceeded (rig.host->EnsureModule (module));

        turn = ReadDriveBits (rig, 0).size();

        for (RawWriteTrack & track : tracks)
        {
            bool  aligned = false;

            if (track.plan != nullptr)
            {
                aligned = pass.TryBuildLinedUp (piece, whole, fitWhole, wholeAt, *track.plan, turn);
                Assert::IsTrue (aligned || pass.Build (*track.plan, turn), L"The plan fits a pass");
                Logger::WriteMessage ((RawWriteArcs::DescribePlan (*track.plan) + pass.DescribePiece (*track.plan, aligned) + "\n").c_str());

                AssertSucceeded (rig.host->WriteRawPass (1, pass, {}, status));
                Assert::AreEqual ((Byte) 0, status.error);

                linedUp += aligned ? 1 : 0;
                missed  += aligned && status.done == RawWritePass::kMarkerMissed ? 1 : 0;
                piece    = track.plan->pieces > 1 ? track.plan.get() : nullptr;

                for (const RawWriteArcPlan::Arc & arc : track.plan->arcs)
                {
                    std::vector<uint8_t>  bits;

                    arc.stream.ToBits (bits);

                    size_t                at = kWindowAt;

                    //  A window found once in the arc, past any bytes it repeats.
                    while (at + kWindow <= bits.size()
                           && (std::search (bits.begin() + (ptrdiff_t) at + 1, bits.end(), bits.begin() + (ptrdiff_t) at, bits.begin() + (ptrdiff_t) (at + kWindow)) != bits.end()
                               || std::search (bits.begin(), bits.end(), bits.begin() + (ptrdiff_t) at, bits.begin() + (ptrdiff_t) (at + kWindow)) != bits.begin() + (ptrdiff_t) at))
                    {
                        at += kWindow;
                    }

                    if (track.plan->pieces > 1 && at + kWindow <= bits.size())
                    {
                        spiral.push_back ({ arc.position, arc.start + at, track.plan->turn, std::vector<uint8_t> (bits.begin() + (ptrdiff_t) at, bits.begin() + (ptrdiff_t) (at + kWindow)) });
                    }
                }

                beforeAt = std::ranges::find (track.plan->positions, beforeAt) != track.plan->positions.end() ? -1 : beforeAt;
                wholeAt  = std::ranges::find (track.plan->positions, wholeAt)  != track.plan->positions.end() ? -1 : wholeAt;
                continue;
            }

            track.stream.FitToTurn (turn, fit);

            aligned = track.position % RawWritePass::kEvenPositions == 0
                      && beforeAt >= 0
                      && std::abs (track.position - beforeAt) <= RawWritePass::kMarkerReach
                      && pass.TryBuildAligned (before, fitBefore, beforeAt, track.stream, fit, track.position, turn);

            if (aligned)
            {
                AssertSucceeded (rig.host->WriteRawPass (1, pass, {}, status));
            }
            else
            {
                AssertSucceeded (rig.host->WriteRawTrack (1, (Byte) track.position, track.stream, {}, status));
            }

            Assert::AreEqual ((Byte) 0, status.error);

            if (track.position % RawWritePass::kEvenPositions == 0)
            {
                before    = track.stream;
                fitBefore = fit;
                beforeAt  = track.position;
            }

            if (track.position % DiskImage::kQuarterTracksPerWholeTrack == 0 && !track.isErase)
            {
                whole    = track.stream;
                fitWhole = fit;
                wholeAt  = track.position;
            }

            piece = nullptr;
        }

        Assert::IsTrue (spiral.size() > 1, L"The image has a spiral");

        //  Each arc's window, found on the disk, and its angle from the
        //  window of the arc before, against the plan's.
        for (size_t i = 1; i < spiral.size(); i++)
        {
            ptrdiff_t  at      = FindInTrack (spiral[i].window,     ReadDriveBits (rig, spiral[i].position));
            ptrdiff_t  atFirst = FindInTrack (spiral[i - 1].window, ReadDriveBits (rig, spiral[i - 1].position));
            double     planned = 0.0;
            double     onDisk  = 0.0;
            double     apart   = 0.0;

            Assert::IsTrue (at >= 0 && atFirst >= 0, std::format (L"The arcs at {} and {} are on the disk", spiral[i - 1].position, spiral[i].position).c_str());

            planned = std::fmod (std::fmod ((double) spiral[i].start - (double) spiral[i - 1].start, (double) spiral[i].turn) + (double) spiral[i].turn, (double) spiral[i].turn) / (double) spiral[i].turn * (double) turn;
            onDisk  = (double) (((size_t) at + turn - (size_t) atFirst) % turn);
            apart   = std::fmod (onDisk - planned + 1.5 * (double) turn, (double) turn) - 0.5 * (double) turn;
            worst   = std::max (worst, std::abs (apart));

            Logger::WriteMessage (std::format ("Arc at track {} is {:.0f} cells after the one before, {:.1f} planned: {:+.1f}\n", spiral[i].position / 4.0, onDisk, planned, apart).c_str());
        }

        AssertSucceeded (WozLoader::Serialize (*rig.machine.GetDiskStore().GetImage (ProgramRig::kSlot, 0), saved));
        AssertSucceeded (BootCheck::Run (saved, DiskFormat::Woz, "Apple //e enhanced", {}, BuildFromFixtures, report, machine, missing));

        Logger::WriteMessage (std::format ("{} arcs, {} pieces lined up, {} markers missed, worst {:.1f} cells; boot {}\n", spiral.size(), linedUp, missed, worst, BootProbe::GetVerdictName (report.verdict)).c_str());

        Assert::AreEqual (0, missed, L"Every marker was found");
        Assert::IsTrue (worst <= kTolerance, L"Every arc is at its angle from the one before");
        Assert::IsTrue (report.verdict == BootVerdict::Booted, L"The written disk boots");
    }


    //  Rocky's Boots' track 34 has a sector whose data field has E7 bytes
    //  followed by one or two zero bits, which the protection times.
    TEST_METHOD (RockysBoots_TimingBits_AreCaptured_AndBoot)
    {
        AssertCapturedAndBoots (L"RockysBoots.woz");
    }


    //  A read starts wherever the disk is when its request arrives. These
    //  seeds start the reads at angles where Rocky's Boots' timing bits came
    //  out a bit off, and where Apple Stellar Invaders' tracks, whose every
    //  address field is followed by a stretch with no flux, lost a sector or
    //  the whole track.
    TEST_METHOD (ProtectedDisks_ReadFromOtherAngles_AreCaptured_AndBoot)
    {
        static constexpr uint32_t  kRockysBootsSeeds[] = { 12, 31, 37 };
        static constexpr uint32_t  kInvadersSeeds[]    = { 14, 34, 41 };



        for (uint32_t seed : kRockysBootsSeeds)
        {
            AssertCapturedAndBoots (L"RockysBoots.woz", seed);
        }

        for (uint32_t seed : kInvadersSeeds)
        {
            AssertCapturedAndBoots (L"AppleStellarInvaders.woz", seed);
        }
    }


    //  The control for the captures: each source image passes the boot check
    //  the captures are held to.
    TEST_METHOD (TheSourceImages_PassTheBootCheck)
    {
        static constexpr const wchar_t *  kNames[] =
        {
            L"HardHatMack.woz",
            L"AppleStellarInvaders.woz",
            L"Choplifter.woz",
            L"RockysBoots.woz",
            L"Karateka.woz",
            L"LodeRunner.woz",
            L"The Print Shop Color side A.woz",
            L"Where in the World is Carmen Sandiego side A.woz",
        };



        for (const wchar_t * name : kNames)
        {
            std::vector<Byte>          source = GuestSession::FindGameImage (name);
            BootReport                 report;
            std::string                machine;
            std::vector<std::string>   missing;

            Assert::IsFalse (source.empty(), (std::wstring (name) + L" is in the game images").c_str());
            AssertSucceeded (BootCheck::Run (source, DiskFormat::Woz, "Apple //e enhanced", {}, BuildFromFixtures, report, machine, missing));
            Logger::WriteMessage (std::format ("{}: boot {}\n", TextEncoding::WideToUtf8 (name), BootProbe::GetVerdictName (report.verdict)).c_str());
            Assert::IsTrue (report.verdict == BootVerdict::Booted, (std::wstring (name) + L": the source boots").c_str());
        }
    }


    //  Karateka, Lode Runner, The Print Shop, and Carmen Sandiego, each
    //  captured from the angle the read starts at with no delay.
    TEST_METHOD (MoreProtectedDisks_AreCaptured_AndBoot)
    {
        AssertCapturedAndBoots (L"Karateka.woz");
        AssertCapturedAndBoots (L"LodeRunner.woz");
        AssertCapturedAndBoots (L"The Print Shop Color side A.woz");
        AssertCapturedAndBoots (L"Where in the World is Carmen Sandiego side A.woz");
    }


    //  Karateka's track 0 is 4-and-4 data whose timing bytes are followed by
    //  zero bits; with 12 reads, these seeds timed a few of them wrong. Lode
    //  Runner's track 27 has stretches with no flux, and from these angles
    //  its first reads didn't align.
    TEST_METHOD (KaratekaAndLodeRunner_ReadFromOtherAngles_AreCaptured_AndBoot)
    {
        static constexpr uint32_t  kKaratekaSeeds[]   = { 108, 116 };
        static constexpr uint32_t  kLodeRunnerSeeds[] = { 101, 124 };



        for (uint32_t seed : kKaratekaSeeds)
        {
            AssertCapturedAndBoots (L"Karateka.woz", seed);
        }

        for (uint32_t seed : kLodeRunnerSeeds)
        {
            AssertCapturedAndBoots (L"LodeRunner.woz", seed);
        }
    }


    //  The WOZ in CASSO_CAPTURE_WOZ, such as a raw write's copy of Lode
    //  Runner, captured from the angles of Lode Runner's seeds and from the
    //  first, and booted. A raw write's copy has erased whole tracks, which
    //  aren't in the capture, so they aren't counted: run only when
    //  CASSO_CAPTURE_WOZ is set.
    TEST_METHOD (OnDemand_AnImage_ReadFromOtherAngles_IsCaptured_AndBoots)
    {
        static constexpr uint32_t  kSeeds[] = { 0, 101, 124 };

        wchar_t      path[MAX_PATH] = {};
        int          found          = 0;
        int          tracks         = 0;
        BootVerdict  verdict        = BootVerdict::Unclear;



        if (GetEnvironmentVariableW (L"CASSO_CAPTURE_WOZ", path, MAX_PATH) == 0)
        {
            Logger::WriteMessage ("CASSO_CAPTURE_WOZ isn't set; nothing to capture.\n");
            return;
        }

        for (uint32_t seed : kSeeds)
        {
            CaptureGame (path, seed, found, tracks, verdict);

            Assert::IsTrue (verdict == BootVerdict::Booted, std::format (L"{} (seed {}): the capture boots", path, seed).c_str());
        }
    }


    //  The address an instruction at `pc` reads or writes, for the absolute,
    //  absolute indexed and (zp),Y modes, or 0 for any other mode.
    static Word  GetOperandAddress (MemoryBus & bus, const EmuCpu & cpu, Word pc)
    {
        Byte  op   = bus.ReadByte (pc);
        Word  base = (Word) (bus.ReadByte ((Word) (pc + 1)) | (bus.ReadByte ((Word) (pc + 2)) << 8));
        Byte  zp   = bus.ReadByte ((Word) (pc + 1));



        switch (op)
        {
            case 0x0D: case 0x2D: case 0x4D: case 0x6D: case 0x8D: case 0xAD: case 0xCD: case 0xED:
            case 0x0C: case 0x2C: case 0x8C: case 0xAC: case 0xCC: case 0xEC: case 0x9C:
            case 0x0E: case 0x2E: case 0x4E: case 0x6E: case 0x8E: case 0xAE: case 0xCE: case 0xEE:
                return base;

            case 0x1D: case 0x3D: case 0x5D: case 0x7D: case 0x9D: case 0xBD: case 0xDD: case 0xFD:
            case 0x3C: case 0xBC: case 0x1E: case 0x3E: case 0x5E: case 0x7E: case 0xDE: case 0xFE: case 0x9E:
                return (Word) (base + cpu.GetX());

            case 0x19: case 0x39: case 0x59: case 0x79: case 0x99: case 0xB9: case 0xD9: case 0xF9: case 0xBE:
                return (Word) (base + cpu.GetY());

            case 0x11: case 0x31: case 0x51: case 0x71: case 0x91: case 0xB1: case 0xD1: case 0xF1:
                return (Word) ((bus.ReadByte (zp) | (bus.ReadByte ((Byte) (zp + 1)) << 8)) + cpu.GetY());

            case 0x01: case 0x21: case 0x41: case 0x61: case 0x81: case 0xA1: case 0xC1: case 0xE1:
                return (Word) (bus.ReadByte ((Byte) (zp + cpu.GetX())) | (bus.ReadByte ((Byte) (zp + cpu.GetX() + 1)) << 8));

            case 0x12: case 0x32: case 0x52: case 0x72: case 0x92: case 0xB2: case 0xD2: case 0xF2:
                return (Word) (bus.ReadByte (zp) | (bus.ReadByte ((Byte) (zp + 1)) << 8));

            default:
                return 0;
        }
    }


    //  The disk image in CASSO_TRACE_WOZ booted for kBudget cycles on the
    //  machine in CASSO_TRACE_MACHINE, a //e when it isn't set, with a log of
    //  the drive's use written to CASSO_TRACE_DIR\trace.txt: each head move
    //  and phase change, the motor, and for each stop of the head its time
    //  there, the disk's angle, and the first bytes read. The SUMMARY line
    //  has the head's arrivals at track 0, which a disk that reboots repeats,
    //  and the text screen's first byte. Run only when the first two are set.
    TEST_METHOD (OnDemand_AnImage_LoaderDriveTrace_IsLogged)
    {
        static constexpr uint64_t  kBudget   = 60'000'000;
        static constexpr size_t    kKeep     = 16;

        struct Stop
        {
            int                qt          = 0;
            uint64_t           arrived     = 0;
            uint64_t           firstRead   = 0;
            uint64_t           firstValid  = 0;
            double             angleRead   = -1.0;
            size_t             bits        = 0;
            uint64_t           reads       = 0;
            Byte               phasesRead  = 0;
            std::vector<Byte>  bytes;
        };

        wchar_t            image[MAX_PATH]  = {};
        wchar_t            folder[MAX_PATH] = {};
        char               model[64]        = "Apple2e";
        int                recalibrations   = 0;
        std::vector<Byte>  bytes;
        Stop               stop;
        Byte               phases           = 0;
        bool               q7               = false;
        bool               motor            = false;



        if (GetEnvironmentVariableW (L"CASSO_TRACE_WOZ", image, MAX_PATH) == 0 || GetEnvironmentVariableW (L"CASSO_TRACE_DIR", folder, MAX_PATH) == 0)
        {
            Logger::WriteMessage ("CASSO_TRACE_WOZ or CASSO_TRACE_DIR isn't set; nothing to trace.\n");
            return;
        }

        {
            std::ifstream  in (image, std::ios::binary);

            bytes.assign (std::istreambuf_iterator<char> (in), std::istreambuf_iterator<char>());
        }

        Assert::IsFalse (bytes.empty(), L"The image file has bytes");

        GetEnvironmentVariableA ("CASSO_TRACE_MACHINE", model, sizeof (model));

        TestMachine        machine (model);
        Disk2Controller  & disk = *machine.GetRefs().diskController;
        EmuCpu           & cpu  = *machine.GetCpu();
        MemoryBus        & bus  = machine.GetMemoryBus();
        std::ofstream      log  (std::filesystem::path (folder) / L"trace.txt", std::ios::binary | std::ios::trunc);

        machine.PowerCycle();
        AssertSucceeded (machine.GetDiskStore().MountFromBytes (6, 0, std::filesystem::path (image).string(), DiskFormat::Woz, bytes));
        GuestSession::StartFromPowerOn (machine);

        auto  closeStop = [&] (uint64_t now)
        {
            std::string  text;



            for (Byte b : stop.bytes)
            {
                text += std::format ("{:02X} ", b);
            }

            log << std::format ("STOP qt={} ({:.2f}) arrived={} stayed={} reads={} firstRead=+{} firstValid=+{} angleAtRead={:.4f} angleAtArrival={:.4f} bits={} phasesAtRead={:04b} bytes={}\n",
                stop.qt, stop.qt / 4.0, stop.arrived, now - stop.arrived, stop.reads,
                stop.reads != 0 ? stop.firstRead - stop.arrived : 0, stop.firstValid != 0 ? stop.firstValid - stop.arrived : 0,
                stop.angleRead,
                stop.bits != 0 ? std::fmod (stop.angleRead - (double) (stop.firstRead - stop.arrived) / 4.0 / (double) stop.bits + 4.0, 1.0) : -1.0,
                stop.bits, stop.phasesRead, text);
        };

        stop.qt = disk.GetQuarterTrack();

        while (cpu.GetTotalCycles() < kBudget)
        {
            Word      pc     = cpu.GetPC();
            Byte      op     = bus.ReadByte (pc);
            Word      addr   = GetOperandAddress (bus, cpu, pc);
            int       before = disk.GetQuarterTrack();
            bool      isIo   = (addr & 0xFFF0) == 0xC0E0;
            int       sw     = addr & 0x0F;
            uint64_t  now    = 0;

            machine.StepOne();

            now = cpu.GetTotalCycles();

            if (!isIo)
            {
                sw = -1;
            }

            if (sw >= 0 && sw < 8)
            {
                phases = (sw & 1) != 0 ? (Byte) (phases | (1 << (sw >> 1))) : (Byte) (phases & ~(1 << (sw >> 1)));
                log << std::format ("PHASE {} {} at {} phases={:04b} pc={:04X}\n", sw >> 1, (sw & 1) != 0 ? "on" : "off", now, phases, pc);
            }
            else if (sw == 8 || sw == 9)
            {
                if (motor != (sw == 9))
                {
                    log << std::format ("MOTOR {} at {} pc={:04X}\n", sw == 9 ? "on" : "off", now, pc);
                }

                motor = sw == 9;
            }
            else if (sw == 0x0E || sw == 0x0F)
            {
                q7 = sw == 0x0F;
            }
            else if (sw == 0x0C && !q7)
            {
                Byte  value = op == 0xBD || op == 0xAD || op == 0xB9 || op == 0xB1 ? cpu.GetA() : op == 0xAE || op == 0xBE ? cpu.GetX() : op == 0xAC || op == 0xBC ? cpu.GetY() : 0;



                if (stop.reads == 0)
                {
                    stop.firstRead  = now;
                    stop.angleRead  = disk.GetEngine (0).GetAngle();
                    stop.bits       = disk.GetEngine (0).GetCurrentTrackBits();
                    stop.phasesRead = phases;
                }

                stop.reads++;

                if ((value & 0x80) != 0 && stop.bytes.size() < kKeep)
                {
                    stop.firstValid = stop.bytes.empty() ? now : stop.firstValid;
                    stop.bytes.push_back (value);
                }
            }

            if (disk.GetQuarterTrack() != before)
            {
                closeStop (now);
                log << std::format ("MOVE {} -> {} at {} phases={:04b} pc={:04X} op={:02X} {:02X} {:02X} x={:02X} y={:02X}\n", before, disk.GetQuarterTrack(), now, phases, pc,
                                    op, bus.ReadByte ((Word) (pc + 1)), bus.ReadByte ((Word) (pc + 2)), cpu.GetX(), cpu.GetY());
                recalibrations += disk.GetQuarterTrack() == 0 ? 1 : 0;
                stop            = Stop {};
                stop.qt         = disk.GetQuarterTrack();
                stop.arrived    = now;
            }
        }

        closeStop (cpu.GetTotalCycles());
        log << std::format ("END pc={:04X} qt={} motor={}\n", cpu.GetPC(), disk.GetQuarterTrack(), disk.IsMotorOn());
        log << std::format ("SUMMARY machine={} arrivalsAtTrack0={} text0400={:02X}\n", model, recalibrations, bus.ReadByte (0x0400));

        for (int qt = 0; qt <= Disk2Controller::kMaxQuarterTrack; qt++)
        {
            if (disk.GetVisitCount (0, qt) != 0)
            {
                log << std::format ("VISITS qt={} count={}\n", qt, disk.GetVisitCount (0, qt));
            }
        }
    }

#endif
};
