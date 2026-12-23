#include "Pch.h"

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
//  CapturedTrackTests
//
//  Tracks of a WOZ built in memory, captured by the capture module on an
//  emulated //c.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (CapturedTrackTests)
{
public:

    //  A track, a bit to a byte. Empty for a position with no track.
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


    //  A DOS 3.3 track on a WOZ built in memory, captured by the Apple's
    //  program, is the disk's track bit for bit, from another angle. Every gap
    //  byte is a 10-bit sync byte, as the capture writes each one.
    TEST_METHOD (AnEmulatedWozsTrack_IsCapturedBitForBit)
    {
        static constexpr int  kGapSyncs = 22;
        static constexpr int  kNibbles  = (TrackLayoutWriter::kFieldNibbles + kGapSyncs) * NibbleFormat::kSectorsPerTrack;
        static constexpr int  kBits     = (TrackLayoutWriter::kFieldBits + kGapSyncs * 10) * NibbleFormat::kSectorsPerTrack;

        ProgramRig                rig ({});
        std::vector<Byte>         sectors (NibbleFormat::kImageByteSize);
        std::vector<TrackLayout>  layouts (NibbleFormat::kTrackCount, { .nibbles = kNibbles, .bits = kBits });
        std::vector<Byte>         source;
        std::vector<Byte>         module;
        std::vector<uint8_t>      disk;
        std::vector<uint8_t>      got;
        DiskImage                 original;
        DiskImage                 captured;
        CassoLinkCapture::Result  result;



        for (size_t i = 0; i < sectors.size(); i++)
        {
            sectors[i] = (Byte) (i * 7 + i / 256);
        }

        AssertSucceeded (TrackLayoutWriter::BuildWoz (sectors, layouts, source));
        AssertSucceeded (WozLoader::Load (source, original));
        AssertSucceeded (rig.machine.GetDiskStore().MountFromBytes (ProgramRig::kSlot, 0, "", DiskFormat::Woz, source));
        rig.machine.GetCpu()->EnableTrace (0);
        ProgramPreload::Load (rig.machine, *rig.pcEnd);

        AssertSucceeded (LinkProgram::BuildCaptureModule (module));
        AssertSucceeded (CassoLinkCapture::Capture (*rig.host, 1, module, "2026-11-11T00:00:00Z", {}, result, 0));
        AssertSucceeded (WozLoader::Load (result.woz, captured));

        disk = GetBits (original, 0);
        got  = GetBits (captured, 0);
        Assert::IsTrue (IsRotationOf (got, disk), std::format (L"track 0: {} bits on the disk, {} in the capture", disk.size(), got.size()).c_str());
    }


    //  A clean track of bytes with no address fields, and that stream at the
    //  half track after it too, as a track written wide is, or one arc of a
    //  spiral that the whole track's head also reads: the half track is read
    //  kWholeReads times, not once, and has a stream apart from track 0's in
    //  the capture. Track 1 is a DOS 3.3 track, which three reads settle.
    TEST_METHOD (HalfTrack_WithTheWholeTracksStream_IsReadAgain_AndHasAStream)
    {
        static constexpr int     kLastTrack = 1;
        static constexpr int     kHalfTrack = 2;
        static constexpr size_t  kSyncBytes = 64;
        static constexpr size_t  kDataBytes = 6200;

        ProgramRig                rig ({});
        std::vector<Byte>         module;
        std::vector<Byte>         source;
        std::vector<uint8_t>      bits;
        std::vector<uint8_t>      after;
        DiskImage                 captured;
        CassoLinkCapture::Result  result;
        uint32_t                  seed  = 12345;
        size_t                    reads = 0;



        for (size_t each = 0; each < kSyncBytes; each++)
        {
            CaptureTestTracks::PutByte (bits, 0xFF, 2);
        }

        CaptureTestTracks::PutBytes (bits, kDataBytes, seed);
        AssertSucceeded (TrackLayoutWriter::BuildTrack (std::vector<Byte> (NibbleFormat::kImageByteSize, 0), 1, { .nibbles = TrackLayoutWriter::kDefaultNibbles, .bits = TrackLayoutWriter::kDefaultBits }, after));

        AssertSucceeded (WozLoader::BuildSyntheticV21 ({ CaptureTestTracks::MakeTrack (bits, { 0, 1, kHalfTrack }), CaptureTestTracks::MakeTrack (after, { 3, 4, 5 }) }, source));
        AssertSucceeded (rig.machine.GetDiskStore().MountFromBytes (ProgramRig::kSlot, 0, "", DiskFormat::Woz, source));
        rig.machine.GetCpu()->EnableTrace (0);
        ProgramPreload::Load (rig.machine, *rig.pcEnd);

        AssertSucceeded (LinkProgram::BuildCaptureModule (module));
        AssertSucceeded (CassoLinkCapture::Capture (*rig.host, 1, module, "2026-12-19T00:00:00Z", {}, result, kLastTrack));
        AssertSucceeded (WozLoader::Load (result.woz, captured));

        for (const CassoLinkCapture::Position & position : result.positions)
        {
            reads = position.position == kHalfTrack ? position.reads.size() : reads;
        }

        Assert::IsTrue (reads >= (size_t) CassoLinkCapture::kWholeReads,                               L"The half track is read as often as a whole track");
        Assert::IsTrue (captured.ResolveQuarterTrack (kHalfTrack) >= 0,                                L"and has a stream");
        Assert::IsTrue (captured.ResolveQuarterTrack (kHalfTrack) != captured.ResolveQuarterTrack (0), L"apart from track 0's");
    }
};
