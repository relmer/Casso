#include "Pch.h"

#include "Debugger/CallRecordCopies.h"
#include "Debugger/CallStackHistory.h"
#include "Debugger/ReplyJson.h"
#include "Debugger/Reverse/ReverseController.h"
#include "Debugger/Reverse/ReverseHost.h"
#include "Debugger/Z80CallStackRecorder.h"
#include "EmuTests/InlineWorkQueue.h"
#include "HResultAssert.h"
#include "Shell/LiveCallRecord.h"
#include "Shell/ScratchCallReplayer.h"
#include "Ui/Debugger/Panes/CallStackPane.h"
#include "Z80/CpuZ80.h"
#include "Z80/TestZ80Bus.h"
#include "Z80MachineRig.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;




namespace DebuggerTests
{
    ////////////////////////////////////////////////////////////////////////////////
    //
    //  Z80CallStackRecorderTests
    //
    //  The record of a Z80's calls, from a Z80 with nothing but memory. A frame is
    //  written as its call site, kind, and target.
    //
    ////////////////////////////////////////////////////////////////////////////////

    TEST_CLASS (Z80CallStackRecorderTests)
    {
    public:
        struct Rig
        {
            TestZ80Bus            bus;
            CpuZ80                cpu      { bus };
            Z80CallStackRecorder  recorder;
            uint64_t              position = 100;



            Rig()
            {
                recorder.SetPeek  ([this] (Word address) { return bus.PeekMemory (address); });
                recorder.SetClock ([this] { return cpu.GetCycleCount(); });
            }

            void Start (Word pc, Word sp, CallBreakKind bottom = CallBreakKind::PowerOn)
            {
                Z80Registers  registers = cpu.GetRegisters();



                registers.pc = pc;
                registers.sp = sp;
                cpu.SetRegisters (registers);
                recorder.Begin (pc, bottom);
            }

            void Step (int count = 1)
            {
                uint32_t      cycles = 0;
                Z80Registers  registers;
                HRESULT       hr     = S_OK;



                for (int i = 0; i < count; i++)
                {
                    recorder.OnZ80Instruction (cpu, position++);
                    hr = cpu.Step (cycles);
                    AssertSucceeded (hr, L"Step");
                }

                registers = cpu.GetRegisters();
                recorder.Settle (registers.pc, registers.sp);
            }

            //  Outermost first, with each break above the frames under it.
            std::string GetText() const
            {
                const Z80CallRecord  & record = recorder.GetRecord();
                std::string            text;



                for (size_t depth = 0; depth <= record.frames.size(); depth++)
                {
                    for (const CallStackRecorder::Break & each : record.breaks)
                    {
                        if (each.depth == depth && depth > 0)
                        {
                            text += std::format ("[{} {:04X}] ", CallStack::GetBreakKindName (each.info.kind), each.info.pc);
                        }
                    }

                    if (depth < record.frames.size())
                    {
                        const CallStackFrame  & frame = record.frames[depth];



                        text += std::format ("{:04X} {} {:04X} ", frame.callSite, CallStack::GetKindName (frame), frame.target);
                    }
                }

                return text.empty() ? text : text.substr (0, text.size() - 1);
            }

            void Check (const char * expected, const wchar_t * what)
            {
                Assert::AreEqual (std::string (expected), GetText(), what);
            }
        };



        TEST_METHOD (CallsAndReturnsOfEachKind)
        {
            Rig  rig;



            rig.bus.Load (0x0100, { 0xCD, 0x00, 0x02,       // 0100  CALL $0200
                                    0xAF,                   // 0103  XOR A
                                    0xC4, 0x00, 0x02,       // 0104  CALL NZ,$0200
                                    0xCC, 0x10, 0x02,       // 0107  CALL Z,$0210
                                    0xEF });                // 010A  RST $28
            rig.bus.Load (0x0200, { 0xC9 });                // 0200  RET
            rig.bus.Load (0x0210, { 0xC0,                   // 0210  RET NZ
                                    0xC8 });                // 0211  RET Z
            rig.bus.Load (0x0028, { 0xED, 0x4D });          // 0028  RETI
            rig.Start (0x0100, 0x4000);

            rig.Step();
            rig.Check ("0100 CALL 0200", L"a CALL");
            Assert::AreEqual ((Word) 0x4000, rig.recorder.GetRecord().frames[0].stackLevel, L"SP before it");
            rig.Step();
            rig.Check ("", L"a RET");
            rig.Step (2);
            rig.Check ("", L"a CALL NZ with Z set");
            rig.Step();
            rig.Check ("0107 CALL 0210", L"a CALL Z with Z set");
            rig.Step();
            rig.Check ("0107 CALL 0210", L"a RET NZ with Z set");
            rig.Step();
            rig.Check ("", L"a RET Z with Z set");
            rig.Step();
            rig.Check ("010A RST 0028", L"an RST");
            rig.Step();
            rig.Check ("", L"a RETI");
        }



        TEST_METHOD (AnInterruptIsAFrameUntilItsReturn)
        {
            Rig  rig;



            rig.bus.Load (0x0100, { 0xED, 0x56,             // 0100  IM 1
                                    0xFB,                   // 0102  EI
                                    0x00,                   // 0103  NOP
                                    0xCD, 0x00, 0x02,       // 0104  CALL $0200
                                    0x76 });                // 0107  HALT
            rig.bus.Load (0x0038, { 0xFB,                   // 0038  EI
                                    0xC9 });                // 0039  RET
            rig.bus.Load (0x0066, { 0xED, 0x45 });          // 0066  RETN
            rig.bus.Load (0x0200, { 0xC9 });                // 0200  RET
            rig.Start (0x0100, 0x4000);

            rig.Step (3);
            rig.cpu.SetInterruptLine (CpuInterruptKind::kMaskable, true);
            rig.Step();
            rig.Check ("0104 INT 0038", L"the interrupt is taken in place of the CALL");
            rig.cpu.SetInterruptLine (CpuInterruptKind::kMaskable, false);
            rig.Step (2);
            rig.Check ("", L"back from it");
            rig.Step (3);
            rig.Check ("", L"the CALL and its RET, then the HALT");
            rig.Step (2);
            rig.cpu.SetInterruptLine (CpuInterruptKind::kNonMaskable, true);
            rig.Step();
            rig.Check ("0108 NMI 0066", L"an NMI ends the HALT");
            rig.Step();
            rig.Check ("", L"back from it");
            Assert::AreEqual ((size_t) 1, rig.recorder.GetRecord().breaks.size(), L"no break");
        }



        TEST_METHOD (InlineParametersAreNoted)
        {
            Rig  rig;



            rig.bus.Load (0x0100, { 0xCD, 0x00, 0x02,       // 0100  CALL $0200
                                    0x48, 0x49, 0x00,       // 0103  "HI",0
                                    0xCD, 0x10, 0x02,       // 0106  CALL $0210
                                    0x41 });                // 0109  "A"
            rig.bus.Load (0x0200, { 0xE3,                   // 0200  EX (SP),HL
                                    0x23, 0x23, 0x23,       // 0201  INC HL three times
                                    0xE3,                   // 0204  EX (SP),HL
                                    0xC9 });                // 0205  RET
            rig.bus.Load (0x0210, { 0xE1,                   // 0210  POP HL
                                    0x23,                   // 0211  INC HL
                                    0xE9 });                // 0212  JP (HL)
            rig.Start (0x0100, 0x4000);

            rig.Step (2);
            Assert::IsTrue (rig.recorder.GetRecord().frames[0].isRewritten, L"EX (SP),HL changes the return address");
            rig.Step (5);
            rig.Check ("", L"back from it, with no break");
            Assert::AreEqual ((Word) 0x0106, rig.cpu.GetRegisters().pc);

            rig.Step (2);
            rig.Check ("0106 CALL 0210 [pulledReturn 0210]", L"POP HL removes the return address");
            rig.Step (2);
            rig.Check ("", L"JP (HL) goes back past the parameter");
            Assert::IsTrue (rig.recorder.GetRecord().lastReturn.has_value(), L"the last return");
            Assert::AreEqual (std::string ("returned past inline parameters"), rig.recorder.GetRecord().lastReturn->note);
        }



        //  POP removes a return address for good, and the routine's next return is its
        //  caller's.
        TEST_METHOD (ARemovedReturnAddressEndsItsFrame)
        {
            Rig  rig;



            rig.bus.Load (0x0100, { 0xCD, 0x00, 0x02 });    // 0100  CALL $0200
            rig.bus.Load (0x0200, { 0xCD, 0x00, 0x03 });    // 0200  CALL $0300
            rig.bus.Load (0x0300, { 0xF1,                   // 0300  POP AF
                                    0xCD, 0x00, 0x04,       // 0301  CALL $0400
                                    0xC9 });                // 0304  RET
            rig.bus.Load (0x0400, { 0xC9 });                // 0400  RET
            rig.Start (0x0100, 0x4000);

            rig.Step (3);
            rig.Check ("0100 CALL 0200 0200 CALL 0300 [pulledReturn 0300]", L"the POP");
            rig.Step (2);
            rig.Check ("0100 CALL 0200 0200 CALL 0300 [pulledReturn 0300]", L"a call from there and back");
            rig.Step();
            rig.Check ("", L"the return goes to the first caller");
        }



        TEST_METHOD (AReturnToAnotherAddressIsABreak)
        {
            Rig  rig;



            rig.bus.Load (0x0100, { 0xCD, 0x00, 0x02 });    // 0100  CALL $0200
            rig.bus.Load (0x0200, { 0xCD, 0x00, 0x03 });    // 0200  CALL $0300
            rig.bus.Load (0x0300, { 0xE1,                   // 0300  POP HL
                                    0x21, 0x00, 0x05,       // 0301  LD HL,$0500
                                    0xE5,                   // 0304  PUSH HL
                                    0xC9 });                // 0305  RET
            rig.Start (0x0100, 0x4000);

            rig.Step (6);
            rig.Check ("0100 CALL 0200 [returnMismatch 0305]", L"the RET goes to $0500");
        }



        //  As a CP/M BDOS call: SP is stored, loaded with the address of another stack,
        //  and loaded again before the return.
        TEST_METHOD (AChangeOfStackKeepsTheCallsOnTheFirst)
        {
            Rig  rig;



            rig.bus.Load (0x0100, { 0xCD, 0x05, 0x00 });            // 0100  CALL 5
            rig.bus.Load (0x0005, { 0xC3, 0x00, 0x80 });            // 0005  JP $8000
            rig.bus.Load (0x8000, { 0xED, 0x73, 0x00, 0x90,         // 8000  LD ($9000),SP
                                    0x31, 0x00, 0xA0,               // 8004  LD SP,$A000
                                    0xCD, 0x00, 0x81,               // 8007  CALL $8100
                                    0xED, 0x7B, 0x00, 0x90,         // 800A  LD SP,($9000)
                                    0xC9 });                        // 800E  RET
            rig.bus.Load (0x8100, { 0xED, 0x73, 0x02, 0x90,         // 8100  LD ($9002),SP
                                    0x31, 0x00, 0xB0,               // 8104  LD SP,$B000
                                    0xCD, 0x00, 0x82,               // 8107  CALL $8200
                                    0xED, 0x7B, 0x00, 0x90,         // 810A  LD SP,($9000)
                                    0xC9 });                        // 810E  RET
            rig.bus.Load (0x8200, { 0xC9 });                        // 8200  RET
            rig.Start (0x0100, 0x4000);

            rig.Step (4);
            rig.Check ("0100 CALL 0005 [txs 8004]", L"on the second stack");
            rig.Step();
            rig.Check ("0100 CALL 0005 [txs 8004] 8007 CALL 8100", L"a call there");
            rig.Step (3);
            rig.Check ("0100 CALL 0005 [txs 8004] 8007 CALL 8100 [txs 8104] 8107 CALL 8200", L"and on a third");
            rig.Step();
            rig.Check ("0100 CALL 0005 [txs 8004] 8007 CALL 8100 [txs 8104]", L"back from the last");
            rig.Step();
            rig.Check ("0100 CALL 0005", L"SP in the first stack again ends the calls on the others");
            rig.Step();
            rig.Check ("", L"and its call returns");
            Assert::AreEqual ((size_t) 1, rig.recorder.GetRecord().breaks.size(), L"only the bottom is left");
        }



        //  As compiled code: SP is lowered for variables, and raised to its old value
        //  before the return.
        TEST_METHOD (RoomForVariablesIsNotAnotherStack)
        {
            Rig  rig;



            rig.bus.Load (0x0100, { 0xCD, 0x00, 0x02 });    // 0100  CALL $0200
            rig.bus.Load (0x0200, { 0x21, 0xF0, 0xFF,       // 0200  LD HL,-16
                                    0x39,                   // 0203  ADD HL,SP
                                    0xF9,                   // 0204  LD SP,HL
                                    0xCD, 0x00, 0x03,       // 0205  CALL $0300
                                    0x21, 0x10, 0x00,       // 0208  LD HL,16
                                    0x39,                   // 020B  ADD HL,SP
                                    0xF9,                   // 020C  LD SP,HL
                                    0xC9 });                // 020D  RET
            rig.bus.Load (0x0300, { 0xC9 });                // 0300  RET
            rig.Start (0x0100, 0x4000);

            rig.Step (5);
            rig.Check ("0100 CALL 0200 0205 CALL 0300", L"a call below the variables");
            rig.Step (4);
            rig.Check ("0100 CALL 0200", L"the variables are gone");
            rig.Step();
            rig.Check ("", L"and it returns");
            Assert::AreEqual ((size_t) 1, rig.recorder.GetRecord().breaks.size(), L"no break");
        }



        //  A program can exit several routines at one time by loading the SP that it
        //  had before them.
        TEST_METHOD (LoadingAnEarlierSpEndsTheCallsMadeSince)
        {
            Rig  rig;



            rig.bus.Load (0x0100, { 0xCD, 0x00, 0x02 });    // 0100  CALL $0200
            rig.bus.Load (0x0200, { 0xCD, 0x00, 0x03 });    // 0200  CALL $0300
            rig.bus.Load (0x0300, { 0xCD, 0x00, 0x04 });    // 0300  CALL $0400
            rig.bus.Load (0x0400, { 0x31, 0xFE, 0x3F });    // 0400  LD SP,$3FFE
            rig.Start (0x0100, 0x4000);

            rig.Step (4);
            rig.Check ("0100 CALL 0200", L"SP as it was in the first routine");
        }



        //  Memory below $0100 is above a stack at the top of memory.
        TEST_METHOD (AStackAtTheTopOfMemory)
        {
            Rig  rig;



            rig.bus.Load (0x0100, { 0x31, 0x00, 0x00,       // 0100  LD SP,0
                                    0xCD, 0x00, 0x02 });    // 0103  CALL $0200
            rig.bus.Load (0x0200, { 0xCD, 0x00, 0x03,       // 0200  CALL $0300
                                    0xC9 });                // 0203  RET
            rig.bus.Load (0x0300, { 0xC9 });                // 0300  RET
            rig.Start (0x0100, 0x4000);

            rig.Step (3);
            rig.Check ("0103 CALL 0200 0200 CALL 0300", L"SP goes from 0 to $FFFC");
            rig.Step (2);
            rig.Check ("", L"and back to 0");
        }



        //  A program that calls and never returns has its oldest calls dropped.
        TEST_METHOD (EndlessCallsAreLimited)
        {
            static constexpr int     kCalls = 1000;
            static constexpr size_t  kMost  = 256;
            Rig                      rig;



            rig.bus.Load (0x0100, { 0xCD, 0x00, 0x01 });    // 0100  CALL $0100
            rig.Start (0x0100, 0x4000);

            rig.Step (kCalls);
            Assert::AreEqual (kMost, rig.recorder.GetRecord().frames.size());
            Assert::AreEqual ((Word) (0x4000 - 2 * (kCalls - 1)), rig.recorder.GetRecord().frames.back().stackLevel);
            Assert::AreEqual ((size_t) 1, rig.recorder.GetRecord().breaks.size(), L"the bottom stays");
        }



        //  On a machine with two cards that have a Z80, the record is of one of them.
        TEST_METHOD (AnotherZ80StartsTheRecordAgain)
        {
            Rig         rig;
            TestZ80Bus  bus;
            CpuZ80      other { bus };



            rig.bus.Load (0x0100, { 0xCD, 0x00, 0x02 });    // 0100  CALL $0200
            rig.Start (0x0100, 0x4000);
            rig.Step (2);
            rig.recorder.OnZ80Instruction (other, rig.position);

            rig.Check ("", L"no call of the first one's");
            Assert::AreEqual ((int) CallBreakKind::TrackingRestarted, (int) rig.recorder.GetRecord().breaks[0].info.kind);
        }



        //  The walk finds a CALL's return address on the stack at any offset.
        TEST_METHOD (TheWalkFindsReturnAddresses)
        {
            TestZ80Bus                   bus;
            std::vector<CallStackFrame>  frames;



            bus.Load (0x0100, { 0xCD, 0x00, 0x02 });                // 0100  CALL $0200
            bus.Load (0x0210, { 0xD4, 0x00, 0x03 });                // 0210  CALL NC,$0300
            bus.Load (0x3000, { 0x55, 0x13, 0x02, 0x34, 0x12, 0x03, 0x01 });

            frames = Z80StackWalker::Walk (0x3000, [&bus] (Word address) { return bus.PeekMemory (address); });

            Assert::AreEqual ((size_t) 2, frames.size());
            Assert::AreEqual ((Word) 0x0210, frames[0].callSite);
            Assert::AreEqual ((Word) 0x0300, frames[0].target);
            Assert::AreEqual ((Word) 0x3003, frames[0].stackLevel);
            Assert::AreEqual ((Word) 0x0100, frames[1].callSite);
            Assert::AreEqual ((int) CallProvenance::Guessed, (int) frames[1].provenance);
            Assert::AreEqual ((int) DebugProcessor::Z80, (int) frames[1].processor);
        }



        static void CheckSame (const Z80CallRecord & expected, const Z80CallRecord & actual, const wchar_t * what)
        {
            Assert::AreEqual (expected.isActive,      actual.isActive,      what);
            Assert::AreEqual (expected.hasRun,        actual.hasRun,        what);
            Assert::AreEqual (expected.lastPc,        actual.lastPc,        what);
            Assert::AreEqual (expected.hostPc,        actual.hostPc,        what);
            Assert::AreEqual (expected.lastCycle,     actual.lastCycle,     what);
            Assert::AreEqual (expected.lastPosition,  actual.lastPosition,  what);
            Assert::AreEqual (expected.frames.size(), actual.frames.size(), what);
            Assert::AreEqual (expected.breaks.size(), actual.breaks.size(), what);
            Assert::AreEqual (expected.start.has_value(),      actual.start.has_value(),      what);
            Assert::AreEqual (expected.lastReturn.has_value(), actual.lastReturn.has_value(), what);

            if (expected.start.has_value())
            {
                Assert::AreEqual (expected.start->store, actual.start->store, what);
                Assert::AreEqual (expected.start->pc,    actual.start->pc,    what);
            }

            for (size_t i = 0; i < expected.frames.size(); i++)
            {
                Assert::AreEqual ((int) expected.frames[i].processor, (int) actual.frames[i].processor, what);
                Assert::AreEqual ((int) expected.frames[i].kind,      (int) actual.frames[i].kind,      what);
                Assert::AreEqual (expected.frames[i].callSite,        actual.frames[i].callSite,        what);
                Assert::AreEqual (expected.frames[i].target,          actual.frames[i].target,          what);
                Assert::AreEqual (expected.frames[i].stackLevel,      actual.frames[i].stackLevel,      what);
                Assert::AreEqual (expected.frames[i].cycle,           actual.frames[i].cycle,           what);
                Assert::AreEqual (expected.frames[i].isRewritten,     actual.frames[i].isRewritten,     what);
            }

            for (size_t i = 0; i < expected.breaks.size(); i++)
            {
                Assert::AreEqual ((int) expected.breaks[i].info.processor, (int) actual.breaks[i].info.processor, what);
                Assert::AreEqual ((int) expected.breaks[i].info.kind,      (int) actual.breaks[i].info.kind,      what);
                Assert::AreEqual (expected.breaks[i].info.pc,              actual.breaks[i].info.pc,              what);
                Assert::AreEqual (expected.breaks[i].sp,                   actual.breaks[i].sp,                   what);
                Assert::AreEqual (expected.breaks[i].depth,                actual.breaks[i].depth,                what);
            }
        }



        TEST_METHOD (ARecordPacksToBytesThatUnpackToIt)
        {
            Rig                rig;
            CallRecord         expected;
            CallRecord         actual;
            std::vector<Byte>  packed;
            std::vector<Byte>  none;
            HRESULT            hr = S_OK;



            rig.recorder.SetHostLocator ([] { return (Word) 0x0303; }, [] { return (Word) 0x0300; });
            rig.bus.Load (0x0100, { 0xCD, 0x00, 0x02 });    // 0100  CALL $0200
            rig.bus.Load (0x0200, { 0xCD, 0x00, 0x03 });    // 0200  CALL $0300
            rig.bus.Load (0x0300, { 0x31, 0x00, 0xA0,       // 0300  LD SP,$A000
                                    0xFF });                // 0303  RST $38
            rig.Start (0x0100, 0x4000);
            rig.Step (4);

            expected.isActive = true;
            CallRecordCopies::Pack (expected, none);
            expected.z80 = rig.recorder.GetRecord();
            CallRecordCopies::Pack (expected, packed);
            hr = CallRecordCopies::Unpack (packed, actual);

            AssertSucceeded (hr, L"Unpack");
            Assert::AreEqual ((Word) 0x0300, actual.z80.start->store, L"the 6502's store");
            CheckSame (expected.z80, actual.z80, L"the record");
            Assert::AreEqual ((size_t) 4, none.size(), L"no bytes without a Z80");

            for (size_t length = 0; length < packed.size(); length++)
            {
                hr = CallRecordCopies::Unpack (std::span<const Byte> (packed.data(), length), actual);
                Assert::IsTrue (FAILED (hr), std::format (L"cut short to {} bytes", length).c_str());
            }
        }
    };





