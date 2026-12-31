#include "Pch.h"

#include "../../EhmTestHelper.h"
#include "../../EmuTests/TextScreenScraper.h"
#include "../ProgramRig.h"
#include "FakeDiskCheck.h"
#include "CassoLink/CassoLinkCodec.h"
#include "CassoLink/CassoLinkHost.h"
#include "CassoLink/Diagnostics/DiskCheckGate.h"
#include "Core/TextEncoding.h"
#include "Machines/Apple2/Common/NibbleFormat.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  DiskCheckGoAheadTests
//
//  The go-ahead after the disk check, on an emulated //c. One go-ahead runs
//  one format and verify, of the drive that was checked. Its motor is off
//  during the wait.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (DiskCheckGoAheadTests)
{
public:

    //  The results area header's test id and status.
    static constexpr size_t  kTestOffset   = 0;
    static constexpr size_t  kStatusOffset = 1;


    //  A prompt that runs `onConfirm` while the Apple waits for the
    //  go-ahead, then confirms.
    class ConfirmingPrompt : public FakeDiskCheckPrompt
    {
    public:
        ConfirmingPrompt (std::vector<std::string> & log, std::function<void()> onConfirm)
            : FakeDiskCheckPrompt (log),
              m_onConfirm         (std::move (onConfirm))
        {
            answer = true;
        }

        bool  ConfirmErase (const std::string & text, const KeepWaitingFn & keepWaiting) override
        {
            if (m_onConfirm)
            {
                m_onConfirm();
            }

            return FakeDiskCheckPrompt::ConfirmErase (text, keepWaiting);
        }

    private:
        std::function<void()>  m_onConfirm;
    };


    struct CheckedRun
    {
        CassoLinkStatus    status;
        DiskCheckOutcome   outcome = DiskCheckOutcome::CheckFailed;
        size_t             tracks  = 0;
        std::vector<Byte>  results;
    };


    static constexpr Byte  kStatusNotChecked = 7;
    static constexpr Byte  kStatusDone       = 1;
    static constexpr Byte  kVerifyId         = 2;
    static constexpr Word  kSpinningAddress  = 0x1B;     // the program's spinning: the drive whose motor runs, or 0
    static constexpr int   kWaitFrames       = 120;      // about 2 seconds, past the drive's 1-second motor-off delay
    static constexpr int   kFrameCycles      = 17030;


    //  A one-track format and verify of `requestDrive` through a disk check
    //  of drive 1, confirmed, with `onConfirm` run during the wait.
    static void  RunChecked (ProgramRig & rig, Byte requestDrive, std::function<void()> onConfirm, CheckedRun & outRun)
    {
        static constexpr Byte  kTrack = 17;

        std::vector<std::string>  log;
        ConfirmingPrompt          prompt (log, std::move (onConfirm));
        const Byte                request[] = { requestDrive, kTrack, kTrack, 1, 0 };
        CassoLinkStatus           resultsStatus;



        AssertSucceeded (rig.host->RunCheckedDriveTest (1, CassoLinkCodec::kDriveTestVerify, request, prompt, false,
                                                        [&outRun] (const CassoLinkPacket & packet) { outRun.tracks += packet.command == CassoLinkCodec::kDriveTestTrack ? 1 : 0; }, outRun.status, outRun.outcome));
        AssertSucceeded (rig.host->ReadDriveTestResults (outRun.results, resultsStatus));

        Assert::IsTrue (log == std::vector<std::string> { "confirm" }, L"the disk's data is confirmed");
        Assert::IsTrue (outRun.outcome == DiskCheckOutcome::Go, L"the go-ahead is sent");
    }


    static void  AssertNotChecked (ProgramRig & rig, const CheckedRun & run, const std::vector<Byte> & before)
    {
        Assert::AreEqual<size_t> (0, run.tracks, L"no track is tested");
        Assert::AreEqual<int> (CassoLinkHost::kErrorWriteProtected, run.status.error, L"the Status");
        Assert::AreEqual<int> (kVerifyId,         run.results.at (kTestOffset),   L"the test id");
        Assert::AreEqual<int> (kStatusNotChecked, run.results.at (kStatusOffset), L"the test status");
        Assert::IsFalse (rig.machine.GetDiskStore().GetImage (ProgramRig::kSlot, 0)->IsDirty(), L"the disk has no writes");
        Assert::IsTrue (before == rig.Sectors(), L"the disk's sectors are the same");
    }


    //  Drive 1's bar row, where a test draws its track, with its trailing
    //  spaces cut.
    static std::string  GetStatusLine (ProgramRig & rig)
    {
        static constexpr size_t  kBarRow = 8;

        std::string  text = TextScreenScraper::Scrape40 (rig.machine.GetMemoryBus(), 0x0400)[kBarRow];



        return text.substr (0, text.find_last_not_of (' ') + 1);
    }


    TEST_METHOD (Verify_DrawsTheWaitForThePc_ThenTheTrack)
    {
        ProgramRig                rig (std::vector<Byte> (NibbleFormat::kImageByteSize, 0));
        const Byte                request[] = { 1, 17, 17, 1, 0 };
        std::vector<std::string>  log;
        std::string               waiting;
        std::string               track;
        ConfirmingPrompt          prompt (log, [&] () { waiting = GetStatusLine (rig); });
        CassoLinkStatus           status;
        DiskCheckOutcome          outcome = DiskCheckOutcome::CheckFailed;



        AssertSucceeded (rig.host->RunCheckedDriveTest (1, CassoLinkCodec::kDriveTestVerify, request, prompt, false,
                                                        [&] (const CassoLinkPacket & packet) { track += std::format ("{:02X}:{} ", packet.command, GetStatusLine (rig)); }, status, outcome));



        Assert::AreEqual (std::string ("Waiting for Casso Drive Test"), waiting);
        Assert::IsTrue (track.find ("Track 17") != std::string::npos, TextEncoding::NarrowToWide (track).c_str());
    }


    //  A disk check and its go-ahead let the format and verify run, once: a
    //  second request with no new check ends not checked.
    TEST_METHOD (Verify_AfterACheckAndGoAhead_Runs_Once)
    {
        ProgramRig         rig (std::vector<Byte> (NibbleFormat::kImageByteSize, 0));
        const Byte         request[] = { 1, 17, 17, 1, 0 };
        CheckedRun         run;
        CassoLinkStatus    status;
        CassoLinkStatus    resultsStatus;
        std::vector<Byte>  results;



        RunChecked (rig, 1, nullptr, run);

        Assert::AreEqual<int> (0, run.status.error, L"the verify's Status");
        Assert::AreEqual<size_t> (1, run.tracks, L"the track is tested");
        Assert::AreEqual<int> (kStatusDone, run.results.at (kStatusOffset), L"the test status");

        AssertSucceeded (rig.host->RunDriveTest (CassoLinkCodec::kDriveTestVerify, request, nullptr, status));
        AssertSucceeded (rig.host->ReadDriveTestResults (results, resultsStatus));

        Assert::AreEqual<int> (CassoLinkHost::kErrorWriteProtected, status.error, L"the second request's Status");
        Assert::AreEqual<int> (kStatusNotChecked, results.at (kStatusOffset), L"the second request isn't checked");
    }


    //  The drive stops while the PC's confirmation is open, and starts again
    //  for the format and verify, which passes every sector.
    TEST_METHOD (Verify_TheMotorIsOffDuringTheWait_ThenTheTestRuns)
    {
        ProgramRig         rig (std::vector<Byte> (NibbleFormat::kImageByteSize, 0));
        CheckedRun         run;
        bool               isMotorOn = true;
        Byte               spinning  = 1;



        RunChecked (rig, 1, [&] ()
        {
            for (int frame = 0; frame < kWaitFrames; frame++)
            {
                rig.machine.GetRunner().RunCycles (kFrameCycles);
            }

            isMotorOn = rig.machine.GetRefs().diskController->GetLines().IsMotorOn();
            spinning  = rig.machine.GetCpu()->ReadByte (kSpinningAddress);
        }, run);

        Assert::IsFalse (isMotorOn, L"the motor is off during the wait");
        Assert::AreEqual<int> (0, spinning, L"the program has it off");
        Assert::AreEqual<int> (0, run.status.error, L"the verify's Status");
        Assert::AreEqual<size_t> (1, run.tracks, L"the track is tested");
        Assert::AreEqual<int> (kStatusDone, run.results.at (kStatusOffset), L"the test status");
    }


    //  A go-ahead for drive 2 after a check of drive 1 ends not checked.
    TEST_METHOD (Verify_OfAnotherDrive_EndsNotChecked_AndWritesNothing)
    {
        ProgramRig         rig (std::vector<Byte> (NibbleFormat::kImageByteSize, 0), std::vector<Byte> (NibbleFormat::kImageByteSize, 0));
        CheckedRun         run;
        std::vector<Byte>  before  = rig.Sectors();
        std::vector<Byte>  before2 = rig.Sectors (2);



        RunChecked (rig, 2, nullptr, run);

        AssertNotChecked (rig, run, before);
        Assert::IsFalse (rig.machine.GetDiskStore().GetImage (ProgramRig::kSlot, 1)->IsDirty(), L"drive 2's disk has no writes");
        Assert::IsTrue (before2 == rig.Sectors (2), L"drive 2's sectors are the same");
    }
};
