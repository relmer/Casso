#include "Pch.h"
#include "FixtureProvider.h"
#include "HResultAssert.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  CDebugFixtureTests
//
//  The checked-in C fixtures: the llvm-mos programs and ELF files built by
//  scripts/BuildCFixtures.ps1, and the cc65 program with its debug file. An
//  ELF that contains a path from the machine that built it cannot be
//  reproduced elsewhere, so none may.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (CDebugFixtureTests)
{
public:

    static constexpr const char * kpszElfFixtures[] =
    {
        "Debugger/LlvmMos/bounce.sys.elf",
        "Debugger/LlvmMos/calls.sys.elf",
    };

    static constexpr const char * kpszOtherFixtures[] =
    {
        "Debugger/LlvmMos/bounce.sys",
        "Debugger/LlvmMos/calls.sys",
        "Debugger/Cc65C/bounce.bin",
        "Debugger/Cc65C/bounce.dbg",
    };

    static constexpr size_t  kElfMagicBytes            = 4;
    static constexpr Byte    kElfMagic[kElfMagicBytes] = { 0x7F, 'E', 'L', 'F' };


    static bool Contains (const std::vector<Byte> & bytes, std::string_view text)
    {
        std::string_view  view ((const char *) bytes.data(), bytes.size());

        return view.find (text) != std::string_view::npos;
    }


    TEST_METHOD (EveryFixtureFileExistsAndHasBytes)
    {
        FixtureProvider    fixtures;
        std::vector<Byte>  bytes;
        size_t             checked = 0;



        for (const char * path : kpszElfFixtures)
        {
            AssertSucceeded (fixtures.OpenFixture (path, bytes), L"an ELF fixture is missing");
            Assert::IsFalse (bytes.empty(), L"an ELF fixture is empty");
            checked++;
        }

        for (const char * path : kpszOtherFixtures)
        {
            AssertSucceeded (fixtures.OpenFixture (path, bytes), L"a fixture is missing");
            Assert::IsFalse (bytes.empty(), L"a fixture is empty");
            checked++;
        }

        Assert::AreEqual (std::size (kpszElfFixtures) + std::size (kpszOtherFixtures), checked);
    }


    TEST_METHOD (EveryLlvmMosElfIsAnElfFile)
    {
        FixtureProvider    fixtures;
        std::vector<Byte>  bytes;



        for (const char * path : kpszElfFixtures)
        {
            AssertSucceeded (fixtures.OpenFixture (path, bytes), L"an ELF fixture is missing");
            Assert::IsTrue (bytes.size() > kElfMagicBytes, L"an ELF fixture is too short");
            Assert::IsTrue (std::equal (std::begin (kElfMagic), std::end (kElfMagic), bytes.begin()),
                            L"an ELF fixture does not start with the ELF magic");
        }
    }


    TEST_METHOD (NoLlvmMosElfContainsAnAbsolutePath)
    {
        FixtureProvider    fixtures;
        std::vector<Byte>  bytes;
        size_t             checked = 0;



        for (const char * path : kpszElfFixtures)
        {
            AssertSucceeded (fixtures.OpenFixture (path, bytes), L"an ELF fixture is missing");

            Assert::IsFalse (Contains (bytes, ":\\"),   L"an ELF fixture has a drive path");
            Assert::IsFalse (Contains (bytes, "Users"), L"an ELF fixture has a user folder");
            checked++;
        }

        Assert::AreEqual (std::size (kpszElfFixtures), checked);
    }
};
