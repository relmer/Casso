#include "Pch.h"

#include "CaptureMarkers.h"
#include "CaptureTestTracks.h"
#include "ProgramPreload.h"
#include "ProgramRig.h"
#include "CassoLink/Session/CassoLinkCapture.h"
#include "Devices/Disk/DiskImage.h"
#include "Machines/Apple2/Common/TrackLayoutWriter.h"
#include "Machines/Apple2/Common/WozLoader.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatedCaptureTests
//
//  Where a raw read that waits on a marker starts, on an emulated //c with a
//  WOZ built in memory. The WOZ of a track with a stretch of no flux, and the
//  drive's timing, are built from synthetic reads.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (EmulatedCaptureTests)
{
public:

    static constexpr double  kByteCycles       = 32.0;
    static constexpr double  kZerosCycles      = 8.0;      // a sync byte's 2 zero bits
    static constexpr Byte    kDrive            = 1;
    static constexpr Byte    kTrack            = 1;
    static constexpr Byte    kVolume           = 1;        // no FF in its address nibbles
    static constexpr int     kGapSyncs         = 22;       // the gap before each sector, all 10-bit sync bytes
    static constexpr int     kSectorNibbles    = TrackLayoutWriter::kFieldNibbles + kGapSyncs;
    static constexpr int     kSectorBits       = TrackLayoutWriter::kFieldBits + kGapSyncs * 10;
    static constexpr double  kRevolutionCycles = kSectorBits * NibbleFormat::kSectorsPerTrack * 4.0;


    //  The assembler's cache has the program and the module, so no test's
    //  time has their assembly in it.
    TEST_CLASS_INITIALIZE (AssembleTheProgramAndModule)
    {
        std::vector<Byte>  bytes;
        std::string        errors;



        AssertSucceeded (LinkProgram::AssembleProgram (bytes, errors));
        AssertSucceeded (LinkProgram::BuildCaptureModule (bytes));
    }


    //  35 tracks whose sectors are all the same length.
    static std::vector<TrackLayout>  MakeLayouts()
    {
        TrackLayout  layout { kVolume, kSectorNibbles * NibbleFormat::kSectorsPerTrack, kSectorBits * NibbleFormat::kSectorsPerTrack, 0 };



        return std::vector<TrackLayout> (NibbleFormat::kTrackCount, layout);
    }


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


    //  `woz` in drive 1 and the link program running.
    static void  Start (ProgramRig & rig, const std::vector<Byte> & woz)
    {
        AssertSucceeded (rig.machine.GetDiskStore().MountFromBytes (ProgramRig::kSlot, 0, "", DiskFormat::Woz, woz));
        ProgramPreload::Load (rig.machine, *rig.pcEnd);
    }


    static void  Read (ProgramRig & rig, std::span<const Byte> module, int track, Byte syncPosition, std::span<const Byte> marker, std::vector<Byte> & outBytes)
    {
        CassoLinkStatus  status;
        CaptureTiming    timing;



        AssertSucceeded (rig.host->EnsureModule (module));
        AssertSucceeded (rig.host->CaptureQuarterTrack (kDrive, (Byte) (track * 4), 0, 0, 0, syncPosition, marker, outBytes, status, timing));
        Assert::AreEqual<int> (CassoLinkHost::kErrorNone, status.error, std::format (L"track {}", track).c_str());
    }


    //  The time the first `count` bytes of a read took to pass, on a track whose
    //  sectors are zeros: every FF is a sync byte.
    static double  GetCycles (const std::vector<Byte> & read, size_t count)
    {
        double  cycles = 0.0;



        Assert::IsTrue (count <= read.size(), L"the sector is in the read");

        for (size_t at = 0; at < count; at++)
        {
            cycles += kByteCycles + ((read[at] | 0x80) == 0xFF ? kZerosCycles : 0.0);
        }

        return cycles;
    }


    //  A read of a track that waits on the track's sector 0 address field, with
    //  no step, starts CassoLinkCapture's s_kSelfSyncCycles after the field
    //  passes. The field passes again a revolution after it did, so the time to
    //  the read's start is a revolution less the bytes read up to that field's
    //  end.
    TEST_METHOD (AReadThatWaitsOnItsTracksMarker_StartsAFixedTimeAfterIt)
    {
        static constexpr double  kSelfSyncCycles = 25680.0;
        static constexpr double  kTolerance      = 4 * kByteCycles;

        ProgramRig         rig ({});
        std::vector<Byte>  source;
        std::vector<Byte>  module;
        std::vector<Byte>  synced;
        size_t             passed  = SIZE_MAX;
        double             elapsed = 0.0;



        AssertSucceeded (TrackLayoutWriter::BuildWoz (std::vector<Byte> (NibbleFormat::kImageByteSize, 0), MakeLayouts(), source));
        Start (rig, source);
        AssertSucceeded (LinkProgram::BuildCaptureModule (module));

        Read (rig, module, kTrack, kTrack * 4, CaptureMarkers::MakeMarker (kVolume, kTrack, 0), synced);
        passed = CaptureMarkers::FindSector (synced, 0, 0);
        Assert::IsTrue (passed != SIZE_MAX, L"the marker in the read that waited on it");

        elapsed = kRevolutionCycles - GetCycles (synced, passed + CaptureMarkers::kMarkerBytes);
        Assert::AreEqual (kSelfSyncCycles, elapsed, kTolerance, std::format (L"{} cycles from the marker to the read", elapsed).c_str());
    }


    //  The bytes from a step to the next track's sector 0, as a protection
    //  that checks track alignment counts them: a read of the next track that
    //  waits on this track's sector 0, with the next track's sector 0
    //  kSectorsLater sectors later in its turn. The read starts
    //  CassoLinkCapture's s_kSyncCycles after the marker passes.
    TEST_METHOD (AStepToTheNextTracksSectorZero_FollowsTheTracksAlignment)
    {
        static constexpr int     kSectorsLater = 5;
        static constexpr double  kSyncCycles   = 50400.0;
        static constexpr double  kMarkerCycles = CaptureMarkers::kMarkerBytes * kByteCycles;
        static constexpr double  kTolerance    = 4 * kByteCycles;

        ProgramRig                rig ({});
        std::vector<TrackLayout>  layouts  = MakeLayouts();
        std::vector<Byte>         source;
        std::vector<Byte>         module;
        std::vector<Byte>         stepped;
        double                    expected = kSectorsLater * kSectorBits * 4.0 - kMarkerCycles - kSyncCycles;
        double                    elapsed  = 0.0;



        layouts[kTrack + 1].sector0 = kSectorsLater * kSectorBits;
        AssertSucceeded (TrackLayoutWriter::BuildWoz (std::vector<Byte> (NibbleFormat::kImageByteSize, 0), layouts, source));
        AssertSucceeded (LinkProgram::BuildCaptureModule (module));

        Start (rig, source);
        Read (rig, module, kTrack + 1, kTrack * 4, CaptureMarkers::MakeMarker (kVolume, kTrack, 0), stepped);
        elapsed = GetCycles (stepped, CaptureMarkers::FindSector (stepped, 0, 0));

        Assert::AreEqual (expected, elapsed, kTolerance, std::format (L"{} cycles from the read's start to sector 0", elapsed).c_str());
    }


    //  A track with kStretches stretches of no flux, as Choplifter's tracks
    //  are, read kReads times: each stretch follows a block of data shorter
    //  than the capture looks for a repeat in, and sync bytes follow it. The
    //  drive reads a stretch as other bits, and a different count of them, on
    //  each turn. The second read is begun s_kSelfSyncCycles after the marker
    //  passed, as a read that waited on the track's marker is.
    static CassoLinkCapture::Position  MakeNoFluxPosition (const std::vector<Byte> & marker, size_t & outBits)
    {
        static constexpr size_t  kReads      = 3;
        static constexpr size_t  kTurns      = 3;
        static constexpr size_t  kStretches  = 2;
        static constexpr size_t  kSyncBytes  = 16;
        static constexpr size_t  kSyncBits   = 10;
        static constexpr size_t  kDataBytes  = 3000;
        static constexpr size_t  kNoFluxBits = 750;
        static constexpr size_t  kMoreBits   = 330;            // the bits a turn reads more of a stretch than the one before
        static constexpr size_t  kCounts     = 4;
        static constexpr size_t  kReadBytes  = 13312;
        static constexpr size_t  kDelayBits  = 6420;           // s_kSelfSyncCycles at 4 cycles a bit
        static constexpr size_t  kStartStep  = 9000;

        CassoLinkCapture::Position  position;
        uint32_t                    seed      = 0;
        uint32_t                    noise     = 777;
        size_t                      passes    = 0;



        for (size_t each = 0; each < kReads; each++)
        {
            std::vector<uint8_t>  bits;
            std::vector<Byte>     read;
            size_t                start = each == 1 ? kSyncBytes * kSyncBits + marker.size() * 8 + kDelayBits : each * kStartStep;

            for (size_t turn = 0; turn < kTurns; turn++, passes++)
            {
                seed = 12345;

                for (size_t stretch = 0; stretch < kStretches; stretch++)
                {
                    for (size_t sync = 0; sync < kSyncBytes; sync++)
                    {
                        CaptureTestTracks::PutByte (bits, 0xFF, kSyncBits - 8);
                    }

                    for (size_t at = 0; stretch == 0 && at < marker.size(); at++)
                    {
                        CaptureTestTracks::PutByte (bits, marker[at], 0);
                    }

                    CaptureTestTracks::PutBytes (bits, kDataBytes, seed);

                    for (size_t bit = 0; bit < kNoFluxBits + kMoreBits * (passes % kCounts); bit++)
                    {
                        noise = noise * 1103515245u + 12345u;
                        bits.push_back ((uint8_t) ((noise >> 16) % 10 < 4 ? 1 : 0));
                    }
                }
            }

            read = LatchBytes (std::span<const uint8_t> (bits).subspan (start));
            read.resize (std::min (read.size(), kReadBytes));

            position.reads.push_back  (read);
            position.delays.push_back (CassoLinkCapture::kWholeDelays[each % CassoLinkCapture::kWholeReads]);
            outBits = bits.size() / kTurns;
        }

        position.position   = 0;
        position.syncFrom   = 0;
        position.syncMarker = marker;

        return position;
    }


    //  The bytes the drive's latch has as the bits pass: a byte starts at a 1.
    static std::vector<Byte>  LatchBytes (std::span<const uint8_t> bits)
    {
        std::vector<Byte>  bytes;
        Byte               latch = 0;



        for (uint8_t bit : bits)
        {
            latch = (Byte) ((latch << 1) | bit);

            if ((latch & 0x80) != 0)
            {
                bytes.push_back (latch);
                latch = 0;
            }
        }

        return bytes;
    }


    //  The length of a stretch with no flux is an estimate in a capture, so
    //  the drive can't be timed across one. The track is as long as the disk's
    //  to within kSpread, and the capture has no revolution.
    TEST_METHOD (ATrackWithNoFlux_IsCapturedAtItsLength)
    {
        static constexpr double  kSpread = 0.03;

        DiskImage                 captured;
        CassoLinkCapture::Result  result;
        size_t                    disk = 0;
        size_t                    got  = 0;



        AssertSucceeded (CassoLinkCapture::BuildWoz ({ MakeNoFluxPosition ({ 0xD5, 0xAA, 0xB5 }, disk) }, 0, "2026-12-19T00:00:00Z", 1, result));
        AssertSucceeded (WozLoader::Load (result.woz, captured));
        got = GetBits (captured, 0).size();

        Assert::IsTrue (std::abs ((double) got - (double) disk) <= kSpread * (double) disk, std::format (L"{} bits on the disk, {} in the capture", disk, got).c_str());
        Assert::IsTrue (result.revolutionCycles == 0.0, L"The drive isn't timed across a stretch with no flux");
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

        Assert::IsTrue (usual.revolutionCycles > 0.0,   L"A turn of a drive's length is the revolution");
        Assert::IsTrue (longer.revolutionCycles == 0.0, L"A turn 8% longer isn't");
    }
};
