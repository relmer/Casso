#include "Pch.h"

#include "../../EhmTestHelper.h"
#include "../PlacedProgramRig.h"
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
        BuildFn          build;
        Byte             id;
        Byte             version;
    };

    static std::vector<ModuleCase>  GetModules()
    {
        return
        {
            { L"drive test", &LinkProgram::BuildDriveTestModule, LinkProgram::kDriveTestModuleId, LinkProgram::kDriveTestModuleVersion },
            { L"step test",  &LinkProgram::BuildStepTestModule,  LinkProgram::kStepTestModuleId,  LinkProgram::kStepTestModuleVersion  },
            { L"disk scan",  &LinkProgram::BuildDiskScanModule,  LinkProgram::kDiskScanModuleId,  LinkProgram::kDiskScanModuleVersion  },
        };
    }

    //  The assembler's cache has the program and the modules, so no test's
    //  time has their assembly in it.
    TEST_CLASS_INITIALIZE (AssembleTheProgramAndModules)
    {
        std::vector<Byte>  bytes;
        std::string        errors;



        AssertSucceeded (LinkProgram::AssembleProgram (bytes, errors));

        for (const ModuleCase & module : GetModules())
        {
            AssertSucceeded (module.build (bytes, LinkChip::Acia, false), module.name);
        }
    }


    //  Runs `command` with `request` on the program on an emulated //c, then
    //  reads the results area of the module it loaded.
    static void  RunCommand (ProgramRig & rig, Byte command, std::span<const Byte> request, Byte expectedId, CassoLinkStatus & outStatus, std::vector<Byte> & outResults)
    {
        CassoLinkStatus  resultsStatus;
        Byte             id      = 0;
        Byte             version = 0;
        size_t           replies = 0;



        AssertSucceeded (rig.host->RunDriveTest (command, request, [&replies] (const CassoLinkPacket &) { replies++; }, outStatus));
        Assert::AreEqual<size_t> (0, replies, L"no reply before the Status");

        AssertSucceeded (rig.host->QueryModule (id, version));
        Assert::AreEqual<int> (expectedId, id, L"the command's module was loaded");

        AssertSucceeded (rig.host->ReadDriveTestResults (outResults, resultsStatus));
    }


    //  Each module built for `chip` has its id and version, and ends inside
    //  the module area.
    static void  AssertModulesFit (LinkChip chip)
    {
        for (const ModuleCase & module : GetModules())
        {
            std::vector<Byte>  bytes;



            AssertSucceeded (module.build (bytes, chip, false), module.name);

            Assert::IsTrue (bytes.size() > kVersionOffset, std::format (L"{}: the header", module.name).c_str());
            Assert::IsTrue (bytes.size() <= LinkProgram::kModuleLimit, std::format (L"{}: {} bytes", module.name, bytes.size()).c_str());
            Assert::AreEqual<int> (module.id,      bytes.at (kIdOffset),      std::format (L"{}: the id", module.name).c_str());
            Assert::AreEqual<int> (module.version, bytes.at (kVersionOffset), std::format (L"{}: the version", module.name).c_str());
        }
    }


    TEST_METHOD (Modules_ForTheAcia_FitTheModuleArea)      { AssertModulesFit (LinkChip::Acia); }
    TEST_METHOD (Modules_ForTheW5100_FitTheModuleArea)     { AssertModulesFit (LinkChip::W5100); }
    TEST_METHOD (Modules_ForTheCassette_FitTheModuleArea)  { AssertModulesFit (LinkChip::Cassette); }
    TEST_METHOD (Modules_ForTheNetwork_FitTheModuleArea)   { AssertModulesFit (LinkChip::Network); }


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

        PlacedProgramRig   rig (std::vector<Byte> (NibbleFormat::kImageByteSize, 0));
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
    //  disk in the drive they end before any track is read, with status 4. The
    //  drive's motor is already up to speed, so nothing waits for it.
    TEST_METHOD (StepTestAlign_WithNoDisk_EndsNoDisk)
    {
        static constexpr Byte  kStatusNoDisk = 4;

        PlacedProgramRig   rig (std::vector<Byte> {});
        const Byte         request[] = { 1 };
        CassoLinkStatus    status;
        std::vector<Byte>  results;
        Byte               id        = 0;
        Byte               version   = 0;



        AssertSucceeded (rig.host->QueryModule (id, version));
        rig.SetDriveRunning();

        RunCommand (rig, CassoLinkCodec::kStepTestAlign, request, LinkProgram::kStepTestModuleId, status, results);

        Assert::AreEqual<int> (CassoLinkHost::kErrorNotFound, status.error, L"the Status");
        Assert::AreEqual<int> (kAlignmentId,  results.at (kTestOffset),   L"the test id");
        Assert::AreEqual<int> (kStatusNoDisk, results.at (kStatusOffset), L"the test status");
    }


    TEST_METHOD (DiskScanRead_NotRunYet_EndsWithErrLink)
    {
        PlacedProgramRig   rig (std::vector<Byte> (NibbleFormat::kImageByteSize, 0));
        const Byte         request[] = { 1, 0, 34, 3 };
        CassoLinkStatus    status;
        std::vector<Byte>  results;



        RunCommand (rig, CassoLinkCodec::kDiskScanRead, request, LinkProgram::kDiskScanModuleId, status, results);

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

        PlacedProgramRig   rig (std::vector<Byte> (NibbleFormat::kImageByteSize, 0));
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


    //  The quarter-track scan's position read is in the step test module.
    TEST_METHOD (DiagnosticsModule_ForEachCommand_IsTheModuleWithIt)
    {
        PlacedProgramRig   rig (std::vector<Byte> (NibbleFormat::kImageByteSize, 0));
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
        PlacedProgramRig   rig (std::vector<Byte> (NibbleFormat::kImageByteSize, 0));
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
