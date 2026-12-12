#include "Pch.h"

#include "../../EhmTestHelper.h"
#include "CassoLink/LinkProgram.h"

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

            AssertSucceeded (LinkProgram::BuildDriveTestModule (module, chip));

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


    TEST_METHOD (ModuleId_IsDifferentFromTheOtherModules)
    {
        Assert::AreEqual<int> (6, LinkProgram::kDriveTestModuleId);

        for (Byte other : { LinkProgram::kCaptureModuleId, LinkProgram::kBlockModuleId, LinkProgram::kSiderModuleId })
        {
            Assert::AreNotEqual<int> (LinkProgram::kDriveTestModuleId, other);
        }
    }
};
