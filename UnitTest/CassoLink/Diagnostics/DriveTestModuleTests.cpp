#include "Pch.h"

#include "../../EhmTestHelper.h"
#include "../ProgramRig.h"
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
    TEST_METHOD (StepTestStep_NotRunYet_EndsWithErrLink)
    {
        const Byte         request[] = { 1, 0, 0, 139 };
        CassoLinkStatus    status;
        std::vector<Byte>  results;



        RunCommand (CassoLinkCodec::kStepTestStep, request, LinkProgram::kStepTestModuleId, status, results);

        Assert::AreEqual<int> (CassoLinkHost::kErrorLink, status.error, L"the Status");
        Assert::AreEqual<int> (kStepTestId,      results.at (kTestOffset),   L"the test id");
        Assert::AreEqual<int> (kStatusNotRunYet, results.at (kStatusOffset), L"the test status");
    }


    TEST_METHOD (StepTestAlign_NotRunYet_EndsWithErrLink)
    {
        const Byte         request[] = { 1 };
        CassoLinkStatus    status;
        std::vector<Byte>  results;



        RunCommand (CassoLinkCodec::kStepTestAlign, request, LinkProgram::kStepTestModuleId, status, results);

        Assert::AreEqual<int> (CassoLinkHost::kErrorLink, status.error, L"the Status");
        Assert::AreEqual<int> (kAlignmentId,     results.at (kTestOffset),   L"the test id");
        Assert::AreEqual<int> (kStatusNotRunYet, results.at (kStatusOffset), L"the test status");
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