    ////////////////////////////////////////////////////////////////////////////////
    //
    //  Z80CallStackTests
    //
    //  The Z80's calls in a debug session, on each card. On a SoftCard or a Z-RAM the
    //  two processors pass control to each other from inside a call.
    //
    ////////////////////////////////////////////////////////////////////////////////

    TEST_CLASS (Z80CallStackTests)
    {
    public:

        using Card = Z80MachineRig::Card;

        static constexpr Card  kCards[]  = { Card::SoftCard, Card::ZRam, Card::Premium };
        static constexpr Card  kShared[] = { Card::SoftCard, Card::ZRam };
        static constexpr Word  kInner    = 0x0030;
        static constexpr Word  k6502Back = 0x0313;



        static void Load (Z80MachineRig & rig)
        {
            Byte  page     = (Byte) (rig.card == Card::ZRam ? 0xE7 : rig.card == Card::SoftCard ? 0xE4 : 0x23);
            Byte  slotPage = (Byte) (rig.card == Card::ZRam ? 0xC7 : rig.card == Card::SoftCard ? 0xC4 : 0x23);



            rig.PutZ80 (0x0000, { 0x31, 0x00, 0x30,             // 0000  LD SP,$3000
                                  0xCD, 0x20, 0x00,             // 0003  CALL $0020
                                  0x18, 0xFB });                // 0006  JR $0003
            rig.PutZ80 (0x0020, { 0xD5,                         // 0020  PUSH DE
                                  0xCD, 0x30, 0x00,             // 0021  CALL $0030
                                  0xD1,                         // 0024  POP DE
                                  0xC9 });                      // 0025  RET
            rig.PutZ80 (kInner, { 0x3C,                         // 0030  INC A
                                  0x32, 0x00, page,             // 0031  LD ($E400),A
                                  0xC9 });                      // 0034  RET
            rig.Load (0x0310, { 0x8D, 0x00, slotPage,           // 0310  STA $C400
                                0x60 }, 0x0300);                // 0313  RTS
            rig.Load (0x0300, { 0x20, 0x10, 0x03,               // 0300  JSR $0310
                                0x4C, 0x00, 0x03 }, 0x0300);    // 0303  JMP $0300

            if (rig.card == Card::Premium)
            {
                rig.machine.GetMemoryBus().WriteByte (PremiumSoftCard::kRegisterAddress, PremiumSoftCard::kRun | PremiumSoftCard::kNotReset);
            }
        }

        static bool IsAt (Z80MachineRig & rig, DebugProcessor processor, Word pc)
        {
            return rig.target.GetNextProcessor() == processor &&
                   (processor == DebugProcessor::Z80 ? rig.target.GetZ80Registers().pc : rig.target.GetRegisters().pc) == pc;
        }

        static void StepTo (Z80MachineRig & rig, DebugProcessor processor, Word pc)
        {
            static constexpr int  kLimit = 5000;
            int                   steps  = 0;



            do
            {
                rig.machine.GetRunner().StepOne();
            }
            while (!IsAt (rig, processor, pc) && ++steps < kLimit);

            Assert::IsTrue (steps < kLimit, std::format (L"${:04X} on card {}", pc, (int) rig.card).c_str());
        }

        static std::vector<std::string> GetCalls (Z80MachineRig & rig, const char * processor)
        {
            rig.RunOk (std::string ("CPU ") + processor);
            return rig.RunOk ("CALLS").text;
        }

        static void CheckLines (const std::vector<std::string> & expected, const std::vector<std::string> & actual, Card card)
        {
            std::wstring  where = std::format (L"card {}", (int) card);



            for (size_t i = 0; i < (std::min) (expected.size(), actual.size()); i++)
            {
                Assert::AreEqual (expected[i], actual[i], where.c_str());
            }

            Assert::AreEqual (expected.size(), actual.size(), where.c_str());
        }



        TEST_METHOD (TheCurrentProcessorsCallsAreListed)
        {
            for (Card card : kCards)
            {
                Z80MachineRig             rig (card);
                std::vector<std::string>  z80   = { "Z80:$0021  CALL Z80:$0030              recorded",
                                                    "Z80:$0003  CALL Z80:$0020              recorded" };
                std::vector<std::string>  m6502 = { "$0300  JSR $0310              recorded",
                                                    "-- power-on at $0300, cycle 0 --" };



                Load (rig);
                rig.session.GetCallRecords().SetRecording (true);
                StepTo (rig, DebugProcessor::Z80, kInner);

                if (card != Card::Premium)
                {
                    z80.push_back ("$0310  switch Z80:$0000 WBOOT        recorded");
                    m6502.insert  (m6502.begin(), "Z80:$0031  switch $0313              recorded");
                }

                z80.push_back ("-- power-on at Z80:$0000, cycle 0 --");
                CheckLines (z80, GetCalls (rig, "Z80"), card);

                //  With the Z80 next, the 6502's list has only the 6502's calls.
                CheckLines ((card == Card::Premium) ? m6502 : std::vector<std::string> (m6502.begin() + 1, m6502.end()), GetCalls (rig, "6502"), card);

                if (card == Card::Premium)
                {
                    continue;
                }

                StepTo (rig, DebugProcessor::M6502, k6502Back);
                CheckLines (m6502, GetCalls (rig, "6502"), card);

                //  The Z80's call returns, and the loop calls again.
                StepTo (rig, DebugProcessor::Z80, kInner);
                CheckLines (z80, GetCalls (rig, "Z80"), card);
            }
        }



        TEST_METHOD (TheJsonHasTheProcessor)
        {
            for (Card card : kShared)
            {
                Z80MachineRig  rig (card);
                std::string    json;



                Load (rig);
                rig.session.GetCallRecords().SetRecording (true);
                StepTo (rig, DebugProcessor::Z80, kInner);
                rig.RunOk ("CPU Z80");
                json = ReplyJson::WriteReply (rig.RunOk ("CALLS"), std::nullopt);

                Assert::IsTrue (json.contains (R"("callSite":33,"target":48,"type":"CALL")"), TextEncoding::NarrowToWide (json).c_str());
                Assert::IsTrue (json.contains (R"("stackLevel":12284,"verified":true,"symbol":null,"note":null,"cpu":"z80")"), TextEncoding::NarrowToWide (json).c_str());
                Assert::IsTrue (json.contains (R"("callSite":784,"target":0,"type":"switch")"), TextEncoding::NarrowToWide (json).c_str());
                Assert::IsTrue (json.contains (R"("stackLevel":null,"verified":true,"symbol":"WBOOT","note":null})"), TextEncoding::NarrowToWide (json).c_str());
            }
        }



        TEST_METHOD (ThePanesRows)
        {
            Z80MachineRig                    rig (Card::SoftCard);
            std::vector<CallStackPane::Row>  rows;



            Load (rig);
            rig.session.GetCallRecords().SetRecording (true);
            StepTo (rig, DebugProcessor::Z80, kInner);
            rig.RunOk ("CPU Z80");
            rig.RunOk ("SYM INNER = 30");
            rows = CallStackPane::GetRows (rig.session.GetCallStack());

            Assert::AreEqual ((size_t) 4, rows.size());
            Assert::AreEqual (std::wstring (L"$0021"),              rows[0].site);
            Assert::AreEqual (std::wstring (L"CALL $0030 INNER"),   rows[0].routine);
            Assert::AreEqual ((int) DebugProcessor::Z80, (int)      rows[0].processor);
            Assert::AreEqual ((Word) 0x0021,                        rows[0].address);
            Assert::AreEqual ((Word) 0x3FFA,                        rows[0].returnMemory.value_or (0), L"the return address in the 6502's memory");
            Assert::IsFalse  (rows[0].isDim);
            Assert::AreEqual (std::wstring (L"6502 $0310"),         rows[2].site);
            Assert::AreEqual (std::wstring (L"switch $0000 WBOOT"), rows[2].routine);
            Assert::AreEqual ((int) DebugProcessor::M6502, (int)    rows[2].processor);
            Assert::IsFalse  (rows[2].returnMemory.has_value());

            //  The CALL is written over.
            rig.PutZ80 (0x0021, { 0x00 });
            rows = CallStackPane::GetRows (rig.session.GetCallStack());
            Assert::IsTrue (rows[0].isDim);
            Assert::IsTrue (rows[0].tip.starts_with (L"The CALL to $0030"), rows[0].tip.c_str());
            Assert::IsFalse (rows[1].isDim);

            StepTo (rig, DebugProcessor::M6502, k6502Back);
            rig.RunOk ("CPU 6502");
            rows = CallStackPane::GetRows (rig.session.GetCallStack());
            Assert::AreEqual (std::wstring (L"Z80 $0031"),       rows[0].site.substr (0, 9));
            Assert::AreEqual (std::wstring (L"switch $0313"), rows[0].routine);
            Assert::AreEqual ((int) DebugProcessor::Z80, (int)   rows[0].processor);
        }



        //  The record made with no debugger is the one the debugger makes.
        TEST_METHOD (TheRecordMadeWithNoDebuggerIsTheSame)
        {
            for (Card card : kCards)
            {
                static constexpr int            kSteps = 3000;
                std::unique_ptr<Z80MachineRig>  one    = std::make_unique<Z80MachineRig> (card);
                std::unique_ptr<Z80MachineRig>  two    = std::make_unique<Z80MachineRig> (card);
                ReverseController               history (two->machine);
                LiveCallRecord                  live    (two->machine);
                CallRecord                      record;
                CallRecord                      copy;
                CallRecordCopies                copies;
                HRESULT                         hr      = S_OK;



                Load (*one);
                Load (*two);
                one->session.GetCallRecords().SetRecording (true);
                hr = history.Start (ReverseSettings());
                AssertSucceeded (hr, L"Start");
                live.Start (history);

                for (int i = 0; i < kSteps; i++)
                {
                    one->machine.GetRunner().StepOne();
                    two->machine.GetRunner().StepOne();
                }

                live.Stop();
                Assert::IsTrue (live.TryTake (record, copies), L"the record is whole");
                copy = one->session.GetCallRecords().GetRecord();
                Assert::IsTrue (copy.z80.isActive, L"the Z80's part");
                Z80CallStackRecorderTests::CheckSame (copy.z80, record.z80, std::format (L"card {}", (int) card).c_str());
            }
        }



        //  A record rebuilt from history has the calls made before the debugger
        //  attached, and so does one rebuilt after a step back.
        TEST_METHOD (TheRecordIsRebuiltFromHistory)
        {
            for (Card card : kCards)
            {
                static constexpr int            kBefore = 2000;
                std::unique_ptr<Z80MachineRig>  rig     = std::make_unique<Z80MachineRig> (card);
                std::unique_ptr<Z80MachineRig>  other   = std::make_unique<Z80MachineRig> (card);
                ReverseController               controller (rig->machine);
                InlineWorkQueue                 queue;
                ScratchCallReplayer             replayer;
                CallStackHistory                history (rig->machine, rig->session);
                ReverseResult                   result;
                std::wstring                    where   = std::format (L"card {}", (int) card);
                HRESULT   hr       = S_OK;
                uint64_t  position = 0;
                auto                            drain   = [&]
                {
                    for (int i = 0; i < 10 && history.IsRebuilding(); i++)
                    {
                        queue.WaitAll();
                        history.Service();
                    }

                    Assert::IsFalse (history.IsRebuilding(), where.c_str());
                };
                auto                            check   = [&] (const wchar_t * what)
                {
                    position = rig->machine.GetRunner().GetPosition();
                    Assert::IsTrue (other->machine.GetRunner().GetPosition() <= position, what);

                    while (other->machine.GetRunner().GetPosition() < position)
                    {
                        other->machine.GetRunner().StepOne();
                    }

                    Z80CallStackRecorderTests::CheckSame (other->session.GetCallRecords().GetRecord().z80, rig->session.GetCallRecords().GetRecord().z80, (where + L": " + what).c_str());
                };



                Load (*rig);
                Load (*other);
                other->session.GetCallRecords().SetRecording (true);
                hr = controller.Start (ReverseSettings());
                AssertSucceeded (hr, L"Start");
                replayer.SetWorkQueue (&queue);
                replayer.SetMachine   (rig->machine.GetConfig(), rig->machine.GetCurrentMachineName());
                history.Attach        (&controller, &replayer);

                for (int i = 0; i < kBefore; i++)
                {
                    rig->machine.GetRunner().StepOne();
                }

                StepTo (*rig, DebugProcessor::Z80, kInner);
                rig->session.GetCallRecords().SetRecording (true);
                Assert::AreEqual ((size_t) 0, rig->session.GetCallRecords().GetRecord().z80.frames.size(), L"no earlier calls yet");
                history.Service();
                drain();

                Assert::AreEqual ((size_t) 2, rig->session.GetCallRecords().GetRecord().z80.frames.size(), where.c_str());
                check (L"after the first rebuild");

                for (int i = 0; i < 40; i++)
                {
                    rig->machine.GetRunner().StepOne();
                }

                position = rig->machine.GetRunner().GetPosition();

                history.OnMoving();

                for (int i = 0; i < 5; i++)
                {
                    hr = controller.GetStepper().StepBack (result);
                    AssertSucceeded (hr, L"StepBack");
                }

                Assert::IsTrue (rig->machine.GetRunner().GetPosition() < position, L"the machine is earlier");
                history.OnMoved (false);
                history.Service();
                drain();
                check (L"after a step back");
                history.Attach (nullptr, nullptr);
            }
        }



        //  A reset starts the Z80's calls over.
        TEST_METHOD (AResetEndsTheCalls)
        {
            Z80MachineRig  rig (Card::SoftCard);
            CallStackData  data;



            Load (rig);
            rig.session.GetCallRecords().SetRecording (true);
            StepTo (rig, DebugProcessor::Z80, kInner);
            rig.machine.SoftReset();
            rig.session.OnReset (false);
            rig.RunOk ("CPU Z80");
            data = rig.session.GetCallStack();

            Assert::AreEqual ((size_t) 1, data.rows.size());
            Assert::AreEqual (std::string ("reset at Z80:$0000"), CallStack::DescribeBreak (*data.rows[0].chainBreak));
        }



        //  Turning the record off ends the reports of the Z80's instructions, and
        //  a walk finds the calls without it.
        TEST_METHOD (WithNoRecordTheStackIsWalked)
        {
            for (Card card : kCards)
            {
                Z80MachineRig             rig (card);
                std::vector<std::string>  expected = { "Z80:$0021  CALL Z80:$0030              guessed",
                                                       "Z80:$0003  CALL Z80:$0020              guessed" };



                Load (rig);
                rig.session.GetCallRecords().SetRecording (true);
                Assert::IsTrue (rig.machine.GetRunner().GetZ80Watcher() != nullptr, L"recording");
                rig.session.GetCallRecords().SetRecording (false);
                Assert::IsTrue (rig.machine.GetRunner().GetZ80Watcher() == nullptr, L"off");
                StepTo (rig, DebugProcessor::Z80, kInner);
                CheckLines (expected, GetCalls (rig, "Z80"), card);
            }
        }



        //  A Z80 program's change to another stack doesn't put the calls before it
        //  in doubt, and a removed return address does.
        TEST_METHOD (TheTextOfEachBreak)
        {
            Z80CallRecord  record;
            CallStackData  data;
            auto           text = [] (CallBreakKind kind, Byte opcode)
            {
                return CallStack::DescribeBreak (CallStackBreak { kind, 0x1234, opcode, DebugProcessor::Z80 });
            };



            Assert::AreEqual (std::string ("LD SP at Z80:$1234 changed to another stack"),                        text (CallBreakKind::Txs, 0x31));
            Assert::AreEqual (std::string ("POP at Z80:$1234 pulled a return address"),                           text (CallBreakKind::PulledReturn, 0xE1));
            Assert::AreEqual (std::string ("INC SP at Z80:$1234 pulled a return address"),                        text (CallBreakKind::PulledReturn, 0x33));
            Assert::AreEqual (std::string ("RET at Z80:$1234 returned to an address its call did not push"),      text (CallBreakKind::ReturnMismatch, 0xC8));
            Assert::AreEqual (std::string ("RETI at Z80:$1234 returned to an address its call did not push"),     text (CallBreakKind::ReturnMismatch, 0x4D));

            record.isActive = true;
            record.frames.resize (2);
            record.breaks.push_back ({ { CallBreakKind::Txs, 0x1234, 0x31, DebugProcessor::Z80 }, 2 });
            data = CallStack::BuildZ80 (CallStackMechanism::Recorded, record, 0, [] (Word) { return (Byte) 0; });
            Assert::IsTrue (data.rows[1].frame->isVerified, L"below a change of stack");

            record.breaks.push_back ({ { CallBreakKind::PulledReturn, 0x1234, 0xE1, DebugProcessor::Z80 }, 1 });
            data = CallStack::BuildZ80 (CallStackMechanism::Recorded, record, 0, [] (Word) { return (Byte) 0; });
            Assert::IsTrue  (data.rows[1].frame->isVerified, L"above the POP");
            Assert::IsFalse (data.rows[3].frame->isVerified, L"below it");
        }
    };
}
