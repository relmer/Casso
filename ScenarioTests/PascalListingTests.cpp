#include "Pch.h"
#include "PascalGuestRig.h"
#include "Debugger/Pascal/PCodeCalleeTable.h"
#include "Debugger/Pascal/PascalListingCheck.h"
#include "Debugger/Pascal/PascalListingLines.h"
#include "Debugger/Pascal/PascalListingReader.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  PascalListingTests
//
//  The compilers' listings of the fixture programs, in every version, against the
//  code files the same compiles wrote.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (PascalListingTests)
{
public:

    static constexpr const char  * kPrograms[] = { "asmcall", "errors", "figures", "loops", "loops2", "segments", "tour", "types" };

    struct Loaded
    {
        PascalListing                           listing;
        PascalCodeImage                         image;
        std::vector<const PascalCodeSegment *>  code;
        PCodeCalleeTable                        callees;
    };

    static void Load (const PascalSystem & system, const char * program, Loaded & outLoaded)
    {
        std::vector<Byte>  bytes = PascalGuestRig::ReadFixture (system, program, ".listing.txt");
        std::string        error;
        HRESULT            hr    = PascalListingReader::Read (std::string (bytes.begin(), bytes.end()), outLoaded.listing, error);



        AssertSucceeded (hr, TextEncoding::NarrowToWide (std::format ("{} {}: {}", system.GetText(), program, error)).c_str());
        outLoaded.image = PascalGuestRig::ReadCode (system, program);

        for (const PascalCodeSegment & segment : outLoaded.image.GetSegments())
        {
            outLoaded.code.push_back (&segment);
            outLoaded.callees.AddSegment (segment);
        }
    }

    TEST_METHOD (EveryListing_MatchesItsCodeFile)
    {
        int          listings = 0;
        std::string  failures;



        for (const PascalSystem & system : s_kPascalSystems)
        {
            for (const char * program : kPrograms)
            {
                Loaded                        loaded;
                PascalListingCheck::Segments  segments;
                std::string                   reason;
                bool                          isMatch  = false;



                Load (system, program, loaded);
                isMatch   = PascalListingCheck::TryMatch (loaded.listing, loaded.code, segments, reason);
                failures += isMatch ? "" : std::format ("{} {}: {}\n", system.GetText(), program, reason);
                listings++;
            }
        }

        Assert::AreEqual ((int) (std::size (s_kPascalSystems) * std::size (kPrograms)), listings);
        Assert::AreEqual (std::string(), failures, TextEncoding::NarrowToWide (failures).c_str());
    }

    TEST_METHOD (AnotherProgramsListing_DoesNotMatch)
    {
        for (const PascalSystem & system : s_kPascalSystems)
        {
            Loaded                        first;
            Loaded                        second;
            PascalListingCheck::Segments  segments;
            std::string                   reason;



            Load (system, "loops",  first);
            Load (system, "loops2", second);

            Assert::IsTrue  (PascalListingCheck::IsSameProgram (first.listing, second.code), system.GetLabel().c_str());
            Assert::IsFalse (PascalListingCheck::TryMatch (first.listing, second.code, segments, reason), system.GetLabel().c_str());
            Assert::IsFalse (reason.empty(), system.GetLabel().c_str());
        }
    }

    //  Every instruction of a procedure is some line's, and each line's code
    //  starts where the evaluation stack is empty.
    TEST_METHOD (EveryInstruction_IsOfALine)
    {
        int  procedures = 0;



        for (const PascalSystem & system : s_kPascalSystems)
        {
            for (const char * program : kPrograms)
            {
                Loaded                        loaded;
                PascalListingCheck::Segments  segments;
                std::string                   reason;



                Load (system, program, loaded);
                PascalListingCheck::TryMatch (loaded.listing, loaded.code, segments, reason);

                for (const auto & [number, code] : segments)
                {
                    std::vector<PascalLineRange>  ranges;
                    std::map<int, int>            ends;



                    PascalListingLines::AddRanges (loaded.listing, number, *code, loaded.callees, ranges);

                    for (const PascalLineRange & range : ranges)
                    {
                        int  & end = ends[range.first.procedure];

                        Assert::AreEqual (end, range.first.offset, std::format (L"{}: line {}", system.GetLabel(), range.line).c_str());
                        end = range.end;
                    }

                    for (const auto & [procedure, end] : ends)
                    {
                        const PascalCodeProcedure  * found = code->FindProcedure (procedure);

                        Assert::AreEqual ((int) (found->end - found->enter), end, system.GetLabel().c_str());
                        procedures++;
                    }
                }
            }
        }

        Assert::IsTrue (procedures > 0);
    }
};
