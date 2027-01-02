#include "Pch.h"

#include "Debugger/DebugHandlerSet.h"
#include "Debugger/ProcessorContext.h"
#include "Debugger/ReplyJson.h"
#include "Machines/Apple2/Apple2e/PremiumSoftCard.h"
#include "HandlerTestRig.h"
#include "TestHelpers.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  Z80ConsoleTests
//
//  The Z80's registers, memory and code in the debugger's commands, against a
//  mock target with a Z80, and the target's Z80 against machines with a card.
//
////////////////////////////////////////////////////////////////////////////////

namespace DebuggerTests
{
    TEST_CLASS (Z80ConsoleTests)
    {
    public:

        struct Rig : HandlerRig<RegisterHandlers>
        {
            DebugHandlerSet  all;

            explicit Rig (bool hasZ80 = true)
            {
                target.registers  = { 0x0300, 0x41, 0x01, 0x02, 0xFF, 0x30 };
                target.hasZ80     = hasZ80;

                target.z80Registers.af            = 0x4181;
                target.z80Registers.bc            = 0x1234;
                target.z80Registers.de            = 0x5678;
                target.z80Registers.hl            = 0x9ABC;
                target.z80Registers.afAlt         = 0x0001;
                target.z80Registers.bcAlt         = 0x0002;
                target.z80Registers.deAlt         = 0x0003;
                target.z80Registers.hlAlt         = 0x0004;
                target.z80Registers.ix            = 0x1111;
                target.z80Registers.iy            = 0x2222;
                target.z80Registers.sp            = 0x3000;
                target.z80Registers.pc            = 0x0100;
                target.z80Registers.i             = 0x05;
                target.z80Registers.r             = 0x06;
                target.z80Registers.interruptMode = 1;
                target.z80Registers.iff1          = true;

                all.Attach (session);
            }
        };

        static void Put (Rig & rig, Word address, std::initializer_list<Byte> bytes)
        {
            std::ranges::copy (bytes, rig.target.z80Memory.begin() + address);
        }

        static SlotConfig MakeSoftCard()
        {
            SlotConfig  slot;



            slot.slot   = 4;
            slot.device = kpszSoftCardDevice;
            return slot;
        }



        TEST_METHOD (R_ShowsTheZ80sRegistersWhileItIsCurrent)
        {
            Rig  rig;



            Assert::AreEqual (std::string ("CPU: 65C02"), rig.RunOk ("CPU").text.at (0));
            Assert::AreEqual (std::string ("CPU: Z80"),   rig.RunOk ("cpu z80").text.at (0));
            Assert::AreEqual (std::string ("CPU: Z80"),   rig.RunOk ("CPU").text.at (0));

            for (const char * mode : { "APPLEWIN", "WINDBG" })
            {
                Rig    each;
                Reply  reply;



                each.RunOk ("CPU Z80");
                each.RunOk (std::format ("MODE {}", mode));
                reply = each.RunOk ("r");

                Assert::AreEqual (std::string ("AF:4181 BC:1234 DE:5678 HL:9ABC IX:1111 IY:2222 SP:3000 PC:0100  S......C"),       reply.text.at (0));
                Assert::AreEqual (std::string ("AF':0001 BC':0002 DE':0003 HL':0004 I:05 R:06 IM:1 IFF1:1 IFF2:0"), reply.text.at (1));
            }

            Assert::AreEqual (std::string ("CPU: 65C02"), rig.RunOk ("CPU 6502").text.at (0));
            Assert::IsTrue   (rig.RunOk ("R").text.at (0).starts_with ("A:41 X:01"));
        }



        TEST_METHOD (APrefixSelectsTheProcessorForOneLine)
        {
            Rig  rig;



            Assert::IsTrue   (rig.RunOk ("Z80:R").text.at (0).starts_with ("AF:4181"));
            Assert::IsTrue   (rig.RunOk ("R").text.at (0).starts_with ("A:41 X:01"));

            rig.RunOk ("z80:R HL=C000");
            Assert::AreEqual (0xC000, (int) rig.target.z80Registers.hl);

            rig.RunOk ("CPU Z80");
            Assert::IsTrue   (rig.RunOk ("M6502:R").text.at (0).starts_with ("A:41 X:01"));
            Assert::IsTrue   (rig.RunOk ("R").text.at (0).starts_with ("AF:4181"));
        }



        TEST_METHOD (RegistersAndFlagsAreSetByTheirZ80Names)
        {
            Rig  rig;



            rig.RunOk ("CPU Z80");
            rig.RunOk ("R BC 0102");
            rig.RunOk ("R C=FF");
            rig.RunOk ("R AF'=BEEF");
            rig.RunOk ("R IM 2");
            Assert::AreEqual (0x01FF, (int) rig.target.z80Registers.bc);
            Assert::AreEqual (0xBEEF, (int) rig.target.z80Registers.afAlt);
            Assert::AreEqual (2,      (int) rig.target.z80Registers.interruptMode);

            rig.RunOk ("SE H");
            Assert::AreEqual (0x4191, (int) rig.target.z80Registers.af);
            rig.RunOk ("CL S");
            Assert::AreEqual (0x4111, (int) rig.target.z80Registers.af);

            rig.target.z80Registers.isHalted = true;
            rig.RunOk ("= 0200");
            Assert::AreEqual (0x0200, (int) rig.target.z80Registers.pc);
            Assert::IsFalse  (rig.target.z80Registers.isHalted);

            rig.RunFails ("R B 100", "value out of range");
            rig.RunFails ("R IM 3",  "value out of range");
            rig.RunFails ("R Y 1",   "invalid arguments");
            rig.RunFails ("SE D",    "invalid arguments");

            Assert::AreEqual (0x41,   (int) rig.target.registers.a);
            Assert::AreEqual (0x0300, (int) rig.target.registers.pc);
        }



        TEST_METHOD (MemoryCommandsUseTheCurrentProcessorsAddresses)
        {
            Rig  rig;



            rig.target.memory[0x0200]    = 0x65;
            rig.target.z80Memory[0x0200] = 0x80;

            Assert::IsTrue (rig.RunOk ("D 200,1").text.at (0).starts_with ("0200: 65"));
            Assert::IsTrue (rig.RunOk ("D Z80:200,1").text.at (0).starts_with ("Z80:0200: 80"));

            rig.RunOk ("CPU Z80");
            Assert::IsTrue (rig.RunOk ("D 200,1").text.at (0).starts_with ("Z80:0200: 80"));
            Assert::IsTrue (rig.RunOk ("D M6502:200,1").text.at (0).starts_with ("0200: 65"));

            rig.RunOk ("MEB 201 11 22");
            Assert::AreEqual (0x11, (int) rig.target.z80Memory[0x0201]);
            Assert::AreEqual (0x22, (int) rig.target.z80Memory[0x0202]);
            Assert::AreEqual (0,    (int) rig.target.memory[0x0201]);

            // BC and DE are bytes here, and a pair in an expression.
            rig.RunOk ("MEB 210 BC DE");
            Assert::AreEqual (0xBC, (int) rig.target.z80Memory[0x0210]);
            Assert::AreEqual (0xDE, (int) rig.target.z80Memory[0x0211]);
            rig.target.z80Memory[0x1234] = 0x77;
            Assert::IsTrue (rig.RunOk ("D BC,1").text.at (0).starts_with ("Z80:1234: 77"));
        }



        TEST_METHOD (U_ListsZ80InstructionsAndContinues)
        {
            Rig      rig;
            TestCpu  cpu;



            cpu.InitForTest();
            rig.target.instructionSet = cpu.GetInstructionSet();

            Put (rig, 0x0100, { 0x21, 0x34, 0x12, 0xCB, 0x46, 0xDD, 0x7E, 0x05, 0xC9 });
            rig.RunOk ("CPU Z80");

            Reply  reply = rig.RunOk ("U PC:108");



            Assert::AreEqual ((size_t) 4, reply.text.size());
            Assert::AreEqual (std::string ("Z80:0100: 21 34 12    TPA LD   HL,$1234"), reply.text[0]);
            Assert::IsTrue   (reply.text[1].starts_with ("Z80:0103: CB 46"));
            Assert::IsTrue   (reply.text[2].starts_with ("Z80:0105: DD 7E 05"));
            Assert::IsTrue   (reply.text[3].starts_with ("Z80:0108: C9"));
            Assert::IsTrue   (rig.RunOk ("U").text[0].starts_with ("Z80:0109:"));

            // The 6502's next listing is apart from the Z80's.
            Assert::IsTrue   (rig.RunOk ("U M6502:300").text[0].starts_with ("0300:"));
            Assert::IsTrue   (rig.RunOk ("Z80:U 100").text[0].starts_with ("Z80:0100:"));
        }



        TEST_METHOD (U_StopsAtTheEndOfMemory)
        {
            Rig    rig;
            Reply  reply;



            Put (rig, 0xFFFE, { 0x00, 0xC3 });
            reply = rig.RunOk ("U Z80:FFFE");
            Assert::AreEqual ((size_t) 2, reply.text.size());
        }



        TEST_METHOD (STACK_ListsWordsFromSP)
        {
            Rig    rig;
            Reply  reply;



            Put (rig, 0x3000, { 0x34, 0x12, 0x78, 0x56 });
            reply = rig.RunOk ("Z80:STACK");
            Assert::AreEqual (std::string ("SP:3000"),        reply.text.at (0));
            Assert::AreEqual (std::string ("Z80:3000: 1234"), reply.text.at (1));
            Assert::AreEqual (std::string ("Z80:3002: 5678"), reply.text.at (2));
        }



        TEST_METHOD (ExpressionsReadTheCurrentProcessor)
        {
            Rig   rig;
            Word  value = 0;



            Assert::IsFalse  (rig.session.TryGetRegister ("HL", value));
            rig.RunOk ("CPU Z80");
            Assert::IsTrue   (rig.session.TryGetRegister ("HL", value));
            Assert::AreEqual (0x9ABC, (int) value);
            Assert::IsFalse  (rig.session.TryGetRegister ("X", value));
        }



        TEST_METHOD (ABreakpointsConditionReadsThe6502WhileTheZ80IsCurrent)
        {
            Rig                rig;
            ProcessorContext   context (rig.session, DebugProcessor::M6502);
            Word               value = 0;
            Byte               byte  = 0;



            rig.target.memory[0x0200]    = 0x65;
            rig.target.z80Memory[0x0200] = 0x80;
            rig.RunOk ("CPU Z80");

            Assert::IsFalse  (context.IsZ80());
            Assert::IsTrue   (context.TryGetRegister ("X", value));
            Assert::AreEqual (1, (int) value);
            Assert::IsTrue   (context.TryPeek (0x0200, byte));
            Assert::AreEqual (0x65, (int) byte);
        }



        TEST_METHOD (CommandsForThe6502OnlyFailForTheZ80)
        {
            Rig  rig;



            for (const char * line : { "Z80:JSR 300", "Z80:NOP", "Z80:POP", "Z80:PUSH 1", "Z80:A 300" })
            {
                rig.RunFails (line, "6502 only");
            }

            rig.RunFails ("Z80:BPL", "illegal address");
            Assert::AreEqual (0xFF, (int) rig.target.registers.sp);
        }



        TEST_METHOD (AMachineWithoutAZ80HasOnlyThe6502)
        {
            Rig  rig (false);



            rig.RunFails ("CPU Z80",      "no Z80");
            rig.RunFails ("Z80:R",        "no Z80");
            rig.RunFails ("D Z80:100,1",  "no Z80");
            Assert::AreEqual (std::string ("CPU: 65C02"), rig.RunOk ("CPU 6502").text.at (0));
            Assert::IsTrue   (rig.RunOk ("M6502:R").text.at (0).starts_with ("A:41 X:01"));
            Assert::IsTrue   (rig.RunOk ("M6502:D 300,1").text.at (0).starts_with ("0300:"));
        }



        TEST_METHOD (AStopSelectsTheProcessorWithControl)
        {
            Rig        rig;
            StopEvent  other;



            other.reason = StopReason::Watchpoint;

            rig.target.nextProcessor = DebugProcessor::Z80;
            rig.target.Stop (StopEvent());
            Assert::IsTrue (rig.session.GetProcessor() == DebugProcessor::Z80);

            rig.target.nextProcessor = DebugProcessor::M6502;
            rig.target.Stop (StopEvent());
            Assert::IsTrue (rig.session.GetProcessor() == DebugProcessor::M6502);

            // With both running, only a pause changes the choice.
            rig.target.isZ80Exclusive = false;
            rig.target.nextProcessor  = DebugProcessor::Z80;
            rig.target.Stop (other);
            Assert::IsTrue (rig.session.GetProcessor() == DebugProcessor::M6502);

            rig.target.Stop (StopEvent());
            Assert::IsTrue (rig.session.GetProcessor() == DebugProcessor::Z80);

            rig.target.nextProcessor  = DebugProcessor::M6502;
            rig.target.Stop (other);
            Assert::IsTrue (rig.session.GetProcessor() == DebugProcessor::Z80);
        }



        TEST_METHOD (MonitorAndGSSquaredUseASlashAfterTheProcessor)
        {
            Rig  rig;



            Put (rig, 0x0200, { 0xC9 });

            rig.RunOk ("MODE MONITOR");
            Assert::IsTrue (rig.RunOk ("Z80/200.200").text.at (0).starts_with ("Z80/0200-"));
            Assert::IsTrue (rig.RunOk ("Z80/200L").text.at (0).starts_with ("Z80/0200-   C9"));

            rig.RunOk ("/MODE GSSQUARED");
            Assert::IsTrue (rig.RunOk ("Z80/200.200").text.at (0).starts_with ("Z80/0200"));
            Assert::IsTrue (rig.RunOk ("Z80/200l").text.at (0).starts_with ("Z80/0200: C9"));
        }



        TEST_METHOD (JsonHasTheProcessor)
        {
            Rig          rig;
            std::string  json;



            json = ReplyJson::WriteReply (rig.RunOk ("Z80:R"), 1);
            Assert::IsTrue (json.find ("\"cpu\":\"z80\"") != std::string::npos);
            Assert::IsTrue (json.find ("\"hl\":39612")   != std::string::npos);

            json = ReplyJson::WriteReply (rig.RunOk ("R"), 1);
            Assert::IsTrue (json.find ("\"cpu\"") == std::string::npos);

            json = ReplyJson::WriteReply (rig.RunOk ("D Z80:100,1"), 1);
            Assert::IsTrue (json.find ("{\"kind\":\"memory\",\"cpu\":\"z80\",") != std::string::npos);
        }



        TEST_METHOD (ASoftCardsZ80ReadsTheApplesMemoryAtItsAddresses)
        {
            TestMachine         machine ("Apple2Plus", [] (MachineConfig & config) { config.slots = { MakeSoftCard() }; });
            MachineDebugTarget  target  (machine);
            Byte                value   = 0;
            Z80Registers        registers;



            machine.PowerCycle();
            machine.GetMemoryBus().WriteByte (0x1100, 0x5A);
            machine.GetMemoryBus().WriteByte (0x0400, 0xC1);

            Assert::IsTrue   (target.HasZ80());
            Assert::IsTrue   (target.IsZ80Exclusive());
            Assert::IsTrue   (target.GetNextProcessor() == DebugProcessor::M6502);
            Assert::IsTrue   (target.TryPeekZ80 (0x0100, value));
            Assert::AreEqual (0x5A, (int) value);
            Assert::IsTrue   (target.TryPeekZ80 (0xF400, value));
            Assert::AreEqual (0xC1, (int) value);
            Assert::IsFalse  (target.TryPeekZ80 (0xE000, value), L"the Apple's I/O page");

            Assert::IsTrue   (target.TrySelectMemorySpace ("Z80"));
            Assert::IsTrue   (target.TryPoke (0x0101, 0x77));
            Assert::IsTrue   (target.GetRegion (0xE000) == MemoryRegion::Io);
            Assert::IsTrue   (target.TrySelectMemorySpace (""));
            Assert::AreEqual (0x77, (int) machine.GetMemoryBus().ReadByte (0x1101));

            registers.hl = 0x1234;
            target.SetZ80Registers (registers);
            Assert::AreEqual (0x1234, (int) target.GetZ80Registers().hl);

            machine.GetMemoryBus().WriteByte (0xC400, 0);
            Assert::IsTrue   (target.GetNextProcessor() == DebugProcessor::Z80);
        }



        TEST_METHOD (APremiumSoftCardsZ80ReadsTheMemoryOnItsCard)
        {
            TestMachine         machine ("Apple2e", [] (MachineConfig & config) { config.auxCard = kpszPremiumSoftCard; });
            MachineDebugTarget  target  (machine);
            Byte                value   = 0;



            machine.PowerCycle();
            machine.GetPremiumSoftCard()->WriteMemory (0xE000, 0x42);

            Assert::IsTrue   (target.HasZ80());
            Assert::IsFalse  (target.IsZ80Exclusive());
            Assert::IsTrue   (target.TryPeekZ80 (0xE000, value));
            Assert::AreEqual (0x42, (int) value);

            Assert::IsTrue   (target.TrySelectMemorySpace ("Z80"));
            Assert::IsTrue   (target.TryPoke (0xC000, 0x99));
            Assert::IsTrue   (target.GetRegion (0xC000) == MemoryRegion::AuxRam);
            Assert::IsTrue   (target.TrySelectMemorySpace (""));
            Assert::AreEqual (0x99, (int) machine.GetPremiumSoftCard()->ReadMemory (0xC000));
        }



        TEST_METHOD (AMachineWithNoCardHasNoZ80Space)
        {
            TestMachine         machine ("Apple2e");
            MachineDebugTarget  target  (machine);



            machine.PowerCycle();
            Assert::IsFalse (target.HasZ80());
            Assert::IsFalse (target.TrySelectMemorySpace ("Z80"));
            Assert::IsFalse (target.TrySelectMemorySpace ("M6502"));
        }
    };
}
