#include "Pch.h"

#include "CaptureBootHelper.h"
#include "EhmTestHelper.h"
#include "GuestSession.h"
#include "CassoLink/CassoLinkHost.h"
#include "CassoLink/LinkProgram.h"
#include "CassoLink/ProgramRig.h"
#include "CassoLink/Session/FatTrackWrite.h"
#include "CassoLink/Session/RawWritePass.h"
#include "CassoLink/Session/RawWriteStream.h"
#include "Devices/Disk/DiskImage.h"
#include "DiskCheck/BootCheck.h"
#include "Machines/Apple2/Common/Disk2Controller.h"
#include "Machines/Apple2/Common/WozLoader.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkCaptureBootScenarioTests
//
//  Copy-protected games captured raw over the link from an emulated //c, and
//  Choplifter written raw to an emulated disk. Each capture, and the disk
//  written, boots. The disks are in the game images.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (CassoLinkCaptureBootScenarioTests)
{
public:

    //  The captures run in Release only. Unoptimized, they take most of an
    //  hour, and the capture code is the same in both builds.
#ifdef NDEBUG

    TEST_METHOD (CopyProtectedDisks_AreCapturedTrackForTrack_AndBoot)
    {
        CaptureBootHelper::AssertCapturedAndBoots (L"HardHatMack.woz");
        CaptureBootHelper::AssertCapturedAndBoots (L"AppleStellarInvaders.woz");
    }


    //  Choplifter's tracks are 4-and-4 bytes with no sync bytes and long
    //  stretches with no flux, which the drive reads as random bits, so each
    //  revolution is a different count of bytes.
    TEST_METHOD (Choplifter_TracksWithNoFlux_AreCaptured_AndBoot)
    {
        CaptureBootHelper::AssertCapturedAndBoots (L"Choplifter.woz");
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


    //  Rocky's Boots' track 34 has a sector whose data field has E7 bytes
    //  followed by one or two zero bits, which the protection times.
    TEST_METHOD (RockysBoots_TimingBits_AreCaptured_AndBoot)
    {
        CaptureBootHelper::AssertCapturedAndBoots (L"RockysBoots.woz");
    }

#endif
};
