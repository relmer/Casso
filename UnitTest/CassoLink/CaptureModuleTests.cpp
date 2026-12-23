#include "Pch.h"

#include "../EhmTestHelper.h"
#include "CassoLink/CassoLinkHost.h"
#include "CassoLink/LinkProgram.h"
#include "CassoLink/Session/CaptureStream.h"
#include "CassoLink/Session/CassoLinkCapture.h"
#include "Devices/Disk/DiskImage.h"
#include "Machines/Apple2/Common/WozLoader.h"
#include "PlacedProgramRig.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  CaptureModuleTests
//
//  The capture module on an emulated //c: a track of a 16-sector disk read
//  raw, cut to one revolution, and compared bit for bit with the track the
//  emulated drive reads.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (CaptureModuleTests)
{
public:

    static constexpr size_t  s_kWeakBits   = 24;    // three bytes
    static constexpr size_t  s_kNoiseZeros = 3;     // the MC3470 reads noise after this many
    static constexpr Byte    s_kThreeZeros = 0xE2;


    //  The assembler's cache has the program and the module, so no test's
    //  time has their assembly in it.
    TEST_CLASS_INITIALIZE (AssembleTheProgramAndModules)
    {
        std::vector<Byte>  bytes;
        std::string        errors;



        AssertSucceeded (LinkProgram::AssembleProgram (bytes, errors));
        AssertSucceeded (LinkProgram::BuildCaptureModule (bytes));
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


    //  The drive timed in the Apple's cycles by the capture module, as a raw
    //  write plans its tracks: with track 0 made shorter or longer by sync
    //  bytes at its end, as a drive faster or slower than 300 rpm would
    //  have it, the turn timed is the track's bits at 4 cycles each.
    static void  CheckTurn (size_t target)
    {
        static constexpr size_t   kSyncBits        = 10;
        static constexpr uint8_t  kSync[kSyncBits] = { 1, 1, 1, 1, 1, 1, 1, 1, 0, 0 };

        PlacedProgramRig       rig;
        DiskImage            * disk   = rig.machine.GetDiskStore().GetImage (ProgramRig::kSlot, 0);
        int                    slot   = disk->ResolveQuarterTrack (0);
        std::vector<uint8_t>   bits   = PlacedProgramRig::GetTrackBits (rig, 0);
        std::vector<Byte>      module;
        double                 cycles = 0.0;



        //  The drive reads at the nominal cell, so its turn is its bits at
        //  4 cycles each.
        rig.machine.GetRefs().diskController->SetDriveLag (false);

        //  The track's last sync bytes are taken off, and sync bytes
        //  added to the length nearest the target.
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
        AssertSucceeded (rig.host->EnsureModule (module));
        rig.SetDriveRunning();
        AssertSucceeded (CassoLinkCapture::TimeDrive (*rig.host, 1, module, cycles));

        Logger::WriteMessage (std::format ("A track of {} bits timed at {:.1f} cycles\n", bits.size(), cycles).c_str());
        Assert::IsTrue (std::abs (cycles / 4.0 - (double) bits.size()) <= 2.0, std::format (L"A turn of {} bits timed at {} cycles", bits.size(), cycles).c_str());
    }


    TEST_METHOD (AShortTurn_IsTimedInCycles)
    {
        CheckTurn (50400);
    }


    TEST_METHOD (ALongTurn_IsTimedInCycles)
    {
        CheckTurn (51600);
    }


    //  A whole track read at 8 cycles, whose revolutions mark different
    //  bytes, as a read that finds each byte at another moment in each
    //  revolution does: after the first revolution, the values are copies, so
    //  the encoding is the first revolution, the marks and a few tokens.
    TEST_METHOD (ARead_WhoseMarksDifferFromTheRevolutionBefore_IsSentAsCopies)
    {
        static constexpr size_t  kTokenBytes = 512;

        PlacedProgramRig   rig;
        std::vector<Byte>  module;
        std::vector<Byte>  bytes;
        CassoLinkStatus    status;
        CaptureTiming      timing;
        size_t             length   = 0;
        size_t             differ   = 0;
        size_t             limit    = 0;



        AssertSucceeded (LinkProgram::BuildCaptureModule (module));
        AssertSucceeded (rig.host->EnsureModule (module));
        rig.SetDriveRunning();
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
    //  program that writes to the disk it runs from takes another path when
    //  the write fails, and the reads file has the protection.
    TEST_METHOD (AWriteProtectedDisk_IsAWriteProtectedWoz)
    {
        static constexpr size_t  kInfoProtected = 22;

        PlacedProgramRig                         rig;
        std::vector<Byte>                        module;
        std::vector<Byte>                        file;
        std::vector<CassoLinkCapture::Position>  parsed;
        CassoLinkCapture::Result                 result;

        rig.machine.GetDiskStore().GetImage (ProgramRig::kSlot, 0)->SetWriteProtected (true);

        AssertSucceeded (LinkProgram::BuildCaptureModule (module));
        AssertSucceeded (rig.host->EnsureModule (module));
        rig.SetDriveRunning();
        AssertSucceeded (CassoLinkCapture::Capture (*rig.host, 1, module, "2026-11-12T00:00:00Z", {}, result, 0));

        Assert::IsTrue   (result.writeProtected, L"The capture found the disk's protection");
        Assert::AreEqual ((Byte) 1, result.woz[kInfoProtected], L"The WOZ's INFO has it");

        CassoLinkCapture::SerializeReads (result.positions, file);
        AssertSucceeded (CassoLinkCapture::ParseReads (file, parsed));
        Assert::IsTrue (parsed[0].writeProtected, L"The reads file has it");
    }


    //  A program just loaded has the arm's place as unknown: a first read of
    //  track 30 takes the arm to track 0 first and reads track 30, not the
    //  track the arm stops at.
    TEST_METHOD (AFirstRead_WithTheArmUnknown_ReadsItsTrack)
    {
        static constexpr Byte  kTrack = 30;

        PlacedProgramRig   rig;
        std::vector<Byte>  module;
        std::vector<Byte>  bytes;
        CassoLinkStatus    status;
        CaptureTiming      timing;
        int                track    = -1;



        AssertSucceeded (LinkProgram::BuildCaptureModule (module));
        AssertSucceeded (rig.host->EnsureModule (module));
        rig.SetDriveRunning (false);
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
        PlacedProgramRig        rig;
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
        rig.SetDriveRunning();
        AssertSucceeded (rig.host->CaptureQuarterTrack (1, 0, 0, 0, 100, CassoLinkHost::kNoSync, {}, bytes, status, timing));

        Assert::AreEqual ((Byte) 0, status.error);

        for (Byte b : bytes)
        {
            syncs += CaptureStream::IsSync (b) ? 1 : 0;
        }

        Assert::IsTrue (syncs > 100, L"Sync bytes are marked");
        Assert::IsTrue (CaptureStream::FindRevolution (bytes, length), L"The read repeats");

        CaptureStream::BuildRevolution (bytes, length, bits);
        track      = PlacedProgramRig::GetTrackBits (rig, 0);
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
    //  disk is volume 254, so an address field of track 0, sector 0 with
    //  volume 17 isn't on it, and that read ends with the Status's not-found
    //  error. The read after it waits on the field with volume 254, which
    //  passes.
    TEST_METHOD (AMarkerThatDoesntPass_FailsTheRead_AndTheNextReadWorks)
    {
        static constexpr Byte  kRead    = 4;    // track 1
        static constexpr Byte  kWatched = 0;    // track 0

        PlacedProgramRig   rig;
        std::vector<Byte>  module;
        std::vector<Byte>  bytes;
        CassoLinkStatus    status;
        CaptureTiming      timing;
        const Byte         onDisk[] = { 0xD5, 0xAA, 0x96, 0xFF, 0xFE, 0xAA, 0xAA, 0xAA, 0xAA, 0xFF, 0xFE };   // volume 254
        const Byte         absent[] = { 0xD5, 0xAA, 0x96, 0xAA, 0xBB, 0xAA, 0xAA, 0xAA, 0xAA, 0xAA, 0xBB };   // volume 17



        AssertSucceeded (LinkProgram::BuildCaptureModule (module));
        AssertSucceeded (rig.host->EnsureModule (module));
        rig.SetDriveRunning();
        AssertSucceeded (rig.host->CaptureQuarterTrack (1, kRead, 0, 0, 100, kWatched, absent, bytes, status, timing));
        Assert::AreEqual (CassoLinkHost::kErrorNotFound, status.error, L"The marker not on the disk didn't pass");

        AssertSucceeded (rig.host->EnsureModule (module));
        AssertSucceeded (rig.host->CaptureQuarterTrack (1, kRead, 0, 0, 100, kWatched, onDisk, bytes, status, timing));
        Assert::AreEqual ((Byte) 0, status.error, L"The marker on the disk passed");
        Assert::IsFalse (bytes.empty());
    }


    //  A capture stopped after its first read ends with ERROR_CANCELLED and
    //  no image, and the program takes the next request.
    TEST_METHOD (ACaptureStopped_EndsCanceled_AndTheLinkGoesOn)
    {
        PlacedProgramRig          rig;
        std::vector<Byte>         module;
        CassoLinkCapture::Result  result;
        int                       checks   = 0;
        const Byte                sector[] = { 0 };
        std::vector<Byte>         data;
        CassoLinkStatus           status;



        AssertSucceeded (LinkProgram::BuildCaptureModule (module));
        AssertSucceeded (rig.host->EnsureModule (module));
        rig.SetDriveRunning();

        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_CANCELLED),
                          CassoLinkCapture::Capture (*rig.host, 1, module, "2026-11-11T00:00:00Z", {}, result, 1, [&checks] () { return ++checks > 1; }));
        Assert::IsTrue (result.woz.empty(), L"No image");

        AssertSucceeded (rig.host->ReadSectors (1, 0, sector, data, status));
        Assert::AreEqual ((Byte) 0, status.error);
    }


    //  Track 0 read as often as a capture first reads a whole track, and the
    //  WOZ of those reads. A capture reads a track with weak bits, or with
    //  bits it is unsure of, several times more, which these tests don't need.
    static void  CaptureTrackZero (PlacedProgramRig & rig, CassoLinkCapture::Result & outResult)
    {
        std::vector<Byte>           module;
        CassoLinkCapture::Position  track;



        AssertSucceeded (LinkProgram::BuildCaptureModule (module));
        AssertSucceeded (rig.host->EnsureModule (module));
        rig.SetDriveRunning();

        for (Byte delay : CassoLinkCapture::kWholeDelays)
        {
            std::vector<Byte>  bytes;
            CassoLinkStatus    status;
            CaptureTiming      timing;

            AssertSucceeded (rig.host->CaptureQuarterTrack (1, 0, delay, 0, 0, CassoLinkHost::kNoSync, {}, bytes, status, timing));
            Assert::AreEqual ((Byte) 0, status.error);

            track.reads.push_back  (std::move (bytes));
            track.delays.push_back (delay);
        }

        AssertSucceeded (CassoLinkCapture::BuildWoz ({ track }, 0, "2026-11-21T00:00:00Z", 1, outResult));
    }


    //  A few bits with no flux right after sector 0's address checksum on
    //  track 0, which the drive reads as noise, as Ultima IV's protection
    //  has. The stretch is shorter than a write splice's, but it starts at
    //  an address field's ending, where no splice falls. The
    //  capture has them as weak bits, so the WOZ has a run of zeros there.
    TEST_METHOD (AShortWeakStretch_AfterAnAddressField_IsCapturedWeak)
    {
        PlacedProgramRig          rig;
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

        CaptureTrackZero (rig, result);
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
        PlacedProgramRig          rig;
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

        CaptureTrackZero (rig, result);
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
};
