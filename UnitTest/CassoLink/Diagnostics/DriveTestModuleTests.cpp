#include "Pch.h"

#include "../../EhmTestHelper.h"
#include "../ProgramRig.h"
#include "../../EmuTests/TextScreenScraper.h"
#include "FakeDiskCheck.h"
#include "CassoLink/Diagnostics/DiskCheckGate.h"
#include "CassoLink/CassoLinkCodec.h"
#include "CassoLink/CassoLinkHost.h"
#include "CassoLink/LinkProgram.h"
#include "Core/TextEncoding.h"
#include "Machines/Apple2/Common/NibbleFormat.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestModuleTests
//
//  The diagnostics modules as assembled for each chip: the drive test, step
//  test and disk scan modules. Each header has the module's id and version,
//  and each module ends inside the module area. The Apple /// build doesn't
//  load modules, so it has none of them.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (DriveTestModuleTests)
{
public:

    static constexpr size_t  kIdOffset      = 2;
    static constexpr size_t  kVersionOffset = 3;
    static constexpr size_t  kChipCount     = 4;
    static constexpr size_t  kModuleCount   = 3;

    //  The results area header's test id and status for a command the
    //  module lists but doesn't run yet.
    static constexpr size_t  kTestOffset      = 0;
    static constexpr size_t  kStatusOffset    = 1;
    static constexpr Byte    kStatusNotRunYet = 6;
    static constexpr Byte    kStepTestId      = 5;
    static constexpr Byte    kAlignmentId     = 6;
    static constexpr Byte    kSectorScanId    = 7;

    using BuildFn = HRESULT (*) (std::vector<Byte> & outModule, LinkChip chip, bool faults);

    struct ModuleCase
    {
        const wchar_t  * name;
        std::string      source;
        BuildFn          build;
        Byte             id;
        Byte             version;
    };

    static std::vector<ModuleCase>  GetModules()
    {
        return
        {
            { L"drive test", LinkProgram::GetDriveTestModuleSource(), &LinkProgram::BuildDriveTestModule, LinkProgram::kDriveTestModuleId, LinkProgram::kDriveTestModuleVersion },
            { L"step test",  LinkProgram::GetStepTestModuleSource(),  &LinkProgram::BuildStepTestModule,  LinkProgram::kStepTestModuleId,  LinkProgram::kStepTestModuleVersion  },
            { L"disk scan",  LinkProgram::GetDiskScanModuleSource(),  &LinkProgram::BuildDiskScanModule,  LinkProgram::kDiskScanModuleId,  LinkProgram::kDiskScanModuleVersion  },
        };
    }

    //  Runs `command` with `request` on the program on an emulated //c, then
    //  reads the results area of the module it loaded.
    static void  RunCommand (Byte command, std::span<const Byte> request, Byte expectedId, CassoLinkStatus & outStatus, std::vector<Byte> & outResults)
    {
        ProgramRig         rig (std::vector<Byte> (NibbleFormat::kImageByteSize, 0));
        CassoLinkStatus    resultsStatus;
        Byte               id      = 0;
        Byte               version = 0;
        size_t             replies = 0;



        AssertSucceeded (rig.host->RunDriveTest (command, request, [&replies] (const CassoLinkPacket &) { replies++; }, outStatus));
        Assert::AreEqual<size_t> (0, replies, L"no reply before the Status");

        AssertSucceeded (rig.host->QueryModule (id, version));
        Assert::AreEqual<int> (expectedId, id, L"the command's module was loaded");

        AssertSucceeded (rig.host->ReadDriveTestResults (outResults, resultsStatus));
    }


    TEST_METHOD (Module_AssemblesForEveryChip_AndFitsTheModuleArea)
    {
        size_t  built = 0;



        for (const ModuleCase & module : GetModules())
        {
            for (LinkChip chip : { LinkChip::Acia, LinkChip::W5100, LinkChip::Cassette, LinkChip::Network })
            {
                std::vector<Byte>  bytes;
                std::string        errors;
                HRESULT            hr = LinkProgram::AssembleModule (module.source, bytes, errors, chip);



                Assert::IsTrue (SUCCEEDED (hr), TextEncoding::NarrowToWide (errors).c_str());
                AssertSucceeded (module.build (bytes, chip, false));
                Logger::WriteMessage (std::format (L"{}, chip {}: {} bytes of {}\n", module.name, (int) chip, bytes.size(), LinkProgram::kModuleLimit).c_str());

                Assert::IsTrue (bytes.size() > kVersionOffset, std::format (L"{}, chip {}: the header", module.name, (int) chip).c_str());
                Assert::IsTrue (bytes.size() <= LinkProgram::kModuleLimit, std::format (L"{}, chip {}: {} bytes", module.name, (int) chip, bytes.size()).c_str());
                Assert::AreEqual<int> (module.id,      bytes.at (kIdOffset),      std::format (L"{}, chip {}: the id", module.name, (int) chip).c_str());
                Assert::AreEqual<int> (module.version, bytes.at (kVersionOffset), std::format (L"{}, chip {}: the version", module.name, (int) chip).c_str());

                built++;
            }
        }

        Assert::AreEqual<size_t> (kChipCount * kModuleCount, built, L"modules built");
    }


    TEST_METHOD (Module_ForTheSosBuild_IsNotSupported)
    {
        for (const ModuleCase & module : GetModules())
        {
            std::vector<Byte>  bytes;
            HRESULT            hr = module.build (bytes, LinkChip::Sos, false);



            Assert::AreEqual<HRESULT> (HRESULT_FROM_WIN32 (ERROR_NOT_SUPPORTED), hr, module.name);
            Assert::IsTrue (bytes.empty(), module.name);
        }
    }


    //  The stepper test, the alignment reads and the sector scan are listed
    //  in their modules and not run yet: each loads its module and ends with
    //  a Status of ERRLINK, and the results area's header has the test's id
    //  and status 6.
    //  The stepper test writes, so without a disk check it ends before it
    //  writes, as format and verify does.
    TEST_METHOD (StepTestStep_WithoutADiskCheck_EndsNotChecked_AndWritesNothing)
    {
        static constexpr Byte  kStatusNotChecked = 7;

        ProgramRig         rig (std::vector<Byte> (NibbleFormat::kImageByteSize, 0));
        const Byte         request[] = { 1, 0, 0, 34 };
        CassoLinkStatus    status;
        CassoLinkStatus    resultsStatus;
        std::vector<Byte>  results;
        std::vector<Byte>  before;
        std::vector<Byte>  after;
        size_t             replies   = 0;



        before = rig.Sectors();

        AssertSucceeded (rig.host->RunDriveTest (CassoLinkCodec::kStepTestStep, request, [&replies] (const CassoLinkPacket &) { replies++; }, status));
        AssertSucceeded (rig.host->ReadDriveTestResults (results, resultsStatus));

        Assert::AreEqual<size_t> (0, replies, L"no position is tested");
        Assert::AreEqual<int> (CassoLinkHost::kErrorWriteProtected, status.error, L"the Status");
        Assert::AreEqual<int> (kStepTestId,       results.at (kTestOffset),   L"the test id");
        Assert::AreEqual<int> (kStatusNotChecked, results.at (kStatusOffset), L"the test status");
        Assert::IsFalse (rig.machine.GetDiskStore().GetImage (ProgramRig::kSlot, 0)->IsDirty(), L"the disk has no writes");

        after = rig.Sectors();
        Assert::IsTrue (before == after, L"the disk's sectors are the same");
    }


    //  The alignment reads write nothing and need no disk check. With no
    //  disk in the drive they end before any track is read, with status 4.
    TEST_METHOD (StepTestAlign_WithNoDisk_EndsNoDisk)
    {
        static constexpr Byte  kStatusNoDisk = 4;

        const Byte         request[] = { 2 };
        CassoLinkStatus    status;
        std::vector<Byte>  results;



        RunCommand (CassoLinkCodec::kStepTestAlign, request, LinkProgram::kStepTestModuleId, status, results);

        Assert::AreEqual<int> (CassoLinkHost::kErrorNotFound, status.error, L"the Status");
        Assert::AreEqual<int> (kAlignmentId,  results.at (kTestOffset),   L"the test id");
        Assert::AreEqual<int> (kStatusNoDisk, results.at (kStatusOffset), L"the test status");
    }


    TEST_METHOD (DiskScanRead_NotRunYet_EndsWithErrLink)
    {
        const Byte         request[] = { 1, 0, 34, 3 };
        CassoLinkStatus    status;
        std::vector<Byte>  results;



        RunCommand (CassoLinkCodec::kDiskScanRead, request, LinkProgram::kDiskScanModuleId, status, results);

        Assert::AreEqual<int> (CassoLinkHost::kErrorLink, status.error, L"the Status");
        Assert::AreEqual<int> (kSectorScanId,    results.at (kTestOffset),   L"the test id");
        Assert::AreEqual<int> (kStatusNotRunYet, results.at (kStatusOffset), L"the test status");
    }


    //  Each diagnostics module's buffers after its bytes end inside the
    //  module area, below the program's tables at its end. Each module has
    //  the disk check's buffers.
    TEST_METHOD (DriveTestBuffers_EndInsideTheModuleArea)
    {
        std::unordered_map<std::string, Word>  symbols;
        std::vector<Byte>                      bytes;
        std::string                            errors;
        size_t                                 checked   = 0;
        const std::string                      sources[] = { LinkProgram::GetDriveTestModuleSource(), LinkProgram::GetStepTestModuleSource(), LinkProgram::GetDiskScanModuleSource() };



        for (const std::string & source : sources)
        {
            for (LinkChip chip : { LinkChip::Acia, LinkChip::W5100, LinkChip::Cassette, LinkChip::Network })
            {
                HRESULT  assembled = LinkProgram::AssembleModule (source, bytes, errors, chip, false, &symbols);

                Assert::IsTrue (SUCCEEDED (assembled), TextEncoding::NarrowToWide (errors).c_str());
                Assert::IsTrue (symbols.contains ("DTEND"), L"the buffers' end");

                Logger::WriteMessage (std::format (L"module {}, chip {}: {} bytes, buffers end at ${:04X}\n", (int) bytes.at (2), (int) chip, bytes.size(), symbols["DTEND"]).c_str());
                Assert::IsTrue (bytes.size() <= LinkProgram::kModuleLimit, std::format (L"chip {}", (int) chip).c_str());
                Assert::IsTrue ((size_t) symbols["DTEND"] <= LinkProgram::kModuleAddress + LinkProgram::kModuleLimit, std::format (L"chip {}", (int) chip).c_str());

                checked++;
            }
        }

        Assert::AreEqual<size_t> (std::size (sources) * kChipCount, checked, L"modules and chips checked");
    }


    //  A format and verify that isn't read only, sent with no disk check and
    //  go-ahead, ends with status 7 and ERRPROTECT before the motor starts,
    //  and the disk has no writes.
    TEST_METHOD (Verify_WithoutADiskCheck_EndsNotChecked_AndWritesNothing)
    {
        static constexpr Byte  kStatusNotChecked = 7;
        static constexpr Byte  kVerifyId         = 2;

        ProgramRig         rig (std::vector<Byte> (NibbleFormat::kImageByteSize, 0));
        const Byte         request[] = { 1, 0, 34, 1, 0 };
        CassoLinkStatus    status;
        CassoLinkStatus    resultsStatus;
        std::vector<Byte>  results;
        std::vector<Byte>  before;
        std::vector<Byte>  after;
        size_t             replies   = 0;



        before = rig.Sectors();

        AssertSucceeded (rig.host->RunDriveTest (CassoLinkCodec::kDriveTestVerify, request, [&replies] (const CassoLinkPacket &) { replies++; }, status));
        AssertSucceeded (rig.host->ReadDriveTestResults (results, resultsStatus));

        Assert::AreEqual<size_t> (0, replies, L"no track is tested");
        Assert::AreEqual<int> (CassoLinkHost::kErrorWriteProtected, status.error, L"the Status");
        Assert::AreEqual<int> (kVerifyId,         results.at (kTestOffset),   L"the test id");
        Assert::AreEqual<int> (kStatusNotChecked, results.at (kStatusOffset), L"the test status");
        Assert::IsFalse (rig.machine.GetDiskStore().GetImage (ProgramRig::kSlot, 0)->IsDirty(), L"the disk has no writes");

        after = rig.Sectors();
        Assert::IsTrue (before == after, L"the disk's sectors are the same");
    }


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


    //  The quarter-track scan's position read is in the step test module.
    TEST_METHOD (DiagnosticsModule_ForEachCommand_IsTheModuleWithIt)
    {
        ProgramRig         rig (std::vector<Byte> (NibbleFormat::kImageByteSize, 0));
        std::vector<Byte>  module;



        for (Byte command : { CassoLinkCodec::kDriveTestScan, CassoLinkCodec::kStepTestStep, CassoLinkCodec::kStepTestAlign })
        {
            AssertSucceeded (rig.host->BuildDiagnosticsModule (command, module));
            Assert::AreEqual<int> (LinkProgram::kStepTestModuleId, module.at (kIdOffset), std::format (L"command ${:02X}", command).c_str());
        }

        AssertSucceeded (rig.host->BuildDiagnosticsModule (CassoLinkCodec::kDiskScanRead, module));
        Assert::AreEqual<int> (LinkProgram::kDiskScanModuleId, module.at (kIdOffset), L"the sector scan");

        for (Byte command : { CassoLinkCodec::kDriveTestSpeed, CassoLinkCodec::kDriveTestVerify })
        {
            AssertSucceeded (rig.host->BuildDiagnosticsModule (command, module));
            Assert::AreEqual<int> (LinkProgram::kDriveTestModuleId, module.at (kIdOffset), std::format (L"command ${:02X}", command).c_str());
        }
    }


    //  The module loaded into the program on an emulated //c: Send results
    //  sends the results area, zeros before any test, as its pages, each
    //  with its CRC, and then a Status with no error.
    TEST_METHOD (SendResults_OnTheProgram_SendsEveryPageAndAStatus)
    {
        ProgramRig         rig (std::vector<Byte> (NibbleFormat::kImageByteSize, 0));
        std::vector<Byte>  module;
        std::vector<Byte>  results;
        CassoLinkStatus    status;
        Byte               id      = 0;
        Byte               version = 0;



        AssertSucceeded (rig.host->BuildDriveTestModule (module));
        AssertSucceeded (rig.host->EnsureModule (module));
        AssertSucceeded (rig.host->QueryModule (id, version));
        Assert::AreEqual<int> (LinkProgram::kDriveTestModuleId, id, L"the module loaded");

        AssertSucceeded (rig.host->ReadDriveTestResults (results, status));

        Assert::AreEqual<size_t> (CassoLinkHost::kDriveTestResultsPages * CassoLinkCodec::kPageSize, results.size());
        Assert::IsTrue (std::all_of (results.begin(), results.end(), [] (Byte b) { return b == 0; }), L"no test has run");
        Assert::AreEqual<int> (0, status.error, L"the Status has no error");
        Assert::AreEqual<int> ((int) CassoLinkHost::kDriveTestResultsPages, status.done, L"its count is the pages sent");

        AssertSucceeded (rig.host->QueryModule (id, version));
        Assert::AreEqual<int> (LinkProgram::kDriveTestModuleId, id, L"the module stays loaded");
    }


    TEST_METHOD (ModuleId_IsDifferentFromTheOtherModules)
    {
        static constexpr Byte  kDriveTestId = 6;
        static constexpr Byte  kStepTestId  = 7;
        static constexpr Byte  kDiskScanId  = 8;



        Assert::AreEqual<int> (kDriveTestId, LinkProgram::kDriveTestModuleId);
        Assert::AreEqual<int> (kStepTestId,  LinkProgram::kStepTestModuleId);
        Assert::AreEqual<int> (kDiskScanId,  LinkProgram::kDiskScanModuleId);

        for (Byte other : { LinkProgram::kCaptureModuleId, LinkProgram::kBlockModuleId, LinkProgram::kSiderModuleId })
        {
            Assert::AreNotEqual<int> (LinkProgram::kDriveTestModuleId, other);
            Assert::AreNotEqual<int> (LinkProgram::kStepTestModuleId,  other);
            Assert::AreNotEqual<int> (LinkProgram::kDiskScanModuleId,  other);
        }
    }
};
