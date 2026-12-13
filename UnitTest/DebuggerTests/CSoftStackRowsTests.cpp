#include "Pch.h"

#include "Debugger/CSoftStackRows.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  CSoftStackRowsTests
//
//  The Soft stack pane over frames built in the test: `sumTo` called by
//  `sumTo` called by `main`, with `put` inlined into the innermost call. The
//  soft stack runs up to $9000.
//
////////////////////////////////////////////////////////////////////////////////

namespace DebuggerTests
{
    TEST_CLASS (CSoftStackRowsTests)
    {
    public:

        static constexpr Word  kTop        = 0x9000;
        static constexpr Word  kInnerRs0   = 0x8FE0;
        static constexpr Word  kOuterRs0   = 0x8FF0;
        static constexpr Word  kMainRs0    = 0x8FF8;


        static bool Read (Word address, Byte & value)
        {
            value = (Byte) (address & 0xFF);
            return address != 0x8FE3;
        }


        static CFrame MakeFrame (const char * name, std::optional<Word> rs0, bool isInlined = false)
        {
            CFrame  frame;

            frame.name             = name;
            frame.function         = 0;
            frame.isInlined        = isInlined;
            frame.softStackPointer = rs0;
            return frame;
        }


        //  put (inlined), sumTo, sumTo, main: innermost first.
        static std::vector<CFrame> MakeFrames()
        {
            return { MakeFrame ("put",   kInnerRs0, true),
                     MakeFrame ("sumTo", kInnerRs0),
                     MakeFrame ("sumTo", kOuterRs0),
                     MakeFrame ("main",  kMainRs0) };
        }


        static std::vector<std::vector<CSoftStackSlot>> MakeSlots (size_t count)
        {
            return std::vector<std::vector<CSoftStackSlot>> (count);
        }


        static std::vector<CSoftStackLine> Build (const std::vector<CFrame> & frames, const std::vector<std::vector<CSoftStackSlot>> & slots, std::optional<Word> top = kTop)
        {
            return CSoftStackRows::Build (frames, slots, top, Read);
        }


        //  The functions of the rows, each once for a run of rows in the same frame.
        static std::vector<std::string> GetFrameFunctions (const std::vector<CSoftStackLine> & lines)
        {
            std::vector<std::string>  functions;

            for (const CSoftStackLine & line : lines)
            {
                if (!line.isRepeat)
                {
                    functions.push_back (line.function);
                }
            }

            return functions;
        }



        TEST_METHOD (EachFrameStartsWithItsFunctionInnermostFirst)
        {
            std::vector<CFrame>         frames = MakeFrames();
            std::vector<CSoftStackLine> lines  = Build (frames, MakeSlots (frames.size()));
            std::vector<std::string>    starts = { "sumTo", "sumTo", "main" };



            Assert::IsTrue (starts == GetFrameFunctions (lines));
        }


        TEST_METHOD (AnInlinedCallWithNoVariableHasNoRows)
        {
            std::vector<CFrame>          frames = { MakeFrame ("put", kMainRs0, true), MakeFrame ("main", kMainRs0) };
            std::vector<CSoftStackLine>  lines  = Build (frames, MakeSlots (2));



            Assert::AreEqual ((size_t) 1, lines.size(), L"the eight bytes of main");
            Assert::AreEqual (std::string ("main"), lines[0].function);
        }


        TEST_METHOD (EveryRowHasItsFunctionAndOnlyTheFirstOfAFrameIsNotARepeat)
        {
            std::vector<CFrame>          frames = { MakeFrame ("sumTo", kInnerRs0), MakeFrame ("sumTo", kOuterRs0), MakeFrame ("main", kMainRs0) };
            std::vector<CSoftStackLine>  lines  = Build (frames, MakeSlots (frames.size()));
            std::vector<bool>            repeats;



            Assert::AreEqual ((size_t) 4, lines.size(), L"two rows for the first sumTo, then one each");

            for (const CSoftStackLine & line : lines)
            {
                repeats.push_back (line.isRepeat);
            }

            Assert::IsTrue (std::vector<bool> { false, true, false, false } == repeats, L"the second sumTo starts a frame though its name repeats");
            Assert::AreEqual (std::string ("sumTo"), lines[1].function, L"a repeat has the function's name");
            Assert::AreEqual (std::string ("main"),  lines[3].function);
        }


        TEST_METHOD (AFunctionsRowsRunFromItsRs0ToTheNextFunctionsRs0)
        {
            std::vector<CFrame>          frames = { MakeFrame ("sumTo", kInnerRs0), MakeFrame ("main", kOuterRs0) };
            std::vector<CSoftStackLine>  lines  = Build (frames, MakeSlots (frames.size()));



            Assert::AreEqual ((size_t) 4, lines.size(), L"$8FE0-$8FEF in rows of eight bytes, and main's two");
            Assert::AreEqual (kInnerRs0, lines[0].address, L"from the function's RS0");
            Assert::AreEqual ((Word) (kInnerRs0 + 8), lines[1].address);
            Assert::AreEqual (kOuterRs0, lines[2].address);
        }


        TEST_METHOD (TheOutermostFunctionRunsToTheStackTop)
        {
            std::vector<CFrame>          frames = { MakeFrame ("main", kMainRs0) };
            std::vector<CSoftStackLine>  lines  = Build (frames, MakeSlots (1));



            Assert::AreEqual ((size_t) 1, lines.size(), L"the eight bytes up to $9000");
            Assert::AreEqual (kMainRs0, lines[0].address);
            Assert::AreEqual (std::string ("F8 F9 FA FB FC FD FE FF"), lines[0].bytes);
        }


        TEST_METHOD (AnInlinedCallsVariableLabelsItsFunctionsRowAndNamesTheInlinedCall)
        {
            std::vector<CFrame>                         frames = { MakeFrame ("put", kMainRs0, true), MakeFrame ("main", kMainRs0) };
            std::vector<std::vector<CSoftStackSlot>>    slots  = MakeSlots (2);
            std::vector<CSoftStackLine>                 lines;



            slots[0] = { { "c", kMainRs0 + 2, 1 } };
            lines    = Build (frames, slots);

            Assert::AreEqual ((size_t) 3, lines.size(), L"two bytes before c, c, and the five after");
            Assert::AreEqual (std::string ("c"),                lines[1].variable);
            Assert::AreEqual (std::string ("put (inlined)"),    lines[1].function);
            Assert::AreEqual (std::string ("main"),             lines[0].function);
            Assert::IsFalse  (lines[0].isRepeat,                L"the frame's first row");
            Assert::IsFalse  (lines[1].isRepeat,                L"another function than the row above");
            Assert::IsFalse  (lines[2].isRepeat,                L"another function than the inlined call's row above");
        }


        TEST_METHOD (ASlotIsARowWithItsBytesAndVariable)
        {
            std::vector<CFrame>                         frames = { MakeFrame ("main", kMainRs0) };
            std::vector<std::vector<CSoftStackSlot>>    slots  = MakeSlots (1);
            std::vector<CSoftStackLine>                 lines;



            slots[0] = { { "n", kMainRs0 + 2, 2 } };
            lines    = Build (frames, slots);

            Assert::AreEqual ((size_t) 3, lines.size(), L"the two bytes before n, n, and the four after");
            Assert::AreEqual ((Word) (kMainRs0 + 2), lines[1].address);
            Assert::AreEqual (std::string ("FA FB"), lines[1].bytes);
            Assert::AreEqual (std::string ("n"),     lines[1].variable);
            Assert::AreEqual (std::string(),         lines[0].variable, L"bytes that have no variable");
        }


        TEST_METHOD (RowsAreInAddressOrderWhateverTheOrderOfTheSlots)
        {
            std::vector<CFrame>                         frames = { MakeFrame ("main", kMainRs0) };
            std::vector<std::vector<CSoftStackSlot>>    slots  = MakeSlots (1);
            std::vector<CSoftStackLine>                 lines;



            slots[0] = { { "high", kMainRs0 + 4, 1 }, { "low", kMainRs0, 1 } };
            lines    = Build (frames, slots);

            Assert::IsTrue   (lines.size() > 2, L"a row for each slot");
            Assert::AreEqual (std::string ("low"),  lines[0].variable);
            Assert::AreEqual (std::string ("high"), lines[2].variable);
        }


        TEST_METHOD (ASlotOverlappingTheOneBeforeItGivesWayToIt)
        {
            std::vector<CFrame>                         frames = { MakeFrame ("main", kMainRs0) };
            std::vector<std::vector<CSoftStackSlot>>    slots  = MakeSlots (1);
            std::vector<CSoftStackLine>                 lines;



            slots[0] = { { "word", kMainRs0, 2 }, { "flag", kMainRs0 + 1, 1 } };
            lines    = Build (frames, slots);

            Assert::IsTrue   (lines.size() > 1, L"word, and the bytes after it");
            Assert::AreEqual (std::string ("word"), lines[0].variable);
            Assert::AreEqual (std::string(),        lines[1].variable, L"the bytes after word are unlabeled");
        }


        TEST_METHOD (AnUnreadableByteReadsAsQuestionMarks)
        {
            std::vector<CFrame>                         frames = { MakeFrame ("sumTo", kInnerRs0), MakeFrame ("main", kOuterRs0) };
            std::vector<CSoftStackLine>                 lines  = Build (frames, MakeSlots (2));



            Assert::IsFalse  (lines.empty(), L"a row");
            Assert::AreEqual (std::string ("E0 E1 E2 ?? E4 E5 E6 E7"), lines[0].bytes);
        }


        TEST_METHOD (AFrameWithNoRs0HasNoRows)
        {
            std::vector<CFrame>          frames = { MakeFrame ("sumTo", kInnerRs0), MakeFrame ("main", std::nullopt) };
            std::vector<CSoftStackLine>  lines  = Build (frames, MakeSlots (2));



            Assert::AreEqual ((size_t) 0, lines.size(), L"where sumTo ends is not known either");
        }


        TEST_METHOD (NoStackTopLeavesTheOutermostFunctionWithNoRows)
        {
            std::vector<CFrame>          frames = { MakeFrame ("main", kMainRs0) };
            std::vector<CSoftStackLine>  lines  = Build (frames, MakeSlots (1), std::nullopt);



            Assert::AreEqual ((size_t) 0, lines.size());
        }


        TEST_METHOD (ARs0OfZeroHasNoRows)
        {
            std::vector<CFrame>          frames = { MakeFrame ("main", (Word) 0) };
            std::vector<CSoftStackLine>  lines  = Build (frames, MakeSlots (1));



            Assert::AreEqual ((size_t) 0, lines.size(), L"before the prologue sets RS0 up");
        }


        TEST_METHOD (AFrameInNoFunctionHasNoRows)
        {
            std::vector<CFrame>          frames = { MakeFrame ("", kMainRs0), MakeFrame ("main", kMainRs0) };
            std::vector<CSoftStackLine>  lines;



            frames[0].function = -1;
            lines              = Build (frames, MakeSlots (2));

            Assert::IsTrue (std::vector<std::string> { "main" } == GetFrameFunctions (lines));
        }


        TEST_METHOD (ALargeFrameIsCutAndTheCutIsMarked)
        {
            std::vector<CFrame>          frames = { MakeFrame ("main", (Word) 0x8000) };
            std::vector<CSoftStackLine>  lines  = Build (frames, MakeSlots (1));
            size_t                       bytes  = 0;



            Assert::IsFalse  (lines.empty(), L"the frame has rows");
            Assert::AreEqual (std::string ("..."), lines.back().bytes);
            Assert::AreEqual (std::string ("main"), lines.back().function);
            Assert::IsTrue   (lines.back().isRepeat, L"the cut row is in the frame above it");

            for (const CSoftStackLine & line : lines)
            {
                bytes += (line.bytes == "...") ? 0 : (line.bytes.size() + 1) / 3;
            }

            Assert::AreEqual (CSoftStackRows::kMaxFrameBytes, bytes);
        }


        TEST_METHOD (SlotsComeFromScalarRowsWithMemoryTargets)
        {
            CWatchRow                    inMemory;
            CWatchRow                    inRegister;
            CWatchRow                    split;
            CWatchRow                    aggregate;
            std::vector<CSoftStackSlot>  slots;



            inMemory.path      = "b.x";
            inMemory.targets   = { { .address = 0x8FE4 }, { .address = 0x8FE5 } };
            inRegister.path    = "i";
            inRegister.targets = { { .isRegister = true, .reg = CRegisterKind::Rc } };
            split.path         = "s";
            split.targets      = { { .address = 0x8FE0 }, { .address = 0x8FE9 } };
            aggregate.path     = "b";

            slots = CSoftStackRows::GetSlots ({ inMemory, inRegister, split, aggregate });

            Assert::AreEqual ((size_t) 1, slots.size(), L"only the row in consecutive memory");
            Assert::AreEqual (std::string ("b.x"), slots[0].name);
            Assert::AreEqual ((Word) 0x8FE4, slots[0].address);
            Assert::AreEqual ((uint32_t) 2, slots[0].size);
        }
    };
}
