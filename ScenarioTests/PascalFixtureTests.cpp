#include "Pch.h"
#include "FixtureProvider.h"
#include "HResultAssert.h"
#include "Core/TextEncoding.h"
#include "FileTypes/DecodedFile.h"
#include "FileTypes/PascalCodefile.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  PascalFixtureTests
//
//  The checked-in Pascal programs, compiled by scripts/BuildPascalFixtures.ps1
//  with every version of Apple Pascal. No test runs a compiler.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (PascalFixtureTests)
{
public:

    static constexpr const char * kpszFixtureFolder = "Debugger/Pascal/";

    static constexpr const char * kpszVersions[] =
    {
        "1.0", "1.1", "1.2", "1.3", "Apple3-1.0", "Apple3-1.1", "Apple3-1.2",
    };

    static constexpr const char * kpszPrograms[] =
    {
        "loops", "loops2", "types", "figures", "segments", "asmcall", "errors", "tour", "layouts", "builtins", "forms",
    };

    //  The segments the programs in this folder have. Any other in a code file
    //  came from Apple's library.
    static constexpr const wchar_t * kpszSegments[] =
    {
        L"LOOPS", L"TYPES", L"FIGURES", L"SEGMENTS", L"SETUP", L"REPORT", L"ASMCALL", L"ERRORS", L"TOUR", L"LAYOUTS", L"BUILTINS", L"FORMS", L"OVERLAY",
    };

    static constexpr int  kPascalCodeKind = 2;


    static std::vector<Byte> ReadFixture (const char * version, const char * program, const char * suffix)
    {
        FixtureProvider    fixtures;
        std::vector<Byte>  bytes;
        std::string        path  = std::format ("{}{}/{}{}", kpszFixtureFolder, version, program, suffix);
        std::wstring       label = TextEncoding::NarrowToWide (path);



        AssertSucceeded (fixtures.OpenFixture (path, bytes), label.c_str());
        Assert::IsFalse (bytes.empty(), label.c_str());

        return bytes;
    }


    static DecodedFile DecodeCode (const char * version, const char * program)
    {
        std::vector<Byte>  bytes = ReadFixture (version, program, ".code");
        FileFacts          facts;
        DecodeOptions      options;
        DecodedFile        decoded;
        std::wstring       error;



        facts.type = kPascalCodeKind;

        AssertSucceeded (PascalCodefile::Decode (bytes, facts, options, decoded, error), error.c_str());

        return decoded;
    }


    TEST_METHOD (EveryProgramHasACodeFileFromEveryVersion)
    {
        size_t  checked = 0;



        for (const char * version : kpszVersions)
        {
            for (const char * program : kpszPrograms)
            {
                DecodedFile  decoded = DecodeCode (version, program);

                Assert::IsFalse (decoded.lines.empty());
                Assert::IsTrue  (decoded.notes.empty(), decoded.notes.empty() ? L"" : decoded.notes[0].c_str());
                checked++;
            }
        }

        Assert::AreEqual (std::size (kpszVersions) * std::size (kpszPrograms), checked);
    }


    TEST_METHOD (EveryListingHasTheProgramsLastLine)
    {
        size_t  checked = 0;



        for (const char * version : kpszVersions)
        {
            for (const char * program : kpszPrograms)
            {
                std::vector<Byte>  bytes = ReadFixture (version, program, ".listing.txt");
                std::string        text (bytes.begin(), bytes.end());

                Assert::AreNotEqual (std::string::npos, text.find ("1:D"));
                Assert::AreNotEqual (std::string::npos, text.rfind ("END."));
                checked++;
            }
        }

        Assert::AreEqual (std::size (kpszVersions) * std::size (kpszPrograms), checked);
    }


    TEST_METHOD (NoCodeFileHasASegmentFromApplesLibrary)
    {
        size_t  checked = 0;



        for (const char * version : kpszVersions)
        {
            for (const char * program : kpszPrograms)
            {
                DecodedFile  decoded = DecodeCode (version, program);

                for (const std::wstring & line : decoded.lines)
                {
                    size_t        colon = line.find (L": ");
                    size_t        open  = line.find (L" (");
                    std::wstring  segment;
                    bool          isOurs = false;

                    if (!line.starts_with (L"Segment ") || colon == std::wstring::npos || open == std::wstring::npos)
                    {
                        continue;
                    }

                    segment = line.substr (colon + 2, open - colon - 2);
                    isOurs  = std::ranges::any_of (kpszSegments, [&segment] (const wchar_t * name) { return segment == name; });

                    Assert::IsTrue (isOurs, line.c_str());
                    checked++;
                }
            }
        }

        Assert::AreNotEqual ((size_t) 0, checked);
    }
};
