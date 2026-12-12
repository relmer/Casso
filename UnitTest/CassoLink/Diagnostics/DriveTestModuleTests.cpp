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
//  The drive test module as assembled for each chip: its header has module
//  id 6 and version 1, and it ends inside the module area. The Apple ///
//  build doesn't load modules, so it has no drive test module.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (DriveTestModuleTests)
{
public:

    static constexpr size_t  kIdOffset      = 2;
    static constexpr size_t  kVersionOffset = 3;


    TEST_METHOD (Module_AssemblesForEveryChip_AndFitsTheModuleArea)
    {
        size_t  built = 0;



        for (LinkChip chip : { LinkChip::Acia, LinkChip::W5100, LinkChip::Cassette, LinkChip::Network })
        {
            std::vector<Byte>  module;
            std::string        errors;
            HRESULT            hr = LinkProgram::AssembleModule (LinkProgram::GetDriveTestModuleSource(), module, errors, chip);



            Assert::IsTrue (SUCCEEDED (hr), TextEncoding::NarrowToWide (errors).c_str());
            AssertSucceeded (LinkProgram::BuildDriveTestModule (module, chip));
            Logger::WriteMessage (std::format ("chip {}: {} bytes of {}\n", (int) chip, module.size(), LinkProgram::kModuleLimit).c_str());

            Assert::IsTrue (module.size() > kVersionOffset, std::format (L"chip {}: the header", (int) chip).c_str());
            Assert::IsTrue (module.size() <= LinkProgram::kModuleLimit, std::format (L"chip {}: {} bytes", (int) chip, module.size()).c_str());
            Assert::AreEqual<int> (LinkProgram::kDriveTestModuleId,      module.at (kIdOffset),      std::format (L"chip {}: the id", (int) chip).c_str());
            Assert::AreEqual<int> (LinkProgram::kDriveTestModuleVersion, module.at (kVersionOffset), std::format (L"chip {}: the version", (int) chip).c_str());

            built++;
        }

        Assert::AreEqual<size_t> (4, built, L"chips built");
    }


    TEST_METHOD (Module_ForTheSosBuild_IsNotSupported)
    {
        std::vector<Byte>  module;
        HRESULT            hr = LinkProgram::BuildDriveTestModule (module, LinkChip::Sos);



        Assert::AreEqual<HRESULT> (HRESULT_FROM_WIN32 (ERROR_NOT_SUPPORTED), hr);
        Assert::IsTrue (module.empty(), L"no bytes for the Apple /// build");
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
        Assert::AreEqual<int> (6, LinkProgram::kDriveTestModuleId);

        for (Byte other : { LinkProgram::kCaptureModuleId, LinkProgram::kBlockModuleId, LinkProgram::kSiderModuleId })
        {
            Assert::AreNotEqual<int> (LinkProgram::kDriveTestModuleId, other);
        }
    }
};
