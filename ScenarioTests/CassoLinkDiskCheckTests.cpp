#include "Pch.h"

#include "EhmTestHelper.h"
#include "FixtureProvider.h"
#include "GuestSession.h"
#include "TextScreenScraper.h"
#include "CassoLink/CassoLinkCodec.h"
#include "CassoLink/CassoLinkHost.h"
#include "CassoLink/CassoLinkProDosDisk.h"
#include "CassoLink/LinkProgram.h"
#include "CassoLink/ProgramRig.h"
#include "CassoLink/SteppedByteStream.h"
#include "CassoLink/Diagnostics/DiskCheck.h"
#include "CassoLink/Diagnostics/DiskCheckGate.h"
#include "CassoLink/Diagnostics/FakeDiskCheck.h"
#include "Core/TextEncoding.h"
#include "Devices/Disk/DiskImage.h"
#include "Machines/Apple2/Common/CpmVolume.h"
#include "Machines/Apple2/Common/Dos33Skeleton.h"
#include "Machines/Apple2/Common/NibbleFormat.h"
#include "Machines/Apple2/Common/PascalVolume.h"
#include "Machines/Apple2/Common/ProDosSkeleton.h"
#include "Machines/Apple2/Common/WozLoader.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkDiskCheckScenarioTests
//
//  The disk check before a format and verify, run in an emulated //c over
//  the link through the real host, on real and built disks. Every disk with
//  data is declined, so the disk must have no writes; a blocked or
//  write-protected disk ends before any confirmation, and a blank disk goes
//  ahead without one. Each run is limited in the //c's cycles.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (CassoLinkDiskCheckScenarioTests)
{
public:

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


    TEST_METHOD (CassoLinkDisk_IsBlocked)
    {
        std::vector<Byte>  disk;



        AssertSucceeded (CassoLinkProDosDisk::Make (GuestSession::RequireProDosUsersDisk(), "Users.dsk", LinkShimOptions(), CassoLinkProDosDisk::k140KBlocks, disk));
        AssertBlocked (disk, DiskCheckBlocked::CassoLink);
    }


    TEST_METHOD (Dos33SystemMaster_IsBlocked)
    {
        AssertBlocked (GuestSession::RequireDos33Master(), DiskCheckBlocked::Dos33SystemMaster);
    }


    TEST_METHOD (ProDosUsersDisk_IsBlocked)
    {
        AssertBlocked (GuestSession::RequireProDosUsersDisk(), DiskCheckBlocked::ProDosUsersDisk);
    }


    TEST_METHOD (Dos33Disk_IsConfirmed_AndDeclinedWritesNothing)
    {
        std::vector<Byte>  image = MakeBlankImage();



        AssertSucceeded (Dos33Skeleton::Write (image, NibbleFormat::kDefaultVolume));

        ProgramRig  rig (image);

        AssertDeclined (rig, "a DOS 3.3 disk, volume 254");
    }


    TEST_METHOD (ProDosDisk_IsConfirmed_AndDeclinedWritesNothing)
    {
        std::vector<Byte>  image = MakeBlankImage();



        AssertSucceeded (ProDosSkeleton::Write (image, "WORK"));

        ProgramRig  rig (image);

        AssertDeclined (rig, "a ProDOS volume, /WORK");
    }


    TEST_METHOD (PascalDisk_IsConfirmed_AndDeclinedWritesNothing)
    {
        std::vector<Byte>  image = MakeBlankImage();



        PascalVolume::WriteBlank ("WORK", PascalVolume::MakeDate (2026, 12, 13), image);

        ProgramRig  rig (image);

        AssertDeclined (rig, "an Apple Pascal volume, WORK:");
    }


    TEST_METHOD (CpmDisk_IsConfirmed_AndDeclinedWritesNothing)
    {
        std::vector<Byte>  image = MakeBlankImage();



        CpmVolume::WriteBlank (image);

        ProgramRig  rig (image);

        AssertDeclined (rig, "a CP/M disk");
    }


    TEST_METHOD (ThirteenSectorDisk_IsConfirmed_AndDeclinedWritesNothing)
    {
        FixtureProvider    fixtures;
        std::vector<Byte>  woz;
        ProgramRig         rig (std::vector<Byte> {});



        AssertSucceeded (fixtures.OpenFixture ("CiderPress/woz/dos32master_2.woz", woz));
        AssertSucceeded (rig.machine.GetDiskStore().MountFromBytes (ProgramRig::kSlot, 0, "", DiskFormat::Woz, woz));
        rig.machine.GetDiskStore().GetImage (ProgramRig::kSlot, 0)->SetWriteProtected (false);

        AssertDeclined (rig, "a 13-sector DOS 3.2 disk");
    }


    TEST_METHOD (DataOnOneTrack_IsConfirmed_AndDeclinedWritesNothing)
    {
        std::vector<Byte>  image = MakeBlankImage();



        AssertSucceeded (Dos33Skeleton::Write (image, NibbleFormat::kDefaultVolume));

        ProgramRig  rig (image);

        EraseTracks (rig, kOneDataTrack);

        AssertDeclined (rig, "This disk has data");
    }


    TEST_METHOD (BlankDisk_GoesAheadWithoutAConfirmation)
    {
        ProgramRig  rig (MakeBlankImage());
        CheckRun    run;



        EraseTracks (rig, -1);

        RunCheck (rig, false, run);

        Assert::IsTrue (run.outcome == DiskCheckOutcome::Go, L"the outcome");
        Assert::IsTrue (run.log.empty(), L"no prompt");
        Assert::AreEqual<int> (0, run.status.error, L"the verify's Status");
        Assert::AreEqual<size_t> (1, run.tracks, L"the track is tested");
    }


    TEST_METHOD (WriteProtectedDisk_EndsBeforeAConfirmation)
    {
        std::vector<Byte>  image = MakeBlankImage();



        AssertSucceeded (Dos33Skeleton::Write (image, NibbleFormat::kDefaultVolume));

        ProgramRig  rig (image);
        CheckRun    run;

        rig.machine.GetDiskStore().GetImage (ProgramRig::kSlot, 0)->SetWriteProtected (true);

        RunCheck (rig, true, run);

        Assert::IsTrue (run.outcome == DiskCheckOutcome::WriteProtected, L"the outcome");
        Assert::IsTrue (run.log == std::vector<std::string> { "protected" }, L"the write-protected message, with no confirmation");
    }
};





