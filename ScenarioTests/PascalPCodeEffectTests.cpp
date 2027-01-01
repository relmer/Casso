#include "Pch.h"

#include "PascalGuestRig.h"
#include "Debugger/Pascal/PCodeEffect.h"
#include "Debugger/Pascal/PascalCodeImage.h"
#include "Debugger/Pascal/PascalView.h"


using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  PascalPCodeEffectTests
//
//  The result that is worked out for each p-code instruction, against what Apple's
//  interpreter does when the instruction runs.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (PascalPCodeEffectTests)
{
public:

    static constexpr int  kProgram  = 1;     // the segment of a program
    static constexpr int  kLongs    = 4;     // the procedure of "builtins" that isn't run
    static constexpr int  kSteps    = 250;   // in each procedure
    static constexpr int  kMostBad  = 3;     // the differences listed for each opcode

    //  A step that runs longer is at a program's error message, which waits for a
    //  key.
    static constexpr uint64_t  kStepBudget = 20'000'000;

    struct Tally
    {
        int                       right   = 0;
        int                       unknown = 0;
        int                       wrong   = 0;
        std::vector<std::string>  examples;
    };

    static std::string GetText (const std::vector<Word> & words)
    {
        std::string  text;



        for (Word word : words)
        {
            text += std::format (" {:04X}", word);
        }

        return text;
    }

    //  The stack as the result has it: what was pushed, over the words that the
    //  instruction didn't take.
    static std::vector<Word> GetExpectedStack (const PascalView & before, const PCodeEffect::Result & effect)
    {
        std::vector<Word>  stack;
        size_t             taken = 0;



        for (size_t i = effect.results.size(); i > 0; i--)
        {
            std::vector<Word>  words = effect.results[i - 1].GetStackWords();



            if (effect.results[i - 1].kind == PCodeEffect::Kind::Stack)
            {
                stack.insert (stack.end(), words.begin(), words.end());
            }
        }

        for (const PCodeEffect::Value & input : effect.inputs)
        {
            taken += (input.kind == PCodeEffect::Kind::Stack) ? input.GetStackWords().size() : 0;
        }

        for (size_t i = taken; i < before.stack.size(); i++)
        {
            stack.push_back (before.stack[i].value);
        }

        return stack;
    }

    static std::string Compare (const PascalView & before, const PascalView & after, const PCodeEffect::Result & effect, const PCodeTouches::ReadWord & readWord, int next, bool isPacked)
    {
        std::vector<Word>  expected = GetExpectedStack (before, effect);
        std::vector<Word>  actual;
        int                offset   = effect.target.value_or (next);



        for (const PascalStackWord & word : after.stack)
        {
            actual.push_back (word.value);
        }

        //  Only the low byte of the first bit of a packed field counts.
        if (isPacked && !expected.empty() && !actual.empty())
        {
            actual.front() &= 0xFF;
        }

        if (expected != actual)
        {
            return std::format ("stack{}, expected{}", GetText (actual), GetText (expected));
        }

        if (after.frames.front().position.offset != offset)
        {
            return std::format ("offset {}, expected {}", after.frames.front().position.offset, offset);
        }

        for (const PCodeEffect::Value & value : effect.results)
        {
            size_t  bytes = (value.format == PCodeEffect::Format::Byte)   ? 1
                          : (value.format == PCodeEffect::Format::String) ? (size_t) (value.words.front() & 0xFF) + 1
                          :                                                 value.words.size() * 2;



            for (size_t i = 0; i < bytes && value.kind != PCodeEffect::Kind::Stack; i++)
            {
                Word  word = 0;



                Assert::IsTrue (readWord ((Word) (value.address + i), word));

                if ((word & 0xFF) != ((value.words[i / 2] >> (8 * (i % 2))) & 0xFF))
                {
                    return std::format ("byte {} at {:04X} is {:02X}, expected{}", i, value.address, word & 0xFF, GetText (value.words));
                }
            }
        }

        return std::string();
    }

    //  The breakpoints on the first instruction of each procedure that hasn't run.
    static void SetBreakpoints (PascalGuestRig & guest, const PascalCodeImage & image, const std::set<int> & visited)
    {
        guest.rig.RunOk ("BPC *");

        for (const PascalCodeProcedure & procedure : image.FindSegment (kProgram)->procedures)
        {
            if (!procedure.isAssembly && !procedure.isDamaged && !visited.contains (procedure.number))
            {
                guest.rig.RunOk (std::format ("BP PASCAL {}.{}", kProgram, procedure.number));
            }
        }
    }

    //  The instruction at the stop, or nothing outside the program.
    static std::optional<PCodeLine> GetInstruction (const PascalView & view)
    {
        const PascalPosition     & position = view.frames.front().position;
        const PascalSegmentView  * segment  = view.FindSegment (position.segment);
        std::vector<PCodeLine>     lines;
        size_t                     at       = 0;



        if (position.segment != kProgram || segment == nullptr || segment->code == nullptr)
        {
            return std::nullopt;
        }

        segment->code->GetInstructions (position.procedure, lines);
        at = PCodeTouches::FindLine (lines, position.offset);

        return (at < lines.size()) ? std::optional<PCodeLine> (lines[at]) : std::nullopt;
    }

    //  The procedure LONGS ends the program with an integer overflow, so its first
    //  instruction goes to its return, which is also a check of the register that is
    //  set.
    static void PassOver (PascalGuestRig & guest, const PascalView & view)
    {
        const PascalPosition              & position = view.frames.front().position;
        std::vector<PCodeLine>              lines;
        std::shared_ptr<const PascalView>   after;
        size_t                              last     = 0;



        view.FindSegment (position.segment)->code->GetInstructions (position.procedure, lines);

        for (const PCodeLine & line : lines)
        {
            last = (line.mnemonic == "RNP") ? line.offset : last;
        }

        guest.rig.RunOk (std::format ("PASCAL SET IPC {:X}", view.registers.Get (PascalRegister::Ipc) + last - position.offset));

        after = guest.rig.session.GetPascalView();
        Assert::AreEqual (last, (size_t) after->frames.front().position.offset, L"the next instruction is not the one set");
    }

    static void CheckProgram (const PascalSystem & system, const char * program, int skip, std::map<std::string, Tally> & ioTallies)
    {
        PascalGuestRig                     guest    (system, program);
        PascalCodeImage                    image    = PascalGuestRig::ReadCode (system, program);
        PCodeTouches::ReadWord             readWord = [&guest] (Word address, Word & outValue) { return guest.rig.session.GetPascal().GetMachine().GetMemory().TryPeekDataWord (address, outValue); };
        std::shared_ptr<const PascalView>  before;
        std::set<int>                      visited;
        int                                steps    = 0;



        guest.RunToProgram (image);
        guest.rig.session.SetBudget (kStepBudget);
        guest.rig.RunOk ("PASCAL STEP PCODE");
        guest.rig.RunOk ("T");

        for (;;)
        {
            std::optional<PCodeLine>  line;



            before = guest.rig.session.GetPascalView();
            line   = (before != nullptr && !before->frames.empty()) ? GetInstruction (*before) : std::nullopt;

            if (line.has_value() && visited.insert (before->frames.front().position.procedure).second)
            {
                SetBreakpoints (guest, image, visited);
                steps = 0;
            }

            if (line.has_value() && before->frames.front().position.procedure == skip && line->offset == 0)
            {
                PassOver (guest, *before);
                continue;
            }

            //  The end of the program isn't run.
            if (line.has_value() && before->frames.front().position.procedure == 1 && (line->mnemonic == "XIT" || line->mnemonic == "RNP" || line->mnemonic == "RBP"))
            {
                break;
            }

            if (!line.has_value() || steps++ >= kSteps)
            {
                guest.rig.RunOk ("G");

                if (guest.rig.LastStop().reason != StopReason::Breakpoint)
                {
                    break;
                }

                continue;
            }

            if (!CheckStep (guest, *before, *line, readWord, ioTallies))
            {
                break;
            }
        }
    }

    //  One instruction, run by the interpreter. The system's procedures are
    //  stepped over. False when the program waits, or is at its end.
    static bool CheckStep (PascalGuestRig & guest, const PascalView & before, const PCodeLine & line, const PCodeTouches::ReadWord & readWord, std::map<std::string, Tally> & ioTallies)
    {
        std::optional<PCodeEffect::Result>  effect = PCodeEffect::Find (before, readWord);
        std::shared_ptr<const PascalView>   after;
        bool                                isOver = line.mnemonic == "CXP" || line.mnemonic == "CSP";
        bool                                isKind = isOver || line.mnemonic == "EQU" || line.mnemonic == "NEQ" || line.mnemonic == "LES" || line.mnemonic == "LEQ" || line.mnemonic == "GRT" || line.mnemonic == "GEQ";
        Tally                             & tally  = ioTallies[line.mnemonic + (isKind ? " " + line.operand.substr (0, 4) : "")];
        std::string                         bad;



        guest.rig.RunOk (isOver ? "P" : "T");
        after = guest.rig.session.GetPascalView();

        if (guest.rig.LastStop().reason != StopReason::PascalStep && guest.rig.LastStop().reason != StopReason::Breakpoint)
        {
            return false;
        }

        if (!effect.has_value() || !effect->isKnown || after == nullptr || after->frames.empty())
        {
            tally.unknown++;
            return true;
        }

        bad = Compare (before, *after, *effect, readWord, (int) (line.offset + line.bytes.size()), line.mnemonic == "IXP");

        tally.right += bad.empty() ? 1 : 0;
        tally.wrong += bad.empty() ? 0 : 1;

        if (!bad.empty() && tally.examples.size() < kMostBad)
        {
            tally.examples.push_back (std::format ("{} {} at {}: {} (before{})", line.mnemonic, line.operand, line.offset, bad, GetStackText (before)));
        }

        return true;
    }

    static std::string GetStackText (const PascalView & view)
    {
        std::vector<Word>  words;



        for (const PascalStackWord & word : view.stack)
        {
            words.push_back (word.value);
        }

        return GetText (words);
    }

    static void CheckResults (const PascalSystem & system, const char * program, int skip)
    {
        std::map<std::string, Tally>  tallies;
        std::string                   report;
        int                           wrong = 0;



        CheckProgram (system, program, skip, tallies);

        for (const auto & [opcode, tally] : tallies)
        {
            wrong  += tally.wrong;
            report += std::format ("{}: {} right, {} wrong, {} with no result\n", opcode, tally.right, tally.wrong, tally.unknown);

            for (const std::string & example : tally.examples)
            {
                report += "    " + example + "\n";
            }
        }

        Logger::WriteMessage (report.c_str());
        Assert::AreEqual (0, wrong, TextEncoding::NarrowToWide (system.GetText() + "\n" + report).c_str());
    }

    TEST_METHOD (TypesOnPascal13)                   { CheckResults (s_kPascalSystems[4], "types",    0); }
    TEST_METHOD (BuiltinsOnPascal13)                { CheckResults (s_kPascalSystems[4], "builtins", kLongs); }
    TEST_METHOD (FormsOnPascal13)                   { CheckResults (s_kPascalSystems[4], "forms",    0); }
    TEST_METHOD (LayoutsOnPascal13)                 { CheckResults (s_kPascalSystems[4], "layouts",  0); }

    TEST_METHOD (TypesOnPascal13128K)               { CheckResults (s_kPascalSystems[5], "types",    0); }
    TEST_METHOD (BuiltinsOnPascal13128K)            { CheckResults (s_kPascalSystems[5], "builtins", kLongs); }
    TEST_METHOD (FormsOnPascal13128K)               { CheckResults (s_kPascalSystems[5], "forms",    0); }
    TEST_METHOD (LayoutsOnPascal13128K)             { CheckResults (s_kPascalSystems[5], "layouts",  0); }

    TEST_METHOD (TypesOnApple3Pascal12)             { CheckResults (s_kPascalSystems[8], "types",    0); }
    TEST_METHOD (BuiltinsOnApple3Pascal12)          { CheckResults (s_kPascalSystems[8], "builtins", kLongs); }
    TEST_METHOD (FormsOnApple3Pascal12)             { CheckResults (s_kPascalSystems[8], "forms",    0); }
    TEST_METHOD (LayoutsOnApple3Pascal12)           { CheckResults (s_kPascalSystems[8], "layouts",  0); }
};
