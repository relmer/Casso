#include "Pch.h"

#include "EhmTestHelper.h"

#include "CassoLink/CassoLinkHost.h"
#include "CassoLink/LinkProgram.h"
#include "CassoLink/Session/CassoLinkCapture.h"
#include "CassoLink/Session/FatTrackWrite.h"
#include "CassoLink/Session/RawWriteArcs.h"
#include "CassoLink/Session/RawWritePass.h"
#include "CassoLink/Session/RawWriteStream.h"
#include "Machines/Apple2/Common/Dos33Skeleton.h"
#include "Machines/Apple2/Common/NibbleFormat.h"
#include "Machines/Apple2/Common/WozLoader.h"
#include "Devices/Disk/DiskImage.h"
#include "CassoLink/PlacedProgramRig.h"
#include "CassoLink/ProgramRig.h"
#include "EmulatorLink.h"
#include "MachineLoan.h"
#include "Seams/IByteStreamFactory.h"
#include "FakeDiskFileIo.h"
#include "CassoLink/CassoLinkSession.h"
#include "CassoLink/InMemoryCassoLinkFolder.h"
#include "CassoLink/FullSend/FullSendStatus.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  CaptureProgramScenarioTests
//
//  The capture module on an emulated //c: a track of a 16-sector disk read
//  raw, cut to one revolution, and compared bit for bit with the track the
//  emulated drive reads.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (CaptureProgramScenarioTests)
{
public:

    //  An empty DOS 3.3 disk's sectors, built in memory.
    static std::vector<Byte>  MakeDisk()
    {
        std::vector<Byte>  bytes (NibbleFormat::kImageByteSize, 0);



        AssertSucceeded (Dos33Skeleton::Write (bytes, 254));

        return bytes;
    }

    //  The drive's track at a quarter-track position, one bit to a byte.
    static std::vector<uint8_t>  GetTrackBits (ProgramRig & rig, int quarterTrack)
    {
        DiskImage             * image = rig.machine.GetDiskStore().GetImage (ProgramRig::kSlot, 0);
        int                     slot  = image->ResolveQuarterTrack (quarterTrack);
        std::vector<uint8_t>    bits;



        for (size_t at = 0; at < image->GetTrackBitCount (slot); at++)
        {
            bits.push_back (image->ReadBit (slot, at));
        }

        return bits;
    }


    //  `bits` started at sector 0's address field, or empty with no such field.
    static std::vector<uint8_t>  StartAtSectorZero (const std::vector<uint8_t> & bits)
    {
        static constexpr Byte  kProlog[]   = { 0xD5, 0xAA, 0x96 };
        static constexpr Byte  kSector[]   = { 0xAA, 0xAA };   // 0 in 4 and 4
        static constexpr int   kSectorAt   = 7;                // after the prolog, the volume and the track

        size_t                 n           = bits.size();
        std::vector<uint8_t>   turned;



        auto  readByte = [&bits, n] (size_t start)
        {
            int  value = 0;

            for (size_t bit = 0; bit < 8; bit++)
            {
                value = (value << 1) | bits[(start + bit) % n];
            }

            return (Byte) value;
        };

        for (size_t start = 0; start < n && turned.empty(); start++)
        {
            bool  isFound = true;

            for (size_t at = 0; at < std::size (kProlog) && isFound; at++)
            {
                isFound = readByte (start + at * 8) == kProlog[at];
            }

            for (size_t at = 0; at < std::size (kSector) && isFound; at++)
            {
                isFound = readByte (start + (kSectorAt + at) * 8) == kSector[at];
            }

            if (isFound)
            {
                turned.assign (bits.begin() + (ptrdiff_t) start, bits.end());
                turned.insert (turned.end(), bits.begin(), bits.begin() + (ptrdiff_t) start);
            }
        }

        return turned;
    }


    //  Removes the sync bytes at the end of `ioBits`, and returns their count.
    static int  RemoveSyncBytes (std::vector<uint8_t> & ioBits)
    {
        static constexpr size_t  kOnes      = 8;
        static constexpr size_t  kMostZeros = 3;

        int                      count      = 0;
        bool                     isSync     = true;



        while (isSync)
        {
            size_t  zeros = 0;
            size_t  ones  = 0;

            while (zeros < ioBits.size() && ioBits[ioBits.size() - 1 - zeros] == 0)
            {
                zeros++;
            }

            while (ones < kOnes && zeros + ones < ioBits.size() && ioBits[ioBits.size() - 1 - zeros - ones] == 1)
            {
                ones++;
            }

            isSync = zeros <= kMostZeros && ones == kOnes;

            if (isSync)
            {
                ioBits.resize (ioBits.size() - zeros - ones);
                count++;
            }
        }

        return count;
    }


    //  Whether `captured` is `track` started at some bit, but for the length of
    //  the gap before sector 0. The capture fits that gap to the time it
    //  measures for a turn, which is within a disk byte, 10 cells at most. The
    //  emulated drive also reads about 0.2% slow, up to 13 cells over the
    //  capture's timed delay.
    static bool  IsRotationButForGap (const std::vector<uint8_t> & captured, const std::vector<uint8_t> & track)
    {
        static constexpr ptrdiff_t  kMostCells   = 10 + 13;

        std::vector<uint8_t>        mine         = StartAtSectorZero (captured);
        std::vector<uint8_t>        disk         = StartAtSectorZero (track);
        int                         mySyncs      = RemoveSyncBytes (mine);
        int                         diskSyncs    = RemoveSyncBytes (disk);
        ptrdiff_t                   longer       = (ptrdiff_t) captured.size() - (ptrdiff_t) track.size();



        Logger::WriteMessage (std::format ("{} bits captured of {}, {} sync bytes in the gap of {}\n", captured.size(), track.size(), mySyncs, diskSyncs).c_str());

        return !mine.empty() && mine == disk && mySyncs == diskSyncs && std::abs (longer) <= kMostCells;
    }


    //  Whether `bits` appears in `track`, which repeats, from some bit.
    static bool  IsWithin (const std::vector<uint8_t> & bits, const std::vector<uint8_t> & track)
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
                return true;
            }
        }

        return false;
    }


    //  The image in CASSO_RAW_WRITE_IMAGE, a WOZ, NIB or NB2 file, written
    //  raw over the link track by track, after the drive is timed, as a write
    //  from Casso Explorer is: each track the emulated drive has after is the
    //  image's track's bits, fitted to the drive's turn, whole from the first
    //  byte after the sync bytes the end of the write overlaps. With
    //  CASSO_RAW_WRITE_OUT set, the drive's disk is saved there as a WOZ.
    TEST_METHOD (OnDemand_ARawImage_IsWrittenTrackForTrack_OverTheLink)
    {
        ProgramRig                          rig (MakeDisk());
        std::vector<Byte>                   module;
        std::vector<Byte>                   file;
        std::vector<RawWriteTrack>          tracks;
        std::vector<RawWriteSkip>           skipped;
        RawWriteFit                         fit;
        CassoLinkStatus                     status;
        wchar_t                             path[MAX_PATH] = {};
        int                                 tooLong        = -1;
        int                                 failed         = 0;
        size_t                              turn           = 0;
        double                              revolution     = 0.0;
        std::vector<std::vector<uint8_t>>   written;
        std::vector<bool>                   fits;
        std::set<int>                       arcsOver;
        RawWritePass                        alignedPass;
        RawWriteStream                      before;
        RawWriteFit                         fitBefore;
        int                                 beforeAt       = -1;
        bool                                aligned        = false;



        if (GetEnvironmentVariableW (L"CASSO_RAW_WRITE_IMAGE", path, MAX_PATH) == 0)
        {
            Logger::WriteMessage ("CASSO_RAW_WRITE_IMAGE isn't set; nothing to write.\n");
            return;
        }

        {
            std::ifstream  in (path, std::ios::binary);

            file.assign (std::istreambuf_iterator<char> (in), std::istreambuf_iterator<char>());
        }

        AssertSucceeded (RawWriteStream::GetImageTracks (file, tracks, skipped, tooLong));

        //  The lines the activity log has ahead of the tracks.
        Logger::WriteMessage ((RawWriteStream::DescribeSkipped (skipped) + "\n").c_str());
        Logger::WriteMessage ((RawWriteStream::DescribeVariedBitRate (tracks) + "\n").c_str());
        Logger::WriteMessage ((FatTrackWrite::DescribeRings (tracks) + "\n").c_str());
        Logger::WriteMessage ((FatTrackWrite::DescribeLeftOut (tracks) + "\n").c_str());

        //  CASSO_RAW_WRITE_TURN sets every track to that many bits of sync
        //  bytes, for a drive slower than the emulated disk's tracks allow.
        if (GetEnvironmentVariableW (L"CASSO_RAW_WRITE_TURN", path, MAX_PATH) != 0)
        {
            DiskImage  * disk = rig.machine.GetDiskStore().GetImage (ProgramRig::kSlot, 0);
            size_t       bits = (size_t) _wtoi (path);

            for (int slot = 0; slot < disk->GetTrackCount(); slot++)
            {
                disk->ResizeTrack (slot, bits);

                for (size_t at = 0; at < bits; at++)
                {
                    disk->WriteBit (slot, at, (uint8_t) (at % 10 < 8 ? 1 : 0));
                }
            }
        }

        //  The drive is timed in the Apple's cycles, as a write from Casso
        //  Explorer times it. The emulated drive reads about 0.2% slow
        //  (Disk2Controller::SetDriveLag), so the turn the write is planned
        //  for is the emulated track's, and the timing is logged beside it.
        AssertSucceeded (rig.host->BuildCaptureModule (module));
        AssertSucceeded (CassoLinkCapture::TimeDrive (*rig.host, 1, module, revolution));
        AssertSucceeded (LinkProgram::BuildRawWriteModule (module));
        AssertSucceeded (rig.host->EnsureModule (module));

        turn = GetTrackBits (rig, 0).size();
        Logger::WriteMessage (std::format ("Timed at {:.0f} cycles, {:.0f} bits; the track's turn is {} bits\n", revolution, revolution / 4.0, turn).c_str());

        //  CASSO_RAW_WRITE_MEASURED sets the turn the write is planned for,
        //  when a drive is timed wrong, apart from the disk's turn.
        if (GetEnvironmentVariableW (L"CASSO_RAW_WRITE_MEASURED", path, MAX_PATH) != 0)
        {
            turn = (size_t) _wtoi (path);
        }

        for (RawWriteTrack & track : tracks)
        {
            std::vector<uint8_t>  bits;
            size_t                padding = 0;
            size_t                syncs   = 0;

            //  Arcs of positions less than a full track apart, in one pass:
            //  each arc is looked for after, at the position it was written.
            if (track.plan != nullptr)
            {
                RawWritePass  pass;

                fits.push_back (pass.Build (*track.plan, turn));
                written.push_back ({});
                arcsOver.insert (track.plan->erased.begin(), track.plan->erased.end());
                Logger::WriteMessage ((RawWriteArcs::DescribePlan (*track.plan) + "\n").c_str());

                AssertSucceeded (rig.host->WriteRawPass (1, pass, CassoLinkHost::GetStepPercents ((size_t) (&track - tracks.data()), tracks.size()), status));
                Assert::AreEqual ((Byte) 0, status.error);

                for (const RawWritePassArc & arc : pass.arcs)
                {
                    bool  onDisk = false;

                    track.plan->arcs[arc.index].stream.ToWrittenBits (bits);
                    onDisk = IsWithin (bits, GetTrackBits (rig, arc.position));

                    failed += onDisk ? 0 : 1;
                    Logger::WriteMessage (std::format ("An arc at position {}, {} cells after the first: {}\n", arc.position, arc.cell, onDisk ? "on the disk" : "MISSING").c_str());
                }

                if (std::ranges::find (track.plan->positions, beforeAt) != track.plan->positions.end())
                {
                    beforeAt = -1;
                }

                continue;
            }

            fits.push_back (FatTrackWrite::FitTrack (track, turn, fit));

            //  Lined up with the track before, as a write from Casso Explorer is.
            aligned = track.position % RawWritePass::kEvenPositions == 0
                      && !FatTrackWrite::IsBandStep (track)
                      && beforeAt >= 0
                      && std::abs (track.position - beforeAt) <= RawWritePass::kMarkerReach
                      && alignedPass.TryBuildAligned (before, fitBefore, beforeAt, track.stream, fit, track.position, turn);

            Logger::WriteMessage ((RawWriteStream::DescribeTrack (track, fit) + (aligned ? RawWritePass::DescribeLinedUp (beforeAt) : std::string()) + "\n").c_str());

            if (aligned)
            {
                AssertSucceeded (rig.host->WriteRawPass (1, alignedPass, CassoLinkHost::GetStepPercents ((size_t) (&track - tracks.data()), tracks.size()), status));

                if (status.done == RawWritePass::kMarkerMissed)
                {
                    Logger::WriteMessage ((RawWritePass::DescribeMarkerMissed (beforeAt) + "\n").c_str());
                }
            }
            else
            {
                AssertSucceeded (rig.host->WriteRawTrack (1, (Byte) track.position, track.stream, CassoLinkHost::GetStepPercents ((size_t) (&track - tracks.data()), tracks.size()), status));
            }

            Assert::AreEqual ((Byte) 0, status.error);

            if (track.position % RawWritePass::kEvenPositions == 0 && !FatTrackWrite::IsBandStep (track))
            {
                before    = track.stream;
                fitBefore = fit;
                beforeAt  = track.position;
            }

            //  The sync bytes the stream starts with are what the end of the
            //  write overlaps; every bit after them is on the disk.
            while (syncs < track.stream.values.size()
                   && track.stream.values[syncs] == 0xFF
                   && track.stream.zeros[syncs] >= 1
                   && track.stream.zeros[syncs] <= RawWriteStream::kSyncZeros)
            {
                padding += RawWriteStream::kBitsPerByte + track.stream.zeros[syncs];
                syncs++;
            }

            track.stream.ToWrittenBits (bits);
            bits.erase (bits.begin(), bits.begin() + (ptrdiff_t) padding);
            written.push_back (std::move (bits));
        }

        //  Checked once every track is written, so a half track's write that
        //  replaced the whole track beside it is found.
        for (size_t i = 0; i < tracks.size(); i++)
        {
            std::vector<uint8_t>  onDisk = GetTrackBits (rig, tracks[i].position);
            bool                  same   = IsWithin (written[i], onDisk);

            //  An erase before a plan's arcs has those arcs written over it.
            //  A fat track's erases have its ring and the tracks beside it.
            if (tracks[i].fatPart == FatTrackPart::Erase || (tracks[i].isErase && arcsOver.contains (tracks[i].position)))
            {
                continue;
            }

            failed += (same && fits[i]) ? 0 : 1;
            Logger::WriteMessage (std::format ("Position {}: {} bits{}, {} on the disk, {}\n", tracks[i].position, tracks[i].stream.GetCellCount(), fits[i] ? "" : " (doesn't fit)", onDisk.size(), same ? "the same" : "DIFFERENT").c_str());
        }

        if (GetEnvironmentVariableW (L"CASSO_RAW_WRITE_OUT", path, MAX_PATH) != 0)
        {
            std::vector<Byte>  saved;

            AssertSucceeded (WozLoader::Serialize (*rig.machine.GetDiskStore().GetImage (ProgramRig::kSlot, 0), saved));
            std::ofstream (path, std::ios::binary).write (reinterpret_cast<const char *> (saved.data()), (std::streamsize) saved.size());
        }

        Assert::AreEqual (0, failed);
    }


    //  The arcs of the WOZ image in CASSO_RAW_WRITE_IMAGE at positions less
    //  than a full track apart, and the position each is written at.
    TEST_METHOD (OnDemand_ARawImagesArcs_AreListed)
    {
        std::vector<Byte>              file;
        std::vector<RawWriteArcPlan>   plans;
        std::vector<RawWriteArcGroup>  groups;
        wchar_t                        path[MAX_PATH] = {};



        if (GetEnvironmentVariableW (L"CASSO_RAW_WRITE_IMAGE", path, MAX_PATH) == 0)
        {
            Logger::WriteMessage ("CASSO_RAW_WRITE_IMAGE isn't set; nothing to list.\n");
            return;
        }

        {
            std::ifstream  in (path, std::ios::binary);

            file.assign (std::istreambuf_iterator<char> (in), std::istreambuf_iterator<char>());
        }

        AssertSucceeded (RawWriteArcs::PlanImage (file, plans, groups));

        for (const RawWriteArcGroup & group : groups)
        {
            for (const RawWriteArc & arc : group.arcs)
            {
                std::string  line = std::format ("arc at {:.1f}% of {} cells, {} bytes, found at", 100.0 * (double) arc.start / (double) group.turn, group.turn, arc.stream.values.size());

                for (int position : arc.positions)
                {
                    line += std::format (" {}", position / 4.0);
                }

                line += "; a part at";

                for (int position : arc.partPositions)
                {
                    line += std::format (" {}", position / 4.0);
                }

                Logger::WriteMessage ((line + "\n").c_str());
            }
        }

        for (const RawWriteArcPlan & plan : plans)
        {
            RawWritePass  pass;
            bool          fits = pass.Build (plan, plan.turn);



            Logger::WriteMessage (std::format ("lean {:.2f}: {}\n", plan.lean, RawWriteArcs::DescribePlan (plan)).c_str());
            Logger::WriteMessage (std::format ("fits a pass: {}\n", fits ? "yes" : "no").c_str());
        }
    }


    //  CASSO_PROBE_IMAGE's sector 0 on track 0, timed, as the check before
    //  a write reads it.
    TEST_METHOD (OnDemand_AnImagesBootSector_IsReadQuickly)
    {
        ProgramRig            rig (MakeDisk());
        wchar_t               path[MAX_PATH] = {};
        std::vector<Byte>     file;
        const Byte            wanted[]       = { 0 };
        std::vector<Byte>     data;
        std::vector<bool>     read;
        CassoLinkStatus       status;
        uint64_t              started        = 0;



        if (GetEnvironmentVariableW (L"CASSO_PROBE_IMAGE", path, MAX_PATH) == 0)
        {
            return;
        }

        {
            std::ifstream  in (path, std::ios::binary);

            file.assign (std::istreambuf_iterator<char> (in), std::istreambuf_iterator<char>());
        }

        AssertSucceeded (rig.host->ReadSectors (1, 0, wanted, data, read, status));
        AssertSucceeded (rig.machine.GetDiskStore().MountFromBytes (ProgramRig::kSlot, 0, "", DiskFormat::Woz, file));

        started = rig.machine.GetCpu()->GetCycleCount();
        AssertSucceeded (rig.host->ReadSectors (1, 0, wanted, data, read, status));

        Logger::WriteMessage (std::format ("Sector 0 {} in {:.2f} s, error {:02X}\n", read[0] ? "read" : "not read",
                                           (rig.machine.GetCpu()->GetCycleCount() - started) / 1'020'484.0, status.error).c_str());
    }


    //  Where in `track` a window of `captured` is, as a share of a
    //  revolution: the angle of the captured track's bit 0 in the track's
    //  frame. -1 when the window isn't there once.
    static double  FindAngle (const std::vector<uint8_t> & captured, const std::vector<uint8_t> & track)
    {
        static constexpr uint8_t  kProlog[] = { 1,1,0,1,0,1,0,1, 1,0,1,0,1,0,1,0, 1,0,0,1,0,1,1,0 };
        size_t                    n         = track.size();
        size_t                    window    = 0;
        size_t                    found     = SIZE_MAX;
        int                       count     = 0;



        //  The window starts at the first address field, which has its sector's
        //  number, so it is in the track once.
        while (window + kWindowBits < captured.size() && !std::equal (std::begin (kProlog), std::end (kProlog), captured.begin() + (ptrdiff_t) window))
        {
            window++;
        }

        for (size_t start = 0; start < n && window + kWindowBits < captured.size(); start++)
        {
            size_t  at = 0;

            while (at < kWindowBits && track[(start + at) % n] == captured[window + at])
            {
                at++;
            }

            if (at == kWindowBits)
            {
                found = start;
                count++;
            }
        }

        return (count == 1) ? (double) ((found + n - window % n) % n) / (double) n : -1.0;
    }


    //  Three tracks captured with each waiting on a marker on the one before:
    //  every track's bit 0 is at the same angle of the drive's tracks, as an
    //  index-synchronized capture's are, within a few bytes.
    TEST_METHOD (ThreeTracks_ArePlacedAsTheDrivesTracksAre)
    {
        static constexpr int  kLastTrack = 2;

        PlacedProgramRig           rig;
        std::vector<Byte>          module;
        CassoLinkCapture::Result   result;
        DiskImage                  woz;
        std::vector<double>        angles;
        std::string                log;



        AssertSucceeded (LinkProgram::BuildCaptureModule (module));
        AssertSucceeded (CassoLinkCapture::Capture (*rig.host, 1, module, "2026-11-11T00:00:00Z", {}, result, kLastTrack));
        AssertSucceeded (WozLoader::Load (result.woz, woz));

        Assert::IsTrue (result.synchronized, L"Every track waited on its marker");

        for (int track = 0; track <= kLastTrack; track++)
        {
            std::vector<uint8_t>  captured;
            int                   slot  = woz.ResolveQuarterTrack (track * 4);
            double                angle = 0.0;

            for (size_t at = 0; at < woz.GetTrackBitCount (slot); at++)
            {
                captured.push_back (woz.ReadBit (slot, at));
            }

            angle = FindAngle (captured, GetTrackBits (rig, track * 4));
            Assert::IsTrue (angle >= 0.0, std::format (L"Track {} is found in the drive's track", track).c_str());
            angles.push_back (angle);
            log  += std::format ("track {}: angle {:.5f}, {:+.5f} from track 0\n", track, angle, angle - angles[0]);
        }

        Logger::WriteMessage (log.c_str());

        for (int track = 1; track <= kLastTrack; track++)
        {
            double  drift = std::abs (angles[(size_t) track] - angles[0]);

            Assert::IsTrue (std::min (drift, 1.0 - drift) < kAngleTolerance, std::format (L"Track {}", track).c_str());
        }
    }


    static constexpr size_t  kWindowBits     = 200;


    static constexpr double  kAngleTolerance = 0.005;    // about 30 bytes


    //  Tracks 0 and 1 captured into a WOZ: both are standard, so the
    //  positions between them aren't read; each quarter track reads what the
    //  emulated drive reads there, and the half track has no stream, as a
    //  standard WOZ's doesn't.
    TEST_METHOD (TwoTracks_CaptureToAWozOfTheSameTracks)
    {
        PlacedProgramRig                         rig;
        std::vector<Byte>                        module;
        CassoLinkCapture::Result                 result;
        DiskImage                                woz;
        std::vector<CassoLinkCapture::Progress>  reports;
        std::vector<Byte>                        file;
        std::vector<CassoLinkCapture::Position>  parsed;



        AssertSucceeded (LinkProgram::BuildCaptureModule (module));
        AssertSucceeded (CassoLinkCapture::Capture (*rig.host, 1, module, "2026-11-11T00:00:00Z", [&reports] (const CassoLinkCapture::Progress & where) { reports.push_back (where); }, result, 1));
        AssertSucceeded (WozLoader::Load (result.woz, woz));

        Assert::AreEqual ((size_t) 6, reports.size(),  L"Three reads of each whole track");
        Assert::AreEqual (99, reports.back().percent,  L"The share stops short of 100 until the capture ends");
        Assert::AreEqual (0, result.betweenRead,       L"Nothing between two standard tracks is read");
        Assert::AreEqual (3, result.betweenTotal);
        Assert::IsTrue   (result.sentBytes < result.storedBytes, L"The encoding is shorter");
        Assert::AreEqual ((size_t) 2, result.streams.size(), L"The two whole tracks");
        Assert::IsTrue   (result.unstable.empty());
        Assert::IsTrue   (result.weak.empty());
        Assert::IsFalse  (result.writeProtected, L"The disk isn't protected");
        Assert::AreEqual (-1, woz.ResolveQuarterTrack (2), L"The half track");

        //  Casso's drive turns a bit in 4 cycles, so the revolution track 0's
        //  second read timed is its bits at 4 cycles each.
        double  expected = 4.0 * (double) woz.GetTrackBitCount (woz.ResolveQuarterTrack (0));

        Logger::WriteMessage (std::format ("revolution {:.1f} cycles, expected {:.1f}\n", result.revolutionCycles, expected).c_str());
        Assert::IsTrue (std::abs (result.revolutionCycles - expected) <= s_kRevolutionTolerance * expected, L"The drive's revolution is measured");

        CassoLinkCapture::SerializeReads (result.positions, file);
        AssertSucceeded (CassoLinkCapture::ParseReads (file, parsed));
        Assert::AreEqual (result.positions.size(), parsed.size(), L"The reads round-trip");
        Assert::IsTrue   (parsed[1].reads == result.positions[1].reads);

        for (int quarter : { 0, 1, 3, 4 })
        {
            std::vector<uint8_t>  captured;
            int                   slot = woz.ResolveQuarterTrack (quarter);

            Assert::IsTrue (slot >= 0);

            for (size_t at = 0; at < woz.GetTrackBitCount (slot); at++)
            {
                captured.push_back (woz.ReadBit (slot, at));
            }

            //  A WOZ has a quarter track as its nearer whole track; Casso's image
            //  has quarter tracks 0 to 3 as track 0.
            Assert::IsTrue (IsRotationButForGap (captured, GetTrackBits (rig, (quarter + 1) / 4 * 4)), std::format (L"Quarter track {}", quarter).c_str());
        }
    }


    //  The capture of the two tracks, started after seven sectors of track 0
    //  were read. The disk is then at a start phase where the capture took
    //  15 reads instead of 6 before the drive turned slow.
    TEST_METHOD (TwoTracks_CaptureAfterSevenSectorReads_ReadsEachTrackThreeTimes)
    {
        ProgramRig                               rig (MakeDisk());
        std::vector<Byte>                        module;
        CassoLinkCapture::Result                 result;
        DiskImage                                woz;
        std::vector<CassoLinkCapture::Progress>  reports;
        std::vector<Byte>                        data;
        CassoLinkStatus                          status;



        for (int sector = 0; sector < 7; sector++)
        {
            const Byte  sectors[] = { (Byte) sector };

            AssertSucceeded (rig.host->ReadSectors (1, 0, sectors, data, status));
            Assert::AreEqual ((Byte) 0, status.error);
        }

        AssertSucceeded (LinkProgram::BuildCaptureModule (module));
        AssertSucceeded (CassoLinkCapture::Capture (*rig.host, 1, module, "2026-11-11T00:00:00Z", [&reports] (const CassoLinkCapture::Progress & where) { reports.push_back (where); }, result, 1));
        AssertSucceeded (WozLoader::Load (result.woz, woz));

        Assert::AreEqual ((size_t) 6, reports.size(), L"Three reads of each whole track");
        Assert::AreEqual (0, result.betweenRead,      L"Nothing between two standard tracks is read");

        for (int quarter : { 0, 4 })
        {
            std::vector<uint8_t>  captured;
            int                   slot = woz.ResolveQuarterTrack (quarter);

            Assert::IsTrue (slot >= 0);

            for (size_t at = 0; at < woz.GetTrackBitCount (slot); at++)
            {
                captured.push_back (woz.ReadBit (slot, at));
            }

            Assert::IsTrue (IsRotationButForGap (captured, GetTrackBits (rig, quarter)), std::format (L"Quarter track {}", quarter).c_str());
        }
    }


    static constexpr double  s_kRevolutionTolerance = 0.002;


    //  A session's streams are the rig's, as a serial port's would be.
    struct RigStreams : IByteStreamFactory
    {
        std::shared_ptr<IByteStream>  stream;
        TestMachine                 * machine = nullptr;

        struct Shared : IByteStream
        {
            std::shared_ptr<IByteStream>  inner;

            HRESULT   Write (const Byte * data, size_t count) override                                  { return inner->Write (data, count); }
            HRESULT   Read (Byte * buffer, size_t capacity, DWORD timeoutMs, size_t & outRead) override { return inner->Read (buffer, capacity, timeoutMs, outRead); }
            size_t    GetReadableCount() override                                                       { return inner->GetReadableCount(); }
            bool      IsClosed() const override                                                         { return inner->IsClosed(); }
            void      Close() override                                                                  { }
            uint64_t  GetTickMs() override                                                              { return inner->GetTickMs(); }
        };

        HRESULT  ListComPorts (std::vector<std::wstring> & outPorts) override { outPorts = { L"COM9" }; return S_OK; }
        HRESULT  ListenTcp    (uint16_t, LinkTransport, std::unique_ptr<IByteStream> &) override { return E_NOTIMPL; }
        HRESULT  ConnectTcp   (const std::string &, uint16_t, std::unique_ptr<IByteStream> &) override { return E_NOTIMPL; }

        HRESULT  OpenComPort (const std::wstring &, const ComSettings &, std::unique_ptr<IByteStream> & outStream) override
        {
            auto  shared = std::make_unique<Shared>();

            MachineLoan::ClaimForThisThread (*machine);

            shared->inner = stream;
            outStream     = std::move (shared);
            return S_OK;
        }
    };


    //  A raw capture through a session, as Casso Explorer runs one: the
    //  drive's time is the capture's, its title the saved file's name, and
    //  with the reads option on, the reads go beside the WOZ.
    TEST_METHOD (OnDemand_ARawCapture_IsTimedAndTitled_ThroughASession)
    {
        static constexpr DWORD  kTimeoutMs = 3'600'000;
        static constexpr char   kImage[]   = "C:\\Captures\\Slot 6 Drive 1.woz";

        ProgramRig                               rig (MakeDisk());
        RigStreams                               streams;
        InMemoryCassoLinkFolder                  folder;
        FakeDiskFileIo                           fileIo;
        EmulatorLink::Sink                       sink;
        std::optional<MachineLoan>               loan;
        std::unique_ptr<CassoLinkSession>        session;
        CassoLinkSettings                        settings;
        FullSendSnapshot                         snapshot;
        std::vector<CassoLinkCapture::Position>  positions;
        ULONGLONG                                started  = GetTickCount64();
        double                                   took     = 0.0;



        if (GetEnvironmentVariableW (L"CASSO_SESSION_CAPTURE", nullptr, 0) == 0)
        {
            Logger::WriteMessage ("CASSO_SESSION_CAPTURE isn't set; nothing captured.\n");
            return;
        }

        streams.stream     = rig.stream;
        streams.machine    = &rig.machine;
        settings.name      = "Rig";
        settings.transport = LinkTransport::Serial;
        settings.port      = "COM9";
        sink.savingReads   = true;

        loan.emplace (rig.machine);
        session = std::make_unique<CassoLinkSession> (streams, folder, fileIo, sink);
        AssertSucceeded (session->Start (settings));
        Assert::IsTrue (sink.WaitForState (LinkState::Ready, kTimeoutMs), L"the Apple connects");

        auto  capture = EmulatorLink::Finish (sink, session->CaptureDisk (1, kImage), kTimeoutMs);

        snapshot = capture->status->GetSnapshot();
        took     = (GetTickCount64() - started) / 1000.0;

        Logger::WriteMessage (std::format ("Took {:.1f} s of {:.1f} s; titled {}\n", snapshot.drives[0].elapsed, took, snapshot.drives[0].title).c_str());
        Assert::IsTrue (snapshot.drives[0].state == FullSendDiskState::Sent);
        Assert::IsTrue (snapshot.drives[0].elapsed > 0.0 && snapshot.drives[0].elapsed <= took);
        Assert::AreEqual (std::string ("Slot 6 Drive 1"), snapshot.drives[0].title);

        Assert::IsTrue (fileIo.files.contains ("C:\\Captures\\Slot 6 Drive 1.reads"), L"the reads are saved beside the WOZ");
        AssertSucceeded (CassoLinkCapture::ParseReads (fileIo.files.at ("C:\\Captures\\Slot 6 Drive 1.reads"), positions));
        Assert::IsFalse (positions.empty());

        session.reset();
    }
};