////////////////////////////////////////////////////////////////////////////////
//
//  DiskCheckGoAheadScenarioTests
//
//  The go-ahead after the disk check, on an emulated //c. One go-ahead runs
//  one format and verify, of the drive that was checked, with its motor on
//  since the check. The check reads all 35 tracks, so each test takes more
//  than a second in a Debug build.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (DiskCheckGoAheadScenarioTests)
{
public:

    //  The results area header's test id and status.
    static constexpr size_t  kTestOffset   = 0;
    static constexpr size_t  kStatusOffset = 1;


    //  A prompt that runs `onConfirm` while the Apple waits with the motor on
    //  for the go-ahead, then confirms.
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
    static constexpr Word  kMotorOffSwitch   = 0xC0E8;   // slot 6's motor off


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



        Assert::AreEqual (std::string ("Waiting for the PC"), waiting);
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


    //  The motor turned off after the check, before the go-ahead's command
    //  runs, clears the check: the command ends not checked.
    TEST_METHOD (Verify_AfterTheMotorTurnsOff_EndsNotChecked_AndWritesNothing)
    {
        ProgramRig         rig (std::vector<Byte> (NibbleFormat::kImageByteSize, 0));
        CheckedRun         run;
        std::vector<Byte>  before = rig.Sectors();



        RunChecked (rig, 1, [&rig] ()
        {
            rig.machine.GetCpu()->ReadByte (kMotorOffSwitch);
            rig.machine.GetCpu()->WriteByte (kSpinningAddress, 0);
        }, run);

        AssertNotChecked (rig, run, before);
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
