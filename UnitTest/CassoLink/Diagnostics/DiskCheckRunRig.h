#pragma once

#include "Pch.h"

#include "../../EhmTestHelper.h"
#include "CassoLink/CassoLinkCodec.h"
#include "CassoLink/CassoLinkHost.h"
#include "../ProgramRig.h"
#include "../SteppedByteStream.h"
#include "CassoLink/Diagnostics/DiskCheck.h"
#include "CassoLink/Diagnostics/DiskCheckGate.h"
#include "FakeDiskCheck.h"
#include "Core/TextEncoding.h"
#include "Devices/Disk/DiskImage.h"
#include "Machines/Apple2/Common/NibbleFormat.h"
#include "Machines/Apple2/Common/WozLoader.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DiskCheckRunRig
//
//  A one-track format and verify through the disk check on a ProgramRig, for
//  the disk check's machine and scenario tests. Each run is limited in the
//  //c's cycles.
//
////////////////////////////////////////////////////////////////////////////////

struct DiskCheckRunRig
{
    using Assert = Microsoft::VisualStudio::CppUnitTestFramework::Assert;
    using Logger = Microsoft::VisualStudio::CppUnitTestFramework::Logger;


    static constexpr uint64_t  kCheckCycles   = 60'000'000;    // about a minute of the //c's time
    static constexpr int       kVerifyTrack   = 17;
    static constexpr Byte      kPattern       = 0;
    static constexpr int       kOneDataTrack  = 17;


    struct CheckRun
    {
        std::vector<std::string>  log;
        DiskCheckOutcome          outcome   = DiskCheckOutcome::CheckFailed;
        CassoLinkStatus           status;
        std::string               text;
        size_t                    tracks    = 0;
        double                    elapsedMs = 0.0;
    };


    //  Runs a one-track format and verify of drive 1 through the disk check,
    //  answering the confirmation with `answer`, and asserts that the disk
    //  has no writes unless the check went ahead.
    static void  RunCheck (ProgramRig & rig, bool answer, CheckRun & outRun)
    {
        const Byte           request[] = { 1, (Byte) kVerifyTrack, (Byte) kVerifyTrack, 1, kPattern };
        FakeDiskCheckPrompt  prompt (outRun.log);
        DiskImage          * image     = rig.machine.GetDiskStore().GetImage (ProgramRig::kSlot, 0);
        std::vector<Byte>    before;
        std::vector<Byte>    after;
        uint64_t             start     = 0;
        HRESULT              hr        = S_OK;



        AssertSucceeded (WozLoader::Serialize (*image, before));

        prompt.answer = answer;
        rig.stream->CloseAfter (rig.stream->GetCycles() + kCheckCycles);
        start = rig.stream->GetCycles();

        hr = rig.host->RunCheckedDriveTest (1, CassoLinkCodec::kDriveTestVerify, request, prompt, false, [&outRun] (const CassoLinkPacket & packet) { outRun.tracks += packet.command == CassoLinkCodec::kDriveTestTrack ? 1 : 0; }, outRun.status, outRun.outcome);

        outRun.elapsedMs = (double) (rig.stream->GetCycles() - start) / CassoLinkHost::kCpuCyclesPerMs;
        outRun.text      = prompt.lastText;

        Logger::WriteMessage (std::format ("check: hr {:08X}, outcome {}, {:.0f} ms of the //c's time, status error {}, text \"{}\"\n",
                                           (uint32_t) hr, (int) outRun.outcome, outRun.elapsedMs, outRun.status.error, outRun.text).c_str());

        AssertSucceeded (hr);

        if (outRun.outcome != DiskCheckOutcome::Go)
        {
            AssertSucceeded (WozLoader::Serialize (*image, after));
            Assert::IsTrue (before == after, L"the disk has no writes before a confirmation");
            Assert::AreEqual<size_t> (0, outRun.tracks, L"no track is tested");
        }
    }


    static void  AssertBlocked (const std::vector<Byte> & disk, DiskCheckBlocked blocked)
    {
        ProgramRig  rig (disk);
        CheckRun    run;



        RunCheck (rig, true, run);

        Assert::IsTrue (run.outcome == DiskCheckOutcome::Blocked, L"the outcome");
        Assert::IsTrue (run.log == std::vector<std::string> { "blocked" }, L"the blocked message, with no confirmation");
        Assert::AreEqual (DiskCheck::GetBlockedMessage (blocked), run.text);
    }


    static void  AssertDeclined (ProgramRig & rig, const std::string & description)
    {
        CheckRun  run;



        RunCheck (rig, false, run);

        Assert::IsTrue (run.outcome == DiskCheckOutcome::Declined, L"the outcome");
        Assert::IsTrue (run.log == std::vector<std::string> { "confirm" }, L"a confirmation");
        Assert::IsTrue (run.text.find (description) != std::string::npos, TextEncoding::NarrowToWide (run.text).c_str());
    }


    static std::vector<Byte>  MakeBlankImage()
    {
        return std::vector<Byte> (NibbleFormat::kImageByteSize, 0);
    }


    //  Erases each track's bits except `keepTrack`'s, or every track's for -1.
    static void  EraseTracks (ProgramRig & rig, int keepTrack)
    {
        DiskImage  * image = rig.machine.GetDiskStore().GetImage (ProgramRig::kSlot, 0);



        for (int track = 0; track < NibbleFormat::kTrackCount; track++)
        {
            if (track != keepTrack)
            {
                std::vector<Byte>  & bits = image->GetTrackBitsForWrite (track);

                std::fill (bits.begin(), bits.end(), (Byte) 0);
            }
        }
    }
};
