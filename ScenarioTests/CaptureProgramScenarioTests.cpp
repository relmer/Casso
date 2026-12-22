#include "Pch.h"

#include "EhmTestHelper.h"

#include "CassoLink/CassoLinkCodec.h"
#include "CassoLink/CassoLinkHost.h"
#include "CassoLink/LinkProgram.h"
#include "CassoLink/Session/CaptureStream.h"
#include "CassoLink/Session/CassoLinkCapture.h"
#include "CassoLink/Session/CassoLinkDiskTransfer.h"
#include "CassoLink/Session/FatTrackWrite.h"
#include "CassoLink/Session/CassoLinkThirteenSector.h"
#include "CassoLink/Session/RawWriteArcs.h"
#include "CassoLink/Session/RawWritePass.h"
#include "CassoLink/Session/RawWriteStream.h"
#include "Machines/Apple2/Common/Dos33Skeleton.h"
#include "Machines/Apple2/Common/NibbleFormat.h"
#include "Machines/Apple2/Common/SectorDecodeReport.h"
#include "Machines/Apple2/Common/ThirteenSectorCodec.h"
#include "Machines/Apple2/Common/WozLoader.h"
#include "Core/TextEncoding.h"
#include "Devices/Disk/DiskFieldFormat.h"
#include "Devices/Disk/DiskImage.h"
#include "CassoLink/ProgramRig.h"
#include "TextScreenScraper.h"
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


    //  A disk byte as a drive's latch takes it, and the zero bits after it.
    struct TrackByte
    {
        Byte  value = 0;
        int   zeros = 0;
    };


    //  A track's bytes in one revolution. The bits are taken twice round, so
    //  the second revolution's bytes are framed in step.
    static std::vector<TrackByte>  GetTrackBytes (const std::vector<uint8_t> & bits)
    {
        std::vector<TrackByte>  bytes;
        Byte                    shift = 0;
        size_t                  n     = bits.size();



        for (size_t at = 0; at < 2 * n; at++)
        {
            uint8_t  bit = bits[at % n];

            if (shift == 0 && bit == 0)
            {
                if (!bytes.empty() && at >= n)
                {
                    bytes.back().zeros++;
                }

                continue;
            }

            shift = (Byte) ((shift << 1) | bit);

            if ((shift & 0x80) != 0)
            {
                if (at >= n)
                {
                    bytes.push_back ({ shift, 0 });
                }

                shift = 0;
            }
        }

        return bytes;
    }


    //  Whether `captured` is `track` started at some bit.
    static bool  IsRotationOf (const std::vector<uint8_t> & captured, const std::vector<uint8_t> & track)
    {
        size_t  n = track.size();



        if (captured.size() != n)
        {
            return false;
        }

        for (size_t start = 0; start < n; start++)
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


    //  A 13-sector disk written over the link by Write nibble track, track by
    //  track: the emulated drive's disk decodes to its sectors, and read
    //  back over the link, it has them too.
    TEST_METHOD (AThirteenSectorDisk_IsWrittenAndReadBack_OverTheLink)
    {
        ProgramRig          rig (MakeDisk());
        std::vector<Byte>   module;
        std::vector<Byte>   sectors (ThirteenSectorCodec::kImageByteSize);
        std::vector<Byte>   onDisk;
        std::vector<Byte>   read;
        SectorDecodeReport  diskReport;
        SectorDecodeReport  readReport;
        CassoLinkStatus     status;



        for (size_t at = 0; at < sectors.size(); at++)
        {
            sectors[at] = (Byte) (at * 7 + at / 256);
        }

        AssertSucceeded (LinkProgram::BuildThirteenSectorModule (module));
        AssertSucceeded (rig.host->EnsureModule (module));
        AssertSucceeded (CassoLinkThirteenSector::WriteDisk (*rig.host, 1, sectors, nullptr, nullptr, status));
        Assert::AreEqual ((Byte) 0, status.error);

        ThirteenSectorCodec::Denibblize (*rig.machine.GetDiskStore().GetImage (ProgramRig::kSlot, 0), onDisk, diskReport);
        Assert::IsTrue (onDisk == sectors, L"The drive's disk has the sectors written");

        AssertSucceeded (CassoLinkThirteenSector::ReadDisk (*rig.host, 1, nullptr, nullptr, read, readReport, status));
        Assert::AreEqual ((Byte) 0, status.error);
        Assert::IsTrue (read == sectors, L"The sectors read back over the link");
    }


    //  The drive timed in the Apple's cycles by the capture module, as a raw
    //  write plans its tracks: with track 0 made shorter or longer by sync
    //  bytes at its end, as a drive faster or slower than 300 rpm would
    //  have it, the turn timed is the track's bits at 4 cycles each.
    TEST_METHOD (TheDrive_IsTimedInCycles_ForAnyTurn)
    {
        static constexpr size_t  kSyncBits = 10;

        for (size_t target : { (size_t) 50400, (size_t) 51000, (size_t) 51600 })
        {
            ProgramRig             rig (MakeDisk());
            //  The drive reads at the nominal cell, so its turn is its bits at
            //  4 cycles each.
            rig.machine.GetRefs().diskController->SetDriveLag (false);
            DiskImage            * disk   = rig.machine.GetDiskStore().GetImage (ProgramRig::kSlot, 0);
            int                    slot   = disk->ResolveQuarterTrack (0);
            std::vector<uint8_t>   bits   = GetTrackBits (rig, 0);
            std::vector<Byte>      module;
            double                 cycles = 0.0;

            //  The track's last sync bytes are taken off, and sync bytes
            //  added to the length nearest the target.
            static constexpr uint8_t  kSync[kSyncBits] = { 1, 1, 1, 1, 1, 1, 1, 1, 0, 0 };

            while (bits.size() >= kSyncBits && std::equal (std::begin (kSync), std::end (kSync), bits.end() - kSyncBits))
            {
                bits.resize (bits.size() - kSyncBits);
            }

            while (bits.size() + kSyncBits <= target)
            {
                bits.insert (bits.end(), std::begin (kSync), std::end (kSync));
            }

            disk->ResizeTrack (slot, bits.size());

            for (size_t at = 0; at < bits.size(); at++)
            {
                disk->WriteBit (slot, at, bits[at]);
            }

            AssertSucceeded (rig.host->BuildCaptureModule (module));
            AssertSucceeded (CassoLinkCapture::TimeDrive (*rig.host, 1, module, cycles));

            Logger::WriteMessage (std::format ("A track of {} bits timed at {:.1f} cycles\n", bits.size(), cycles).c_str());
            Assert::IsTrue (std::abs (cycles / 4.0 - (double) bits.size()) <= 2.0, std::format (L"A turn of {} bits timed at {} cycles", bits.size(), cycles).c_str());
        }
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


    //  Bits written raw over the link at a whole and a half track: nibbles,
    //  9- and 10-bit sync bytes and a run of zero bits longer than a byte's
    //  seven come back from the emulated drive bit for bit as the module
    //  writes them, a weak-bit run with its flux changes.
    TEST_METHOD (ARawTrack_IsWrittenBitForBit_OverTheLink)
    {
        static constexpr size_t  kBytes = 5000;

        ProgramRig            rig (MakeDisk());
        std::vector<Byte>     module;
        std::vector<uint8_t>  bits;
        RawWriteStream        stream;
        CassoLinkStatus       status;
        uint32_t              seed = 99;



        for (size_t i = 0; i < kBytes; i++)
        {
            Byte    value = 0;
            size_t  zeros = 0;

            seed  = seed * 1103515245 + 12345;
            value = (Byte) (0x80 | (seed >> 16));
            zeros = (i % 50 == 0) ? 2 : (i % 77 == 0) ? 1 : (i == 2500) ? 30 : 0;

            for (int bit = 7; bit >= 0; bit--)
            {
                bits.push_back ((uint8_t) ((value >> bit) & 1));
            }

            bits.insert (bits.end(), zeros, 0);
        }

        //  The stream starts at its longest sync run, so the bits compared
        //  are the stream's.
        RawWriteStream::FromBits (bits, stream);
        bits.clear();
        stream.ToWrittenBits (bits);

        AssertSucceeded (LinkProgram::BuildRawWriteModule (module));

        Assert::IsTrue (module.size() <= 0x500, std::format (L"The module is {} bytes, past its buffers", module.size()).c_str());
        AssertSucceeded (rig.host->EnsureModule (module));

        for (int position : { 20, 22 })
        {
            AssertSucceeded (rig.host->WriteRawTrack (1, (Byte) position, stream, CassoLinkHost::GetTrackPercents ((Byte) (position / 4)), status));
            Assert::AreEqual ((Byte) 0, status.error);
            Assert::IsTrue (IsWithin (bits, GetTrackBits (rig, position)), std::format (L"Position {}'s bits", position).c_str());
        }

        //  The last track's write ends with the Apple's bar at 100%.
        AssertSucceeded (rig.host->WriteRawTrack (1, 136, stream, CassoLinkHost::GetTrackPercents (34), status));
        rig.machine.GetRunner().RunCycles (100'000);

        {
            std::vector<std::string>  rows   = TextScreenScraper::Scrape (rig.machine);
            std::string               screen;

            for (const std::string & row : rows)
            {
                screen += row + "\n";
            }

            Assert::IsTrue (screen.find ("100%") != std::string::npos, TextEncoding::NarrowToWide (screen).c_str());
        }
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

            fits.push_back (track.stream.FitToTurn (turn, fit));

            //  Lined up with the track before, as a write from Casso Explorer is.
            aligned = track.position % RawWritePass::kEvenPositions == 0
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

            if (track.position % RawWritePass::kEvenPositions == 0)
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
            if (tracks[i].isErase && arcsOver.contains (tracks[i].position))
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


    //  A bit track at one quarter-track position: runs of sync bytes, each
    //  followed by nibbles that differ with the seed.
    static WozSyntheticTrack MakeFatWozTrack (uint32_t seed, int quarterTrack)
    {
        static constexpr size_t  kSectors = 16;
        static constexpr size_t  kSyncs   = 20;
        static constexpr size_t  kNibbles = 340;

        std::vector<uint8_t>  bits;
        WozSyntheticTrack     track;



        for (size_t sector = 0; sector < kSectors; sector++)
        {
            for (size_t sync = 0; sync < kSyncs; sync++)
            {
                AppendBits (0xFF, RawWriteStream::kSyncZeros, bits);
            }

            for (size_t nibble = 0; nibble < kNibbles; nibble++)
            {
                seed = seed * 1103515245 + 12345;
                AppendBits ((Byte) (0x96 | (seed >> 16)), 0, bits);
            }
        }

        track.data.assign ((bits.size() + RawWriteStream::kBitsPerByte - 1) / RawWriteStream::kBitsPerByte, 0);

        for (size_t at = 0; at < bits.size(); at++)
        {
            track.data[at / RawWriteStream::kBitsPerByte] |= (Byte) (bits[at] << (RawWriteStream::kBitsPerByte - 1 - at % RawWriteStream::kBitsPerByte));
        }

        track.bitCount      = bits.size();
        track.quarterTracks = { quarterTrack };

        return track;
    }


    static void AppendBits (Byte value, size_t zeros, std::vector<uint8_t> & ioBits)
    {
        for (int bit = 7; bit >= 0; bit--)
        {
            ioBits.push_back ((uint8_t) ((value >> bit) & 1));
        }

        ioBits.insert (ioBits.end(), zeros, 0);
    }


    //  The bits of a stream the drive has after its leading sync bytes, which
    //  the end of the write overlaps.
    static std::vector<uint8_t> GetBitsAfterSyncs (const RawWriteStream & stream)
    {
        std::vector<uint8_t>  bits;
        size_t                padding = 0;
        size_t                syncs   = 0;



        while (syncs < stream.values.size()
               && stream.values[syncs] == 0xFF
               && stream.zeros[syncs] >= 1
               && stream.zeros[syncs] <= RawWriteStream::kSyncZeros)
        {
            padding += RawWriteStream::kBitsPerByte + stream.zeros[syncs];
            syncs++;
        }

        stream.ToWrittenBits (bits);
        bits.erase (bits.begin(), bits.begin() + (ptrdiff_t) padding);

        return bits;
    }


    //  The fat-track write over the link: the erases with no flux, the ring
    //  (track 5 of a WOZ built in memory) at 5 and 5.5, then the tracks
    //  outside the ring. A write erases what is a half track to either side of
    //  it, so the write at 5.5 erases the ring at 5, and only the last ring is
    //  on the disk. An erased position the rings don't use has no flux at all,
    //  and tracks 0, 4 and 7 are there. The emulated stepper moves half tracks,
    //  so a write at a quarter position (odd) lands a half track away, where
    //  the arm stays; those steps are built and checked in the unit tests and
    //  left out here.
    TEST_METHOD (TheFatTrackWrite_LeavesTheLastRing_AndTracksFourAndSevenBeside)
    {
        static constexpr int     kRingLow  = 20;
        static constexpr int     kRingHigh = 22;
        static constexpr int     kLow      = 0;
        static constexpr int     kHalf     = 18;
        static constexpr int     kHalfHigh = 24;
        static constexpr int     kHalfStep = 2;

        ProgramRig                      rig (MakeDisk());
        std::vector<Byte>               module;
        std::vector<Byte>               file;
        std::vector<WozSyntheticTrack>  woz;
        std::vector<FatTrackStep>       steps;
        std::vector<int>                rings      = { kRingLow, kRingHigh };
        CassoLinkStatus                 status;
        double                          revolution = 0.0;
        size_t                          turn       = 0;
        size_t                          written    = 0;
        uint32_t                        seed       = 1;
        int                             failed     = 0;



        for (int position : { kLow, FatTrackWrite::kBelow, kHalf, FatTrackWrite::kRingTrack, kHalfHigh, FatTrackWrite::kAbove })
        {
            woz.push_back (MakeFatWozTrack (seed++, position));
        }

        AssertSucceeded (WozLoader::BuildSyntheticV21 (woz, file));
        AssertSucceeded (rig.host->TimeDrive (1, 0, CassoLinkDiskTransfer::kTimedRevolutions, revolution, status));
        AssertSucceeded (LinkProgram::BuildRawWriteModule (module));
        AssertSucceeded (rig.host->EnsureModule (module));

        turn = GetTrackBits (rig, 0).size();

        AssertSucceeded (FatTrackWrite::BuildSteps (file, rings, turn, steps));
        Assert::IsFalse (steps.empty());

        for (int position : { FatTrackWrite::kBelow, FatTrackWrite::kAbove })
        {
            auto  isTrackAtPosition = [position] (const FatTrackStep & step) { return step.kind == FatTrackStep::Kind::Track && step.position == position; };

            Assert::IsTrue (std::any_of (steps.begin(), steps.end(), isTrackAtPosition), std::format (L"A step writes the track at position {}", position).c_str());
        }

        for (size_t i = 0; i < steps.size(); i++)
        {
            Logger::WriteMessage ((FatTrackWrite::DescribeStep (steps[i]) + "\n").c_str());

            if (steps[i].position % kHalfStep != 0)
            {
                continue;
            }

            AssertSucceeded (rig.host->WriteRawTrack (1, (Byte) steps[i].position, steps[i].stream, CassoLinkHost::GetStepPercents (i, steps.size()), status));
            Assert::AreEqual ((Byte) 0, status.error);
            written++;
        }

        Assert::IsTrue (written > rings.size() + 1, L"the erases, rings and tracks at whole and half tracks are written");

        for (size_t i = 0; i < steps.size(); i++)
        {
            const FatTrackStep   & step      = steps[i];
            std::vector<uint8_t>   onDisk    = GetTrackBits (rig, step.position);
            size_t                 flux      = (size_t) std::count (onDisk.begin(), onDisk.end(), (uint8_t) 1);
            bool                   isRing    = std::find (rings.begin(), rings.end(), step.position) != rings.end();
            auto                   isBeside  = [&step] (const FatTrackStep & later) { return std::abs (later.position - step.position) == kHalfStep; };
            bool                   isTrimmed = std::any_of (steps.begin() + (ptrdiff_t) i + 1, steps.end(), isBeside);

            if (step.position % kHalfStep != 0)
            {
                continue;
            }

            if (step.kind == FatTrackStep::Kind::Erase && !isRing)
            {
                bool  isQuiet = flux == 0;

                failed += isQuiet ? 0 : 1;
                Logger::WriteMessage (std::format ("Erased position {}: {} flux changes{}\n", step.position, flux, isQuiet ? "" : ", not erased").c_str());
            }
            else if (step.kind != FatTrackStep::Kind::Erase && isTrimmed)
            {
                failed += flux == 0 ? 0 : 1;
                Logger::WriteMessage (std::format ("Ring at position {}: {} flux changes after the write beside it\n", step.position, flux).c_str());
            }
            else if (step.kind != FatTrackStep::Kind::Erase)
            {
                bool  isThere = IsWithin (GetBitsAfterSyncs (step.stream), onDisk);

                failed += isThere ? 0 : 1;
                Logger::WriteMessage (std::format ("{} at position {}: {}\n", step.kind == FatTrackStep::Kind::Ring ? "Ring" : "Track", step.position, isThere ? "on the disk" : "MISSING").c_str());
            }
        }

        Assert::AreEqual (0, failed);
    }


    //  The raw write module and the 13-sector module each assemble, and end
    //  below the buffers at $5500.
    TEST_METHOD (TheRawWriteAndThirteenSectorModules_EndBelowTheirBuffers)
    {
        static constexpr size_t  kBufferOffset = 0x500;

        std::vector<Byte>  module;
        std::string        errors;



        AssertSucceeded (LinkProgram::AssembleModule (LinkProgram::GetRawWriteModuleSource(), module, errors), TextEncoding::NarrowToWide (errors).c_str());
        Assert::IsTrue (module.size() <= kBufferOffset, std::format (L"The raw write module is {} bytes", module.size()).c_str());

        AssertSucceeded (LinkProgram::AssembleModule (LinkProgram::GetThirteenSectorModuleSource(), module, errors), TextEncoding::NarrowToWide (errors).c_str());
        Assert::IsTrue (module.size() <= kBufferOffset, std::format (L"The 13-sector module is {} bytes", module.size()).c_str());
    }


    //  Where `bits` start in a track taken twice around, or -1.
    static ptrdiff_t  FindBits (const std::vector<uint8_t> & bits, const std::vector<uint8_t> & track)
    {
        std::vector<uint8_t>  twice = track;



        twice.insert (twice.end(), track.begin(), track.end());

        auto  found = std::search (twice.begin(), twice.end(), bits.begin(), bits.end());

        return found == twice.end() ? -1 : found - twice.begin();
    }


    //  Two arcs at one position and two a half track above, written over the
    //  link in one pass: each is on the emulated disk at its position, as far
    //  around the turn from the first as the pass has it. The turn between the
    //  lower position's arcs is what it was before, except beside an arc of
    //  the upper one. That stretch is blank, because a write erases the edge
    //  of the data a half track away. The arm is where the program has it
    //  after, so the next track written is at its position.
    TEST_METHOD (ArcsAHalfTrackApart_AreWrittenInOnePass_OverTheLink)
    {
        static constexpr size_t  kArcBytes  = 800;
        static constexpr size_t  kSyncs     = 8;
        static constexpr int     kLow       = 20;
        static constexpr int     kHigh      = 22;
        static constexpr int     kNext      = 24;
        static constexpr size_t  kTolerance = 2;
        static constexpr size_t  kMargin    = 300;

        static constexpr size_t  kPercents[] = { 10, 60, 35, 85 };

        ProgramRig                         rig (MakeDisk());
        std::vector<Byte>                  module;
        RawWriteArcPlan                    plan;
        RawWritePass                       pass;
        CassoLinkStatus                    status;
        std::vector<uint8_t>               before[2];
        std::vector<uint8_t>               after[2];
        std::vector<uint8_t>               bits;
        std::vector<ptrdiff_t>             found;
        size_t                             turn    = 0;
        size_t                             written = 0;
        size_t                             uncut   = 0;
        uint32_t                           seed    = 7;



        //  The program waits between arcs by counting cycles, so on a drive
        //  that turns slow an arc lands early.
        rig.machine.GetRefs().diskController->SetDriveLag (false);

        turn      = GetTrackBits (rig, kLow).size();
        before[0] = GetTrackBits (rig, kLow);
        before[1] = GetTrackBits (rig, kHigh);
        plan.turn = turn;

        for (size_t i = 0; i < std::size (kPercents); i++)
        {
            RawWriteArcPlan::Arc  arc;

            for (size_t each = 0; each < kArcBytes; each++)
            {
                seed = seed * 1103515245 + 12345;
                arc.stream.values.push_back (each < kSyncs ? (Byte) 0xFF : (Byte) (0x96 | (seed >> 16)));
                arc.stream.zeros.push_back  (each < kSyncs ? (Byte) 2 : (Byte) 0);
            }

            arc.position = i < 2 ? kLow : kHigh;
            arc.start    = turn * kPercents[i] / 100;
            arc.cells    = arc.stream.GetCellCount();
            plan.arcs.push_back (std::move (arc));
        }

        Assert::IsTrue (pass.Build (plan, turn), L"The pass is built");
        Assert::AreEqual (kLow, pass.position);

        AssertSucceeded (LinkProgram::BuildRawWriteModule (module));
        Assert::IsTrue (module.size() <= 0x500, std::format (L"The module is {} bytes, past its buffers", module.size()).c_str());
        AssertSucceeded (rig.host->EnsureModule (module));

        AssertSucceeded (rig.host->WriteRawPass (1, pass, CassoLinkHost::GetTrackPercents ((Byte) (kLow / 4)), status));
        Assert::AreEqual ((Byte) 0, status.error);

        after[0] = GetTrackBits (rig, kLow);
        after[1] = GetTrackBits (rig, kHigh);

        for (const RawWritePassArc & arc : pass.arcs)
        {
            plan.arcs[arc.index].stream.ToBits (bits);
            found.push_back (FindBits (bits, after[arc.position == kLow ? 0 : 1]));

            Assert::IsTrue (found.back() >= 0, std::format (L"The arc at {}% is on the disk at position {}", kPercents[arc.index], arc.position).c_str());

            //  The emulated drive starts a half track it first writes as a
            //  copy of the track beside it, so the lower arcs are at both.
            if (arc.position == kHigh)
            {
                Assert::AreEqual ((ptrdiff_t) -1, FindBits (bits, after[0]), L"And not at the lower position");
            }
        }

        for (size_t i = 1; i < pass.arcs.size(); i++)
        {
            size_t  onDisk = ((size_t) found[i] + turn - (size_t) found[0] % turn) % turn;
            size_t  wanted = pass.arcs[i].cell % turn;
            size_t  apart  = (onDisk + turn - wanted) % turn;

            Assert::IsTrue (std::min (apart, turn - apart) <= kTolerance, std::format (L"Arc {} is {} cells after the first on the disk, and {} in the pass", i, onDisk, wanted).c_str());
        }

        //  The lower position is written only at its arcs, and the sync bytes
        //  around each. Beside an upper arc and its sync bytes, its cells are
        //  erased.
        for (size_t cell = 0; cell < turn; cell++)
        {
            bool  inArc     = false;
            bool  isBeside  = false;
            bool  isTrimmed = false;

            for (size_t i = 0; i < pass.arcs.size(); i++)
            {
                size_t  past     = (cell + turn + kMargin - (size_t) found[i] % turn) % turn;
                bool    isInSpan = past < pass.arcs[i].cells + 2 * kMargin;

                inArc     = inArc     || (pass.arcs[i].position == kLow  && isInSpan);
                isBeside  = isBeside  || (pass.arcs[i].position == kHigh && isInSpan && after[0][cell] == 0);
                isTrimmed = isTrimmed || (pass.arcs[i].position == kHigh && past >= kMargin && past < pass.arcs[i].cells + kMargin);
            }

            written += (!inArc && !isBeside && after[0][cell] != before[0][cell]) ? 1 : 0;
            uncut   += (isTrimmed && after[0][cell] != 0) ? 1 : 0;
        }

        Assert::AreEqual ((size_t) 0, written, L"Cells written at the lower position outside its arcs");
        Assert::AreEqual ((size_t) 0, uncut,   L"Cells not erased at the lower position beside an upper arc");

        //  The next track is written at its position.
        plan.arcs[0].stream.ToBits (bits);

        AssertSucceeded (rig.host->WriteRawTrack (1, kNext, plan.arcs[0].stream, CassoLinkHost::GetTrackPercents ((Byte) (kNext / 4)), status));
        Assert::AreEqual ((Byte) 0, status.error);
        Assert::IsTrue (FindBits (bits, GetTrackBits (rig, kNext)) >= 0, L"The next track's bits");
    }


    //  A source track of `cells` bits: a run of sync bytes, then nibbles that
    //  differ with a short run of sync bytes every few hundred, turned to
    //  start `turned` cells in.
    static std::vector<uint8_t>  MakeSourceTrack (size_t cells, size_t turned, uint32_t seed)
    {
        static constexpr size_t  kSeamSyncs = 20;
        static constexpr size_t  kRunSyncs  = 6;
        static constexpr size_t  kRunEvery  = 400;
        static constexpr size_t  kSyncCells = 10;
        static constexpr Byte    kTop       = 0x96;

        std::vector<uint8_t>  bits;
        size_t                byte = 0;



        while (bits.size() + kSyncCells <= cells)
        {
            bool  isSync = byte < kSeamSyncs || byte % kRunEvery < kRunSyncs;
            Byte  value  = 0xFF;

            if (!isSync)
            {
                seed  = seed * 1103515245 + 12345;
                value = (Byte) (kTop | (seed >> 16));
                value = value == 0xFF ? (Byte) 0xFE : value;
            }

            for (int bit = 7; bit >= 0; bit--)
            {
                bits.push_back ((uint8_t) ((value >> bit) & 1));
            }

            if (isSync)
            {
                bits.insert (bits.end(), RawWriteStream::kSyncZeros, 0);
            }

            byte++;
        }

        std::rotate (bits.begin(), bits.begin() + (ptrdiff_t) turned, bits.end());

        return bits;
    }


    //  Three whole tracks written over the link, each after a marker read
    //  from the one before: the same bits of each source track are as far
    //  apart in angle on the emulated disk as in the source, to within a
    //  few cells, wherever each write starts.
    TEST_METHOD (WholeTracks_AreWrittenAtTheirSourceAngles_OverTheLink)
    {
        static constexpr int     kPositions[] = { 40, 44, 48 };
        static constexpr size_t  kTurned[]    = { 0, 9000, 30000 };
        static constexpr size_t  kShorter     = 500;
        static constexpr size_t  kWindowAt    = 20000;
        static constexpr size_t  kWindow      = 256;
        static constexpr size_t  kTolerance   = 16;

        ProgramRig                         rig (MakeDisk());
        std::vector<Byte>                  module;
        CassoLinkStatus                    status;
        RawWritePass                       pass;
        RawWriteStream                     before;
        RawWriteFit                        fitBefore;
        std::vector<size_t>                found;
        std::vector<size_t>                source;
        size_t                             turn        = 0;
        size_t                             cells       = 0;
        size_t                             sourceCells = 0;



        //  The program waits by counting cycles, so the drive turns at the
        //  nominal cell.
        rig.machine.GetRefs().diskController->SetDriveLag (false);

        turn  = GetTrackBits (rig, kPositions[0]).size();
        cells = turn - kShorter;

        AssertSucceeded (LinkProgram::BuildRawWriteModule (module));
        AssertSucceeded (rig.host->EnsureModule (module));

        for (size_t i = 0; i < std::size (kPositions); i++)
        {
            std::vector<uint8_t>  bits = MakeSourceTrack (cells, kTurned[i], (uint32_t) (11 + i));
            RawWriteStream        stream;
            RawWriteFit           fit;
            std::vector<uint8_t>  window;
            ptrdiff_t             at   = 0;

            RawWriteStream::FromBits (bits, stream);
            Assert::IsTrue (stream.FitToTurn (turn, fit), L"The track fits the turn");

            if (i == 0)
            {
                AssertSucceeded (rig.host->WriteRawTrack (1, (Byte) kPositions[i], stream, CassoLinkHost::GetTrackPercents ((Byte) (kPositions[i] / 4)), status));
            }
            else
            {
                Assert::IsTrue (pass.TryBuildAligned (before, fitBefore, kPositions[i - 1], stream, fit, kPositions[i], turn), L"The track is built after a marker");
                AssertSucceeded (rig.host->WriteRawPass (1, pass, CassoLinkHost::GetTrackPercents ((Byte) (kPositions[i] / 4)), status));
                Assert::AreNotEqual (RawWritePass::kMarkerMissed, status.done, L"The marker was found");
            }

            Assert::AreEqual ((Byte) 0, status.error);

            //  The same source bits of each track, a window turned with it.
            source.push_back ((kWindowAt + bits.size() - kTurned[i]) % bits.size());
            window.assign (bits.begin() + (ptrdiff_t) source.back(), bits.begin() + (ptrdiff_t) (source.back() + kWindow));

            at = FindBits (window, GetTrackBits (rig, kPositions[i]));
            Assert::IsTrue (at >= 0, std::format (L"Track at {} has the window", kPositions[i]).c_str());
            found.push_back ((size_t) at % turn);

            before      = stream;
            fitBefore   = fit;
            sourceCells = bits.size();
        }

        for (size_t i = 1; i < found.size(); i++)
        {
            double  inSource = std::fmod ((double) source[i] / (double) sourceCells - (double) source[i - 1] / (double) sourceCells + 1.0, 1.0) * (double) turn;
            size_t  onDisk   = (found[i] + turn - found[i - 1]) % turn;
            double  apart    = std::fmod ((double) onDisk - inSource + 1.5 * (double) turn, (double) turn) - 0.5 * (double) turn;

            Logger::WriteMessage (std::format ("Track {} is {} cells after the one before on the disk, {:.1f} in the source: {:+.1f}\n", kPositions[i], onDisk, inSource, apart).c_str());
            Assert::IsTrue (std::abs (apart) <= (double) kTolerance, std::format (L"Track {} is {:+.1f} cells from its source angle", kPositions[i], apart).c_str());
        }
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


    //  A track with one address field the Apple knows a revolution, as on a
    //  copy-protected disk: a sector it doesn't have is given up on in about
    //  six revolutions, not the 96 a search of 96 address fields took.
    TEST_METHOD (ASectorMissingFromASparseTrack_IsGivenUpOnQuickly)
    {
        static constexpr uint64_t  kRevolutionCycles = 200'000;

        ProgramRig            rig (MakeDisk());
        DiskImage           * disk     = rig.machine.GetDiskStore().GetImage (ProgramRig::kSlot, 0);
        int                   slot     = disk->ResolveQuarterTrack (0);
        size_t                bits     = disk->GetTrackBitCount (slot);
        const Byte            wanted[] = { 0, 5 };
        std::vector<Byte>     data;
        std::vector<bool>     read;
        CassoLinkStatus       status;
        uint64_t              started  = 0;
        uint64_t              spent    = 0;
        int                   spoiled  = 0;



        //  Each address field's third prologue byte but sector 0's is changed
        //  from $96 to $97, which the Apple passes over.
        for (size_t at = 0; at + 24 * 8 < bits; at++)
        {
            Byte  prologue[3] = {};

            for (int b = 0; b < 3; b++)
            {
                for (int i = 0; i < 8; i++)
                {
                    prologue[b] = (Byte) ((prologue[b] << 1) | disk->ReadBit (slot, at + b * 8 + i));
                }
            }

            if (prologue[0] != 0xD5 || prologue[1] != 0xAA || prologue[2] != 0x96)
            {
                continue;
            }

            //  The sector is the fourth and fifth bytes after, 4-and-4 encoded.
            Byte  odd    = 0;
            Byte  even   = 0;

            for (int i = 0; i < 8; i++)
            {
                odd  = (Byte) ((odd  << 1) | disk->ReadBit (slot, at + 7 * 8 + i));
                even = (Byte) ((even << 1) | disk->ReadBit (slot, at + 8 * 8 + i));
            }

            if ((((odd << 1) | 1) & even) != 0)
            {
                disk->WriteBit (slot, at + 2 * 8 + 7, 1);
                spoiled++;
            }
        }

        Assert::AreEqual (15, spoiled, L"every address field but sector 0's");

        //  The first request loads the program, so it isn't timed.
        AssertSucceeded (rig.host->ReadSectors (1, 0, std::span<const Byte> (wanted, 1), data, read, status));

        started =rig.machine.GetCpu()->GetCycleCount();
        AssertSucceeded (rig.host->ReadSectors (1, 0, wanted, data, read, status));
        spent   = rig.machine.GetCpu()->GetCycleCount() - started;

        Assert::IsTrue  (read[0], L"sector 0 is read");
        Assert::IsFalse (read[1], L"sector 5 isn't there");
        Assert::IsTrue  (spent < 12 * kRevolutionCycles, std::format (L"given up in {} revolutions", spent / kRevolutionCycles).c_str());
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


    //  A track with two sectors that have no data field, as on a track DOS
    //  3.2's INIT formatted: the two are zeros in the read, and the track is
    //  whole. The first two whole data fields in the stream are each self-sync
    //  bytes of the same bits, as a longer track would overwrite its start.
    TEST_METHOD (SectorsWithNoDataField_ReadAsZeros_OverTheLink)
    {
        static constexpr int     kTrack        = 5;
        static constexpr size_t  kFieldNibbles = 3 + CassoLinkCodec::kThirteenField + 3;

        ProgramRig          rig (MakeDisk());
        std::vector<Byte>   module;
        std::vector<Byte>   sectors (ThirteenSectorCodec::kImageByteSize);
        std::vector<Byte>   expected;
        std::vector<Byte>   stream;
        std::vector<Byte>   read;
        DiskImage           image;
        SectorDecodeReport  report;
        CassoLinkStatus     status;
        int                 blanked = 0;



        for (size_t at = 0; at < sectors.size(); at++)
        {
            sectors[at] = (Byte) (at * 5 + at / 256 + 1);
        }

        AssertSucceeded (LinkProgram::BuildThirteenSectorModule (module));
        AssertSucceeded (rig.host->EnsureModule (module));
        AssertSucceeded (CassoLinkThirteenSector::WriteDisk (*rig.host, 1, sectors, nullptr, nullptr, status));

        AssertSucceeded (ThirteenSectorCodec::Nibblize (sectors, CassoLinkThirteenSector::kVolume, image));
        CassoLinkThirteenSector::MakeStream (image, image.ResolveWholeTrack (kTrack), stream);

        expected = sectors;

        for (size_t at = 0; at + 9 < stream.size() && blanked < 2; at++)
        {
            Byte  sector = 0;
            bool  erased = false;

            if (stream[at] != 0xD5 || stream[at + 1] != 0xAA || stream[at + 2] != 0xB5)
            {
                continue;
            }

            sector = DiskFieldFormat::Decode44 (stream[at + 7], stream[at + 8]);

            for (size_t data = at + 9; !erased && data + kFieldNibbles <= stream.size(); data++)
            {
                if (stream[data] == 0xD5 && stream[data + 1] == 0xAA && stream[data + 2] == 0xAD)
                {
                    stream.erase  (stream.begin() + (ptrdiff_t) data, stream.begin() + (ptrdiff_t) (data + kFieldNibbles));
                    stream.insert (stream.begin() + (ptrdiff_t) data, kFieldNibbles * 8 / 10, (Byte) 0);
                    erased = true;
                }
            }

            if (!erased)
            {
                continue;
            }

            std::fill_n (expected.begin() + (ptrdiff_t) ((kTrack * ThirteenSectorCodec::kSectorsPerTrack + sector) * ThirteenSectorCodec::kSectorByteSize),
                         ThirteenSectorCodec::kSectorByteSize, (Byte) 0);
            blanked++;
        }

        Assert::AreEqual (2, blanked);

        AssertSucceeded (rig.host->WriteNibbleTrack (1, (Byte) kTrack, stream, status));
        Assert::AreEqual ((Byte) 0, status.error);

        AssertSucceeded (CassoLinkThirteenSector::ReadDisk (*rig.host, 1, nullptr, nullptr, read, report, status));
        Assert::AreEqual ((Byte) 0, status.error);
        Assert::IsTrue (read == expected, L"The sectors with no data field are zeros");
        Assert::AreEqual ((int) TrackDecodeOutcome::Complete, (int) report.GetOutcome (kTrack));
    }


    //  A whole track read at 8 cycles, whose revolutions mark different
    //  bytes, as a read that finds each byte at another moment in each
    //  revolution does: after the first revolution, the values are copies, so
    //  the encoding is the first revolution, the marks and a few tokens.
    TEST_METHOD (ARead_WhoseMarksDifferFromTheRevolutionBefore_IsSentAsCopies)
    {
        static constexpr size_t  kTokenBytes = 512;

        ProgramRig         rig (MakeDisk());
        std::vector<Byte>  module;
        std::vector<Byte>  bytes;
        CassoLinkStatus    status;
        CaptureTiming      timing;
        size_t             length   = 0;
        size_t             differ   = 0;
        size_t             limit    = 0;



        AssertSucceeded (LinkProgram::BuildCaptureModule (module));
        AssertSucceeded (rig.host->EnsureModule (module));
        AssertSucceeded (rig.host->CaptureQuarterTrack (1, 0, 0, 0, 100, CassoLinkHost::kNoSync, {}, bytes, status, timing));
        Assert::IsTrue  (CaptureStream::FindRevolution (bytes, length), L"The read repeats");

        for (size_t at = 0; at + length < bytes.size(); at++)
        {
            differ += (CaptureStream::IsSync (bytes[at]) != CaptureStream::IsSync (bytes[at + length])) ? 1 : 0;
        }

        limit = length + bytes.size() / 8 + kTokenBytes;

        Logger::WriteMessage (std::format ("{} bytes stored, {} sent, revolution {}, {} marks differ from the revolution before\n", bytes.size(), timing.sentBytes, length, differ).c_str());

        Assert::IsTrue (differ > 0, L"The revolutions mark different bytes");
        Assert::IsTrue (timing.sentBytes <= limit, std::format (L"{} sent, at most {}", timing.sentBytes, limit).c_str());
    }


    //  A write-protected disk's capture is a write-protected WOZ, as a
    //  program that writes to the disk it runs from takes another path when the write
    //  fails; an unprotected disk's isn't; and the reads file has it.
    TEST_METHOD (AWriteProtectedDisk_IsAWriteProtectedWoz)
    {
        static constexpr size_t  kInfoProtected = 22;

        for (bool protect : { true, false })
        {
            ProgramRig                               rig (MakeDisk());
            std::vector<Byte>                        module;
            std::vector<Byte>                        file;
            std::vector<CassoLinkCapture::Position>  parsed;
            CassoLinkCapture::Result                 result;

            rig.machine.GetDiskStore().GetImage (ProgramRig::kSlot, 0)->SetWriteProtected (protect);

            AssertSucceeded (LinkProgram::BuildCaptureModule (module));
            AssertSucceeded (CassoLinkCapture::Capture (*rig.host, 1, module, "2026-11-12T00:00:00Z", {}, result, 0));

            Assert::AreEqual (protect, result.writeProtected, L"The capture found the disk's protection");
            Assert::AreEqual ((Byte) (protect ? 1 : 0), result.woz[kInfoProtected], L"The WOZ's INFO has it");

            CassoLinkCapture::SerializeReads (result.positions, file);
            AssertSucceeded (CassoLinkCapture::ParseReads (file, parsed));
            Assert::AreEqual (protect, parsed[0].writeProtected, L"The reads file has it");
        }
    }


    //  A program just loaded has the arm's place as unknown: a first read of
    //  track 30 takes the arm to track 0 first and reads track 30, not the
    //  track the arm stops at.
    TEST_METHOD (AFirstRead_WithTheArmUnknown_ReadsItsTrack)
    {
        static constexpr Byte  kTrack = 30;

        ProgramRig         rig (MakeDisk());
        std::vector<Byte>  module;
        std::vector<Byte>  bytes;
        CassoLinkStatus    status;
        CaptureTiming      timing;
        int                track    = -1;



        AssertSucceeded (LinkProgram::BuildCaptureModule (module));
        AssertSucceeded (rig.host->EnsureModule (module));
        AssertSucceeded (rig.host->CaptureQuarterTrack (1, kTrack * 4, 0, 0, 0, CassoLinkHost::kNoSync, {}, bytes, status, timing));

        for (size_t at = 0; track < 0 && at + 7 <= bytes.size(); at++)
        {
            bool  prolog = (bytes[at] | 0x80) == 0xD5 && (bytes[at + 1] | 0x80) == 0xAA && (bytes[at + 2] | 0x80) == 0x96;

            if (prolog)
            {
                track = (((bytes[at + 5] | 0x80) << 1) | 1) & (bytes[at + 6] | 0x80);
            }
        }

        Assert::AreEqual ((int) kTrack, track);
    }


    //  A whole track read once: every byte of it, in order, and every sync
    //  byte marked. A read marks a byte when the latch has it again 8 cycles
    //  after the loop finds it, so a byte found the cycle it finishes can be
    //  marked too; the PC sorts those out across reads.
    TEST_METHOD (WholeTrack_IsReadByteForByte_WithEverySyncMarked)
    {
        ProgramRig              rig (MakeDisk());
        std::vector<Byte>       module;
        std::vector<Byte>       bytes;
        std::vector<uint8_t>    bits;
        std::vector<uint8_t>    track;
        std::vector<TrackByte>  trackBytes;
        CassoLinkStatus         status;
        CaptureTiming           timing;
        size_t                  length  = 0;
        size_t                  syncs   = 0;
        size_t                  start   = 0;
        size_t                  missed  = 0;
        bool                    aligned = false;



        AssertSucceeded (LinkProgram::BuildCaptureModule (module));
        AssertSucceeded (rig.host->EnsureModule (module));
        AssertSucceeded (rig.host->CaptureQuarterTrack (1, 0, 0, 0, 100, CassoLinkHost::kNoSync, {}, bytes, status, timing));

        Assert::AreEqual ((Byte) 0, status.error);

        for (Byte b : bytes)
        {
            syncs += CaptureStream::IsSync (b) ? 1 : 0;
        }

        Assert::IsTrue (syncs > 100, L"Sync bytes are marked");
        Assert::IsTrue (CaptureStream::FindRevolution (bytes, length), L"The read repeats");

        CaptureStream::BuildRevolution (bytes, length, bits);
        track      = GetTrackBits (rig, 0);
        trackBytes = GetTrackBytes (track);

        Logger::WriteMessage (std::format ("revolution {} bytes, {} bits; the track has {} bytes, {} bits; {} syncs\n", length, bits.size(), trackBytes.size(), track.size(), syncs).c_str());

        Assert::AreEqual (trackBytes.size(), length, L"A revolution has the track's bytes");

        for (start = 0; start < length && !aligned; start++)
        {
            size_t  at = 0;

            while (at < length && (Byte) (bytes[at] | 0x80) == trackBytes[(start + at) % length].value)
            {
                at++;
            }

            aligned = at == length;
        }

        Assert::IsTrue (aligned, L"The read has every byte of the track, in order");

        start--;

        for (size_t at = 0; at < length; at++)
        {
            if (trackBytes[(start + at) % length].zeros >= 2)
            {
                missed += CaptureStream::IsSync (bytes[at]) ? 0 : 1;
            }
        }

        Assert::AreEqual ((size_t) 0, missed, L"Every byte followed by two zero bits is marked");
    }


    //  A read of track 1 that waits on a marker passing on track 0 first. The
    //  disk is volume 254, so the address field of track 0, sector 0 with
    //  volume 254 passes and the read works. The same field with volume 17
    //  isn't on the disk, so that read ends with the Status's not-found
    //  error, and a read after it, with no marker, works.
    TEST_METHOD (AMarkerThatDoesntPass_FailsTheRead_AndTheNextReadWorks)
    {
        static constexpr Byte  kRead    = 4;    // track 1
        static constexpr Byte  kWatched = 0;    // track 0

        ProgramRig         rig (MakeDisk());
        std::vector<Byte>  module;
        std::vector<Byte>  bytes;
        CassoLinkStatus    status;
        CaptureTiming      timing;
        const Byte         onDisk[] = { 0xD5, 0xAA, 0x96, 0xFF, 0xFE, 0xAA, 0xAA, 0xAA, 0xAA, 0xFF, 0xFE };   // volume 254
        const Byte         absent[] = { 0xD5, 0xAA, 0x96, 0xAA, 0xBB, 0xAA, 0xAA, 0xAA, 0xAA, 0xAA, 0xBB };   // volume 17



        AssertSucceeded (LinkProgram::BuildCaptureModule (module));
        AssertSucceeded (rig.host->EnsureModule (module));
        AssertSucceeded (rig.host->CaptureQuarterTrack (1, kRead, 0, 0, 100, kWatched, onDisk, bytes, status, timing));
        Assert::AreEqual ((Byte) 0, status.error, L"The marker on the disk passed");

        AssertSucceeded (rig.host->EnsureModule (module));
        AssertSucceeded (rig.host->CaptureQuarterTrack (1, kRead, 0, 0, 100, kWatched, absent, bytes, status, timing));
        Assert::AreEqual (CassoLinkHost::kErrorNotFound, status.error, L"The marker not on the disk didn't pass");

        AssertSucceeded (rig.host->EnsureModule (module));
        AssertSucceeded (rig.host->CaptureQuarterTrack (1, kRead, 0, 0, 100, CassoLinkHost::kNoSync, {}, bytes, status, timing));
        Assert::AreEqual ((Byte) 0, status.error);
        Assert::IsFalse (bytes.empty());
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


    //  Six tracks captured with each waiting on a marker on the one before:
    //  every track's bit 0 is at the same angle of the drive's tracks, as an
    //  index-synchronized capture's are, within a few bytes.
    TEST_METHOD (SixTracks_ArePlacedAsTheDrivesTracksAre)
    {
        ProgramRig                 rig (MakeDisk());
        std::vector<Byte>          module;
        CassoLinkCapture::Result   result;
        DiskImage                  woz;
        std::vector<double>        angles;
        std::string                log;



        AssertSucceeded (LinkProgram::BuildCaptureModule (module));
        AssertSucceeded (CassoLinkCapture::Capture (*rig.host, 1, module, "2026-11-11T00:00:00Z", {}, result, 5));
        AssertSucceeded (WozLoader::Load (result.woz, woz));

        Assert::IsTrue (result.synchronized, L"Every track waited on its marker");

        for (int track = 0; track <= 5; track++)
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

        for (int track = 1; track <= 5; track++)
        {
            double  drift = std::abs (angles[(size_t) track] - angles[0]);

            Assert::IsTrue (std::min (drift, 1.0 - drift) < kAngleTolerance, std::format (L"Track {}", track).c_str());
        }
    }


    static constexpr size_t  kWindowBits     = 200;


    static constexpr double  kAngleTolerance = 0.005;    // about 30 bytes


    //  A capture stopped after its first read ends with ERROR_CANCELLED and
    //  no image, and the program takes the next request.
    TEST_METHOD (ACaptureStopped_EndsCanceled_AndTheLinkGoesOn)
    {
        ProgramRig                rig (MakeDisk());
        std::vector<Byte>         module;
        CassoLinkCapture::Result  result;
        int                       checks   = 0;
        const Byte                sector[] = { 0 };
        std::vector<Byte>         data;
        CassoLinkStatus           status;



        AssertSucceeded (LinkProgram::BuildCaptureModule (module));

        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_CANCELLED),
                          CassoLinkCapture::Capture (*rig.host, 1, module, "2026-11-11T00:00:00Z", {}, result, 1, [&checks] () { return ++checks > 1; }));
        Assert::IsTrue (result.woz.empty(), L"No image");

        AssertSucceeded (rig.host->ReadSectors (1, 0, sector, data, status));
        Assert::AreEqual ((Byte) 0, status.error);
    }


    //  Tracks 0 and 1 captured into a WOZ: both are standard, so the
    //  positions between them aren't read; each quarter track reads what the
    //  emulated drive reads there, and the half track has no stream, as a
    //  standard WOZ's doesn't.
    TEST_METHOD (TwoTracks_CaptureToAWozOfTheSameTracks)
    {
        ProgramRig                               rig (MakeDisk());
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
            Assert::IsTrue (IsRotationOf (captured, GetTrackBits (rig, (quarter + 1) / 4 * 4)), std::format (L"Quarter track {}", quarter).c_str());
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

            Assert::IsTrue (IsRotationOf (captured, GetTrackBits (rig, quarter)), std::format (L"Quarter track {}", quarter).c_str());
        }
    }


    //  A few bits with no flux right after sector 0's address checksum on
    //  track 0, which the drive reads as noise, as Ultima IV's protection
    //  has. The stretch is shorter than a write splice's, but it starts at
    //  an address field's ending, where no splice falls. The
    //  capture has them as weak bits, so the WOZ has a run of zeros there.
    TEST_METHOD (AShortWeakStretch_AfterAnAddressField_IsCapturedWeak)
    {
        ProgramRig                rig (MakeDisk());
        std::vector<Byte>         module;
        CassoLinkCapture::Result  result;
        DiskImage                 woz;
        DiskImage               * image  = rig.machine.GetDiskStore().GetImage (ProgramRig::kSlot, 0);
        size_t                    ending = 0;
        size_t                    zeros  = 0;
        size_t                    run    = 0;
        int                       slot   = 0;



        Assert::IsNotNull (image);
        slot   = image->ResolveQuarterTrack (0);
        ending = FindAddressEnding (*image, slot, 0);
        Assert::AreNotEqual (SIZE_MAX, ending, L"Sector 0's address field is on track 0");

        //  From the second byte of the ending, as Ultima IV's weak bits start.
        for (size_t at = ending + 8; at < ending + 8 + s_kWeakBits; at++)
        {
            image->WriteBit (slot, at % image->GetTrackBitCount (slot), 0);
        }

        AssertSucceeded (LinkProgram::BuildCaptureModule (module));
        AssertSucceeded (CassoLinkCapture::Capture (*rig.host, 1, module, "2026-11-21T00:00:00Z", {}, result, 1));
        AssertSucceeded (WozLoader::Load (result.woz, woz));

        Assert::IsTrue (std::find (result.weak.begin(), result.weak.end(), 0) != result.weak.end(), L"Track 0 has weak bits");

        slot = woz.ResolveQuarterTrack (0);

        for (size_t at = 0; at < woz.GetTrackBitCount (slot); at++)
        {
            run   = woz.ReadBit (slot, at) == 0 ? run + 1 : 0;
            zeros = std::max (zeros, run);
        }

        Assert::IsTrue (zeros >= s_kNoiseZeros, L"The WOZ has a run of zeros the drive reads as noise");
    }


    //  An address field that ends E2 AA, as Apventure to Atlantis's do and its
    //  RWTS checks: E2 has three zero bits in a row, which a drive reads as
    //  zeros. The captured byte is E2, where a rule that allowed only two
    //  made it E6.
    TEST_METHOD (AnEndingWithThreeZeroBits_IsCapturedAsRead)
    {
        ProgramRig                rig (MakeDisk());
        std::vector<Byte>         module;
        CassoLinkCapture::Result  result;
        DiskImage                 woz;
        DiskImage               * image  = rig.machine.GetDiskStore().GetImage (ProgramRig::kSlot, 0);
        size_t                    ending = 0;
        int                       slot   = 0;
        Byte                      got    = 0;



        Assert::IsNotNull (image);
        slot   = image->ResolveQuarterTrack (0);
        ending = FindAddressEnding (*image, slot, 0);
        Assert::AreNotEqual (SIZE_MAX, ending, L"Sector 0's address field is on track 0");

        for (int bit = 0; bit < 8; bit++)
        {
            image->WriteBit (slot, (ending + (size_t) bit) % image->GetTrackBitCount (slot), (uint8_t) ((s_kThreeZeros >> (7 - bit)) & 1));
        }

        AssertSucceeded (LinkProgram::BuildCaptureModule (module));
        AssertSucceeded (CassoLinkCapture::Capture (*rig.host, 1, module, "2026-11-21T00:00:00Z", {}, result, 1));
        AssertSucceeded (WozLoader::Load (result.woz, woz));

        slot   = woz.ResolveQuarterTrack (0);
        ending = FindAddressEnding (woz, slot, 0);
        Assert::AreNotEqual (SIZE_MAX, ending, L"The capture has sector 0's address field");

        for (int bit = 0; bit < 8; bit++)
        {
            got = (Byte) ((got << 1) | woz.ReadBit (slot, (ending + (size_t) bit) % woz.GetTrackBitCount (slot)));
        }

        Assert::AreEqual (s_kThreeZeros, got, L"The ending's first byte is E2");
    }


    //  The bit where the address field of `sector` on a track ends, after its
    //  checksum, or SIZE_MAX.
    static size_t  FindAddressEnding (const DiskImage & image, int slot, int sector)
    {
        size_t               n      = image.GetTrackBitCount (slot);
        std::vector<Byte>    nibs;
        std::vector<size_t>  starts;
        Byte                 reg    = 0;
        size_t               start  = 0;



        for (size_t at = 0; at < n * 2; at++)
        {
            if (reg == 0)
            {
                start = at;
            }

            reg = (Byte) ((reg << 1) | image.ReadBit (slot, at % n));

            if (reg & 0x80)
            {
                nibs.push_back (reg);
                starts.push_back (start);
                reg = 0;
            }
        }

        for (size_t k = 0; k + 11 < nibs.size(); k++)
        {
            int  found = ((nibs[k + 7] << 1) | 1) & nibs[k + 8];

            if (nibs[k] == 0xD5 && nibs[k + 1] == 0xAA && nibs[k + 2] == 0x96 && found == sector)
            {
                return starts[k + 11] % n;
            }
        }

        return SIZE_MAX;
    }


    static constexpr double  s_kRevolutionTolerance = 0.002;
    static constexpr size_t  s_kWeakBits            = 24;    // three bytes
    static constexpr size_t  s_kNoiseZeros          = 3;     // the MC3470 reads noise after this many
    static constexpr Byte    s_kThreeZeros          = 0xE2;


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


    //  A session's sink that counts the drive timings reported.
    struct TimingSink : EmulatorLink::Sink
    {
        std::atomic<int>  timings = 0;

        void  OnActivity (const std::string & text) override
        {
            if (text.find (" turns at ") != std::string::npos)
            {
                timings++;
            }
        }
    };


    //  A read times the drive on track 0 as it is, so a write that follows
    //  formats track 0 and times the drive again. A second write reuses the
    //  timing of the first. The emulated drive's turn is its track's bits, so
    //  a track 0 left by a drive of another speed can't be modeled here.
    TEST_METHOD (AWrite_TimesTheDriveAgain_AfterARead)
    {
        static constexpr DWORD  kTimeoutMs = 15 * 60 * 1000;
        static constexpr char   kRead[]    = "C:\\Images\\Read.woz";
        static constexpr char   kWrite[]   = "C:\\Images\\Write.dsk";

        ProgramRig                         rig (MakeDisk());
        RigStreams                         streams;
        InMemoryCassoLinkFolder            folder;
        FakeDiskFileIo                     fileIo;
        TimingSink                         sink;
        std::optional<MachineLoan>         loan;
        std::unique_ptr<CassoLinkSession>  session;
        CassoLinkSettings                  settings;



        rig.machine.GetRefs().diskController->SetDriveLag (false);
        fileIo.files[kWrite] = MakeDisk();

        streams.stream     = rig.stream;
        streams.machine    = &rig.machine;
        settings.name      = "Rig";
        settings.transport = LinkTransport::Serial;
        settings.port      = "COM9";

        loan.emplace (rig.machine);
        session = std::make_unique<CassoLinkSession> (streams, folder, fileIo, sink);
        AssertSucceeded (session->Start (settings));
        Assert::IsTrue (sink.WaitForState (LinkState::Ready, kTimeoutMs), L"the Apple connects");

        AssertSucceeded (EmulatorLink::Finish (sink, session->ReadDisk (1, kRead, false), kTimeoutMs)->result);
        Assert::IsTrue   (fileIo.files.contains (kRead), L"the read saves its WOZ");
        Assert::AreEqual (1, sink.timings.load(), L"the read times the drive");

        AssertSucceeded (EmulatorLink::Finish (sink, session->WriteDisk (1, kWrite), kTimeoutMs)->result);
        Assert::AreEqual (2, sink.timings.load(), L"the write times the drive again");

        AssertSucceeded (EmulatorLink::Finish (sink, session->WriteDisk (1, kWrite), kTimeoutMs)->result);
        Assert::AreEqual (2, sink.timings.load(), L"the second write reuses the timing");

        session.reset();
    }
};
