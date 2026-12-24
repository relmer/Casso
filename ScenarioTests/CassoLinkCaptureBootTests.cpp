#include "Pch.h"

#include "CaptureBootHelper.h"
#include "EhmTestHelper.h"
#include "CassoLink/CassoLinkHost.h"
#include "CassoLink/LinkProgram.h"
#include "CassoLink/CaptureTestTracks.h"
#include "CassoLink/ProgramPreload.h"
#include "CassoLink/ProgramRig.h"
#include "CassoLink/Session/CassoLinkCapture.h"
#include "CassoLink/Session/FatTrackWrite.h"
#include "CassoLink/Session/RawWritePass.h"
#include "CassoLink/Session/RawWriteStream.h"
#include "Core/TextEncoding.h"
#include "Devices/Disk/DiskImage.h"
#include "DiskCheck/BootCheck.h"
#include "Machines/Apple2/Common/Disk2Controller.h"
#include "Machines/Apple2/Common/TrackLayoutWriter.h"
#include "Machines/Apple2/Common/WozLoader.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkCaptureBootScenarioTests
//
//  Hard Hat Mack's first tracks captured raw over the link from an emulated
//  //c, and Choplifter captured whole and written raw to an emulated disk.
//  Each disk boots. The disks are in the game images.
//  A half track with the whole track's stream, on a WOZ built in memory,
//  takes too long for the machine tests.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (CassoLinkCaptureBootScenarioTests)
{
public:

    TEST_METHOD (HardHatMacksFirstTracks_AreCaptured_AndBoot)
    {
        static constexpr uint32_t  kSeeds[] = { 0 };



        CaptureBootHelper::AssertTracksBoot (L"HardHatMack.woz", 0, 1, kSeeds);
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


    //  Choplifter's protection is a spiral of tracks at angles to each other,
    //  so it is captured and written whole, in Release only: unoptimized, each
    //  takes minutes.
#ifdef NDEBUG

    //  Choplifter's tracks are 4-and-4 bytes with no sync bytes and long
    //  stretches with no flux, which the drive reads as random bits, so each
    //  revolution is a different count of bytes.
    TEST_METHOD (Choplifter_TracksWithNoFlux_AreCaptured_AndBoot)
    {
        CaptureBootHelper::AssertCapturedAndBoots (L"Choplifter.woz");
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
            std::vector<Byte>          source = CaptureBootHelper::RequireGame (name);
            BootReport                 report;
            std::string                machine;
            std::vector<std::string>   missing;

            AssertSucceeded (BootCheck::Run (source, DiskFormat::Woz, "Apple //e enhanced", {}, CaptureBootHelper::BuildFromFixtures, report, machine, missing));
            Logger::WriteMessage (std::format ("{}: boot {}\n", TextEncoding::WideToUtf8 (name), BootProbe::GetVerdictName (report.verdict)).c_str());
            Assert::IsTrue (report.verdict == BootVerdict::Booted, (std::wstring (name) + L": the source boots").c_str());
        }
    }


    //  Karateka, Lode Runner, The Print Shop, and Carmen Sandiego, each
    //  captured from the angle the read starts at with no delay. Karateka's
    //  protection is on track 0 and on the half tracks from 2 to 3, and Lode
    //  Runner's on track 27, so only those are captured. The other two are
    //  captured whole.
    TEST_METHOD (MoreProtectedDisks_AreCaptured_AndBoot)
    {
        static constexpr uint32_t  kSeeds[] = { 0 };



        CaptureBootHelper::AssertTracksBoot (L"Karateka.woz",   0,  3,  kSeeds);
        CaptureBootHelper::AssertTracksBoot (L"LodeRunner.woz", 27, 27, kSeeds);
        CaptureBootHelper::AssertCapturedAndBoots (L"The Print Shop Color side A.woz");
        CaptureBootHelper::AssertCapturedAndBoots (L"Where in the World is Carmen Sandiego side A.woz");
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

        std::vector<Byte>          source = CaptureBootHelper::RequireGame (L"Choplifter.woz");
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

            FatTrackWrite::FitTrack (track, turn, fit);

            aligned = track.position % RawWritePass::kEvenPositions == 0
                      && !FatTrackWrite::IsBandStep (track)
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

            if (track.position % RawWritePass::kEvenPositions == 0 && !FatTrackWrite::IsBandStep (track))
            {
                before    = track.stream;
                fitBefore = fit;
                beforeAt  = track.position;
            }

            if (track.position % DiskImage::kQuarterTracksPerWholeTrack == 0 && !track.isErase && !FatTrackWrite::IsBandStep (track))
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
        AssertSucceeded (BootCheck::Run (saved, DiskFormat::Woz, "Apple //e enhanced", {}, CaptureBootHelper::BuildFromFixtures, report, machine, missing));

        Logger::WriteMessage (std::format ("{} arcs, {} pieces lined up, {} markers missed, worst {:.1f} cells; boot {}\n", spiral.size(), linedUp, missed, worst, BootProbe::GetVerdictName (report.verdict)).c_str());

        Assert::AreEqual (0, missed, L"Every marker was found");
        Assert::IsTrue (worst <= kTolerance, L"Every arc is at its angle from the one before");
        Assert::IsTrue (report.verdict == BootVerdict::Booted, L"The written disk boots");
    }

#endif
};
