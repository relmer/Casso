#include "Pch.h"
#include "PascalGuestRig.h"
#include "Debugger/Pascal/PascalDeclarationParser.h"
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

    static constexpr const char  * kPrograms[] = { "asmcall", "builtins", "errors", "figures", "forms", "layouts", "loops", "loops2", "segments", "tour", "types" };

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

    //  Each digit of the listing's statements changed in turn, with the same
    //  length. The check doesn't look at a GOTO's label or a set's constants, and a
    //  number can be one the compiler has in the statement's code too, so a few are
    //  not found.
    TEST_METHOD (AnEditThatChangesNoLength_DoesNotMatch)
    {
        constexpr int  kMissedPercent = 10;
        constexpr int  kPercent       = 100;



        for (const PascalSystem & system : s_kPascalSystems)
        {
            Loaded                        loaded;
            PascalListingCheck::Segments  segments;
            std::string                   reason;
            std::string                   missed;
            int                           changes = 0;
            int                           misses  = 0;



            Load (system, "loops", loaded);

            for (PascalListingLine & line : loaded.listing.lines)
            {
                const std::string  text = line.text;



                for (size_t i = 0; i < text.size() && !line.isDeclaration; i++)
                {
                    if (!isdigit ((Byte) text[i]) || (i > 0 && isalnum ((Byte) text[i - 1])))
                    {
                        continue;
                    }

                    line.text    = text;
                    line.text[i] = (text[i] == '9') ? '8' : (char) (text[i] + 1);
                    changes++;

                    if (PascalListingCheck::TryMatch (loaded.listing, loaded.code, segments, reason))
                    {
                        misses++;
                        missed += line.text + "\n";
                    }
                }

                line.text = text;
            }

            Assert::IsTrue (changes > 0, system.GetLabel().c_str());
            Assert::IsTrue (misses * kPercent <= changes * kMissedPercent, TextEncoding::NarrowToWide (missed).c_str());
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

    //  Every declaration is read, each variable is at the word the listing has,
    //  and a procedure has as many words of parameters as in its code. Its data
    //  can have words more, which the compiler adds for a FOR or a WITH.
    TEST_METHOD (EveryDeclaration_IsReadAndPlaced)
    {
        int          variables = 0;
        std::string  failures;



        for (const PascalSystem & system : s_kPascalSystems)
        {
            for (const char * program : kPrograms)
            {
                Loaded              loaded;
                PascalDeclarations  declarations;
                std::string         label        = std::format ("{} {}", system.GetText(), program);



                Load (system, program, loaded);
                declarations = PascalDeclarationParser::Parse (loaded.listing);

                for (const std::string & problem : declarations.problems)
                {
                    failures += std::format ("{}: {}\n", label, problem);
                }

                for (const PascalScope & scope : declarations.scopes)
                {
                    const PascalCodeSegment    * segment   = loaded.image.FindSegment (scope.segment);
                    const PascalCodeProcedure  * procedure = (segment != nullptr) ? segment->FindProcedure (scope.procedure) : nullptr;
                    int                          size      = scope.dataSize * 2;



                    variables += (int) scope.variables.size();

                    if (procedure == nullptr || procedure->isAssembly || scope.isGlobal)
                    {
                        continue;
                    }

                    if (scope.parameterSize * 2 != procedure->parameterBytes || size > procedure->dataBytes)
                    {
                        failures += std::format ("{}: {} has {} and {} bytes, not {} and {}\n", label, scope.identifier, scope.parameterSize * 2, size, procedure->parameterBytes, procedure->dataBytes);
                    }
                }
            }
        }

        Assert::IsTrue   (variables > 0);
        Assert::AreEqual (std::string(), failures, TextEncoding::NarrowToWide (failures).c_str());
    }
};
