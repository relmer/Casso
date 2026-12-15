#include "Pch.h"

#include "Debugger/CDebug/CDebugInfo.h"
#include "Debugger/CFrameUnwinder.h"
#include "Debugger/CWatchContext.h"
#include "Debugger/Reply.h"
#include "DebuggerTests/MockDebugTarget.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  CFrameUnwinderTests
//
//  The C frames at a stop over a program built in memory: `main` at $1000
//  with `draw` inlined into it and `put` inlined into `draw`, and `sumTo`
//  at $2000, a real function that calls itself. The call stack's frames are
//  built in the test, as the recorder or the stack walk would make them.
//
////////////////////////////////////////////////////////////////////////////////

namespace DebuggerTests
{
    TEST_CLASS (CFrameUnwinderTests)
    {
    public:

        static constexpr Word      kRc0       = 0x80;
        static constexpr Word      kLiveRs0   = 0x9E00;
        static constexpr Word      kCallerRs0 = 0x9F00;
        static constexpr Word      kMainRs0   = 0x9FF0;
        static constexpr uint32_t  kMain      = 0x1000;
        static constexpr uint32_t  kDraw      = 0x1010;
        static constexpr uint32_t  kPut       = 0x1020;
        static constexpr uint32_t  kInPut     = 0x1024;
        static constexpr uint32_t  kMainCall  = 0x1050;
        static constexpr uint32_t  kSumTo     = 0x2000;
        static constexpr uint32_t  kSumToCall = 0x2010;
        static constexpr uint32_t  kNoLine    = 0x3000;


        struct Rig
        {
            CDebugInfo  info;

            Rig()
            {
                CFunction     main  = { .name = "main",  .file = 0, .line = 1 };
                CFunction     draw  = { .name = "draw",  .file = 0, .line = 30 };
                CFunction     put   = { .name = "put",   .file = 0, .line = 40 };
                CFunction     sumTo = { .name = "sumTo", .file = 0, .line = 50 };
                CInlinedCall  drawCall;
                CInlinedCall  putCall;

                info.registerMap.SetRc0 (kRc0);
                info.files = { "C:/src/demo.c" };

                main.ranges  = { { kMain, kMain + 0x100 } };
                main.block   = 0;
                sumTo.ranges = { { kSumTo, kSumTo + 0x100 } };
                info.functions = { main, draw, put, sumTo };

                drawCall = { .function = 1, .ranges = { { kDraw, kDraw + 0x30 } }, .callFile = 0, .callLine = 12, .block = 1 };
                putCall  = { .function = 2, .ranges = { { kPut,  kPut  + 0x10 } }, .callFile = 0, .callLine = 32, .block = 2 };
                info.inlinedCalls = { drawCall, putCall };

                info.blocks.push_back ({ .inlinedCalls = { 0 } });
                info.blocks.push_back ({ .inlinedCalls = { 1 } });
                info.blocks.push_back ({});

                info.lines = { { .address = kMain,      .file = 0, .line = 11, .isStatement = true },
                               { .address = kDraw,      .file = 0, .line = 31, .isStatement = true },
                               { .address = kPut,       .file = 0, .line = 41, .isStatement = true },
                               { .address = kPut + 0x10, .file = 0, .line = 33, .isStatement = true },
                               { .address = kMainCall,  .file = 0, .line = 14, .isStatement = true },
                               { .address = kMainCall + 3, .file = 0, .line = 15, .isStatement = true },
                               { .address = kMain + 0x100, .isEndSequence = true },
                               { .address = kSumTo,     .file = 0, .line = 51, .isStatement = true },
                               { .address = kSumToCall, .file = 0, .line = 55, .isStatement = true },
                               { .address = kSumTo + 0x100, .isEndSequence = true } };
            }
        };


        static CallStackFrame MakeCall (uint32_t callSite, std::optional<Word> softStackPointer, uint64_t cycle = 0)
        {
            CallStackFrame  frame;

            frame.callSite         = (Word) callSite;
            frame.softStackPointer = softStackPointer;
            frame.cycle            = cycle;

            if (softStackPointer.has_value())
            {
                frame.registers = CallRegisters { .a = 0x11, .x = 0x22, .y = 0x33, .p = 0x30 };
            }

            return frame;
        }


        //  Stopped in put: put, then draw at its call of put, then main at
        //  its call of draw. All three share the live RS0.
        TEST_METHOD (TheInlineChainAtOnePcIsAFrameEach)
        {
            Rig                  rig;
            std::vector<CFrame>  frames = CFrameUnwinder::Unwind (rig.info, kInPut, kLiveRs0, {});

            Assert::AreEqual ((size_t) 3, frames.size());

            Assert::AreEqual (std::string ("put"),  frames[0].name);
            Assert::AreEqual (std::string ("draw"), frames[1].name);
            Assert::AreEqual (std::string ("main"), frames[2].name);

            Assert::IsTrue (frames[0].isInlined, L"put is inlined");
            Assert::IsTrue (frames[1].isInlined, L"draw is inlined");
            Assert::IsFalse (frames[2].isInlined, L"main is a function");

            Assert::AreEqual (2, frames[0].inlineDepth);
            Assert::AreEqual (1, frames[1].inlineDepth);
            Assert::AreEqual (0, frames[2].inlineDepth);

            Assert::AreEqual (41u, frames[0].line, L"put's line is the line at the PC");
            Assert::AreEqual (32u, frames[1].line, L"draw's line is its call of put");
            Assert::AreEqual (12u, frames[2].line, L"main's line is its call of draw");

            for (const CFrame & frame : frames)
            {
                Assert::AreEqual (kInPut, frame.pc);
                Assert::IsTrue (frame.softStackPointer == kLiveRs0, L"an inlined frame has its function's RS0");
                Assert::IsFalse (frame.isOuter);
                Assert::AreEqual (std::string ("C:/src/demo.c"), frame.path);
            }
        }


        //  Stopped in sumTo, called from main: main's RS0 is the one its
        //  call stored, and its scope and line are those at the call site.
        TEST_METHOD (ACallerHasTheRs0ItsCallStored)
        {
            Rig                  rig;
            std::vector<CFrame>  frames = CFrameUnwinder::Unwind (rig.info, kSumTo + 4, kLiveRs0, { MakeCall (kMainCall, kCallerRs0, 1234) });

            Assert::AreEqual ((size_t) 2, frames.size());
            Assert::AreEqual (std::string ("sumTo"), frames[0].name);
            Assert::IsTrue   (frames[0].softStackPointer == kLiveRs0);
            Assert::AreEqual (51u, frames[0].line);

            Assert::AreEqual (std::string ("main"), frames[1].name);
            Assert::AreEqual (kMainCall, frames[1].pc, L"a caller is read at its call site");
            Assert::IsTrue   (frames[1].softStackPointer == kCallerRs0);
            Assert::IsTrue   (frames[1].isOuter);
            Assert::AreEqual (14u, frames[1].line);
            Assert::AreEqual ((uint64_t) 1234, frames[1].cycle);
            Assert::IsTrue   (frames[1].registers.has_value(), L"the registers the call stored");
            Assert::AreEqual ((Byte) 0x11, frames[1].registers->a);
        }


        //  A call made from inside an inlined call: the caller's frames are
        //  the inlined calls at the call site and their function.
        TEST_METHOD (ACallersInlinedCallsComeFromItsCallSite)
        {
            Rig                  rig;
            std::vector<CFrame>  frames = CFrameUnwinder::Unwind (rig.info, kSumTo + 4, kLiveRs0, { MakeCall (kInPut, kCallerRs0) });

            Assert::AreEqual ((size_t) 4, frames.size());
            Assert::AreEqual (std::string ("put"),  frames[1].name);
            Assert::AreEqual (std::string ("draw"), frames[2].name);
            Assert::AreEqual (std::string ("main"), frames[3].name);
            Assert::AreEqual (41u, frames[1].line);
            Assert::AreEqual (32u, frames[2].line);
            Assert::AreEqual (12u, frames[3].line);

            for (size_t i = 1; i < frames.size(); i++)
            {
                Assert::IsTrue (frames[i].softStackPointer == kCallerRs0);
                Assert::IsTrue (frames[i].isOuter);
            }
        }


        //  sumTo calling itself: each call is a separate frame, with a separate
        //  RS0, so its locals are in its soft stack slots.
        TEST_METHOD (RecursionIsAFrameACallWithItsOwnSlots)
        {
            Rig                  rig;
            std::vector<CFrame>  frames = CFrameUnwinder::Unwind (rig.info, kSumTo + 4, kLiveRs0,
                                                                  { MakeCall (kSumToCall, kCallerRs0), MakeCall (kMainCall, kMainRs0) });

            Assert::AreEqual ((size_t) 3, frames.size());
            Assert::AreEqual (std::string ("sumTo"), frames[0].name);
            Assert::AreEqual (std::string ("sumTo"), frames[1].name);
            Assert::AreEqual (std::string ("main"),  frames[2].name);
            Assert::IsTrue   (frames[0].softStackPointer == kLiveRs0);
            Assert::IsTrue   (frames[1].softStackPointer == kCallerRs0);
            Assert::IsTrue   (frames[2].softStackPointer == kMainRs0);
            Assert::AreEqual (55u, frames[1].line, L"the inner call's line is its call of itself");
        }


        //  A frame from the stack walk stored nothing at its call: its RS0
        //  and its registers are not known.
        TEST_METHOD (AWalkedFrameHasNoRs0)
        {
            Rig                  rig;
            CallStackFrame       walked = MakeCall (kMainCall, std::nullopt);
            std::vector<CFrame>  frames;
            CWatchFrame          watch;

            walked.provenance = CallProvenance::Guessed;
            frames = CFrameUnwinder::Unwind (rig.info, kSumTo + 4, kLiveRs0, { walked });

            Assert::AreEqual ((size_t) 2, frames.size());
            Assert::IsFalse (frames[1].softStackPointer.has_value());
            Assert::IsFalse (frames[1].registers.has_value());

            watch = CFrameUnwinder::GetWatchFrame (frames[1]);
            Assert::AreEqual ((Word) 0, watch.softStackPointer, L"a slot on the soft stack reads not available");
            Assert::IsTrue   (watch.isOuter);
        }


        //  The frame a caller's value is read in: its call site, its RS0,
        //  the inlined calls it is inside, and the registers its call stored.
        TEST_METHOD (ACallersWatchFrameReadsItsRegistersFromItsCall)
        {
            Rig                  rig;
            MockDebugTarget      target;
            std::vector<CFrame>  frames = CFrameUnwinder::Unwind (rig.info, kSumTo + 4, kLiveRs0, { MakeCall (kInPut, kCallerRs0) });
            CWatchFrame          watch  = CFrameUnwinder::GetWatchFrame (frames[2]);
            uint32_t             value  = 0;

            target.registers.a = 0x99;

            Assert::AreEqual (kInPut, watch.pc);
            Assert::AreEqual (kCallerRs0, watch.softStackPointer);
            Assert::AreEqual (1, watch.inlineDepth, L"draw is inside one inlined call");

            Assert::IsTrue   (TryReadA (target, rig.info, watch, value));
            Assert::AreEqual (0x11u, value, L"A as the call was made, not A now");

            watch.registers.reset();
            Assert::IsFalse (TryReadA (target, rig.info, watch, value), L"without the call's registers, A is not available");
        }


        static bool TryReadA (MockDebugTarget & target, const CDebugInfo & info, const CWatchFrame & watch, uint32_t & value)
        {
            CWatchContext  context (target, info, watch);

            return context.TryReadRegister (CRegisterMap::GetRegister (CRegisterMap::kDwarfA), value);
        }


        //  Stopped in code with no C function and no line, such as the
        //  runtime: that frame has no function or line, and the C callers
        //  follow it.
        TEST_METHOD (AFrameInCodeWithNoLine)
        {
            Rig                  rig;
            std::vector<CFrame>  frames = CFrameUnwinder::Unwind (rig.info, kNoLine, kLiveRs0, { MakeCall (kSumToCall, kCallerRs0) });

            Assert::AreEqual ((size_t) 2, frames.size());
            Assert::AreEqual (-1, frames[0].function);
            Assert::AreEqual (-1, frames[0].file);
            Assert::AreEqual (kNoLine, frames[0].pc);
            Assert::AreEqual (std::string ("sumTo"), frames[1].name);
        }


        //  Stopped in code with line 0 in the line table, such as the code
        //  after a call returns: the frame has the line of the row before it,
        //  as the source view does.
        TEST_METHOD (ALineZeroRowHasTheLineBeforeIt)
        {
            static constexpr uint32_t  kLineZero = kSumToCall + 3;
            Rig                        rig;
            std::vector<CFrame>        frames;



            rig.info.lines.insert (rig.info.lines.begin() + 9, CLineRow { .address = kLineZero, .file = 0, .line = 0 });

            frames = CFrameUnwinder::Unwind (rig.info, kLineZero + 1, kLiveRs0, {});

            Assert::AreEqual ((size_t) 1, frames.size());
            Assert::AreEqual (std::string ("sumTo"), frames[0].name);
            Assert::AreEqual (0, frames[0].file);
            Assert::AreEqual (55u, frames[0].line, L"the line of the row before the line 0 row");
        }


        //  A caller in code with no C function, such as the startup code that
        //  calls main, has no frame.
        TEST_METHOD (ACallerWithNoCFunctionHasNoFrame)
        {
            Rig                  rig;
            std::vector<CFrame>  frames = CFrameUnwinder::Unwind (rig.info, kMainCall, kLiveRs0, { MakeCall (kNoLine, std::nullopt) });

            Assert::AreEqual ((size_t) 1, frames.size());
            Assert::AreEqual (std::string ("main"), frames[0].name);
        }
    };
}
