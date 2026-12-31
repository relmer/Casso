#include "Pch.h"

#include "MockExpressionContext.h"
#include "Z80MachineRig.h"
#include "Ui/Debugger/DebuggerViewState.h"
#include "Ui/Debugger/Panes/WatchesPane.h"
#include "Ui/Debugger/WatchEdits.h"
#include "Ui/Debugger/Z80CodeAnnotations.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





namespace Z80EffectTests
{
    ////////////////////////////////////////////////////////////////////////////////
    //
    //  EffectRig
    //
    //  A machine with a Z80 card, and one instruction at a time at the Z80's PC.
    //
    ////////////////////////////////////////////////////////////////////////////////

    struct EffectRig : Z80MachineRig
    {
        static constexpr Word  kAt = 0x0100;

        std::unique_ptr<DebuggerViewState>  view = std::make_unique<DebuggerViewState>();
        DebuggerViewSnapshot                snapshot;



        explicit EffectRig (Card which) : Z80MachineRig (which)
        {
            Start();
            RunOk ("R AF 0000");
            RunOk ("R SP 3000");
            RunOk ("R PC 0100");
        }

        const DebuggerViewSnapshot & Build()
        {
            snapshot = view->Build (session);
            return snapshot;
        }

        const DebuggerViewSnapshot::CodeLine & GetLine (Word address)
        {
            auto  found = std::ranges::find (snapshot.code, address, &DebuggerViewSnapshot::CodeLine::address);



            Assert::IsTrue (found != snapshot.code.end(), L"the line is in view");
            return *found;
        }

        const DebuggerViewSnapshot::CodeLine & Show (std::initializer_list<Byte> bytes, std::initializer_list<const char *> registers = {})
        {
            for (const char * each : registers)
            {
                RunOk (std::string ("R ") + each);
            }

            PutZ80 (kAt, bytes);
            Build();
            return GetLine (kAt);
        }

        void Check (std::initializer_list<Byte> bytes, std::initializer_list<const char *> registers, const char * annotation, const char * effect)
        {
            const DebuggerViewSnapshot::CodeLine  & line  = Show (bytes, registers);
            std::wstring                            where = TextEncoding::NarrowToWide (std::format ("{} on card {}", line.instruction, (int) card));



            Assert::AreEqual (std::string (annotation), line.annotation, where.c_str());
            Assert::AreEqual (std::string (effect),     line.effect,     where.c_str());
        }

        void Step()
        {
            sink.stops.clear();
            RunOk ("T");
            Assert::AreEqual ((size_t) 1, sink.stops.size());
        }

        std::string GetAuto (const std::string & key) const
        {
            auto  found = std::ranges::find (snapshot.autoWatches, key, &DebuggerViewSnapshot::AutoWatchLine::key);



            return (found == snapshot.autoWatches.end()) ? std::string ("none")
                                                         : std::format ("{}={}{}{}{}", found->label, found->value, found->isRead ? " read" : "",
                                                                        found->isWrite ? " written" : "", found->isPrevious ? " previous" : "");
        }

        int GetAutoIndex (const std::string & key) const
        {
            return (int) (std::ranges::find (snapshot.autoWatches, key, &DebuggerViewSnapshot::AutoWatchLine::key) - snapshot.autoWatches.begin());
        }
    };





    ////////////////////////////////////////////////////////////////////////////////
    //
    //  Z80EffectTests
    //
    //  The words beside a line of Z80 code, and the automatic watches of its
    //  instruction. No device or memory changes when they are made.
    //
    ////////////////////////////////////////////////////////////////////////////////

    TEST_CLASS (Z80EffectTests)
    {
    public:

        using Card = Z80MachineRig::Card;

        static constexpr Card  kCards[] = { Card::SoftCard, Card::ZRam, Card::Premium };



        TEST_METHOD (RegistersAndFlags)
        {
            EffectRig  rig (Card::SoftCard);



            rig.Check ({ 0x3E, 0x5A },       {},                         "",               "A=5A; 7 T-states");
            rig.Check ({ 0x3E, 0x5A },       { "A 5A" },                 "",               "7 T-states");
            rig.Check ({ 0x3C },             { "AF 7F00" },              "A=7F",           "A=80 S=1 H=1 P/V=1; 4 T-states");
            rig.Check ({ 0x88 },             { "AF 0101", "B 02" },      "A=01 B=02 C=1",  "A=04 C=0; 4 T-states");
            rig.Check ({ 0x23 },             { "HL 12FF" },              "HL=12FF",        "HL=1300; 6 T-states");
            rig.Check ({ 0x24 },             { "AF 0000", "HL 1234" },   "H=12",           "H=13; 4 T-states");
            rig.Check ({ 0xDD, 0x21, 0x34, 0x12 }, {},                   "",               "IX=1234; 14 T-states");
            rig.Check ({ 0x08 },             { "AF 1140", "AF' 2201" },  "AF=1140 AF'=2201", "AF=2201 AF'=1140; 4 T-states");
            rig.Check ({ 0xF9 },             { "HL 2468" },              "HL=2468",        "SP=2468; 6 T-states");
            rig.Check ({ 0xED, 0x47 },       { "A 33" },                 "A=33",           "I=33; 9 T-states");
            rig.Check ({ 0xFB },             {},                         "",               "IFF1=1 IFF2=1; 4 T-states");
            rig.Check ({ 0xED, 0x5E },       {},                         "",               "IM=2; 8 T-states");
            rig.Check ({ 0x00 },             {},                         "",               "4 T-states");
        }



        TEST_METHOD (MemoryAndThePush)
        {
            for (Card card : kCards)
            {
                EffectRig  rig (card);



                rig.PutZ80 (0x2000, { 0x34, 0x12, 0x99 });
                rig.PutZ80 (0x3000, { 0x78, 0x56 });

                rig.Check ({ 0x7E },                   { "HL 2000" },              "HL=2000 $2000=34",             "A=34; 7 T-states");
                rig.Check ({ 0x2A, 0x00, 0x20 },       {},                         "$2000=1234",                   "HL=1234; 16 T-states");
                rig.Check ({ 0x77 },                   { "A 41", "HL 2000" },      "A=41 HL=2000 $2000=34",        "$2000=41; 7 T-states");
                rig.Check ({ 0x22, 0x00, 0x20 },       { "HL ABCD" },              "HL=ABCD $2000=1234",           "$2000=ABCD; 16 T-states");
                rig.Check ({ 0xDD, 0x7E, 0x02 },       { "A 00", "IX 2000" },      "IX=2000 $2002=99",             "A=99; 19 T-states");
                rig.Check ({ 0xFD, 0x7E, 0xFF },       { "A 00", "IY 2003" },      "IY=2003 $2002=99",             "A=99; 19 T-states");
                rig.Check ({ 0xE3 },                   { "HL 1111" },              "HL=1111 SP=3000 $3000=5678",   "HL=5678 $3000=1111; 19 T-states");
                rig.Check ({ 0xD5 },                   { "DE BEEF" },              "DE=BEEF",                      "SP=2FFE pushed $BEEF; 11 T-states");
                rig.Check ({ 0xE1 },                   { "HL 1111" },              "",                             "HL=5678 SP=3002; 10 T-states");
                rig.Check ({ 0xCD, 0x34, 0x12 },       {},                         "",                             "SP=2FFE pushed $0103 (return address) PC=$1234; 17 T-states");
                rig.Check ({ 0xCF },                   {},                         "",                             "SP=2FFE pushed $0101 (return address) PC=$0008; 11 T-states");
                rig.Check ({ 0xC9 },                   {},                         "",                             "SP=3002 PC=$5678; 10 T-states");
                rig.Check ({ 0xE9 },                   { "HL 4321" },              "HL=4321",                      "PC=$4321; 4 T-states");
            }
        }



        TEST_METHOD (ABlockInstructionIsOneRepetition)
        {
            EffectRig  rig (Card::Premium);



            rig.PutZ80 (0x2000, { 0x11, 0x22 });
            rig.PutZ80 (0x2800, { 0x33, 0x44 });
            rig.Check  ({ 0xED, 0xB0 }, { "HL 2000", "DE 2800", "BC 0002" }, "BC=0002 DE=2800 HL=2000 $2000=11 $2800=33",
                        "BC=0001 DE=2801 HL=2001 $2800=11 P/V=1 PC=$0100; 21 T-states");
            rig.Check  ({ 0xED, 0xB0 }, { "BC 0001" }, "BC=0001 DE=2800 HL=2000 $2000=11 $2800=33",
                        "BC=0000 DE=2801 HL=2001 $2800=11; 16 T-states");
            rig.Check  ({ 0xED, 0xB0 }, { "HL 2000", "DE 2001" }, "BC=0001 DE=2001 HL=2000 $2000=11 $2001=22",
                        "BC=0000 DE=2002 HL=2001 $2001=11; 16 T-states");
        }



        TEST_METHOD (ABranchIsTakenOrNot)
        {
            EffectRig                               rig  (Card::SoftCard);
            const DebuggerViewSnapshot::CodeLine  * line = nullptr;



            rig.Check ({ 0x28, 0x02 }, { "AF 0040" }, "Z=1", "PC=$0104; 12 T-states");
            Assert::IsTrue  (rig.GetLine (rig.kAt).isTargetTaken);
            Assert::IsTrue  (rig.snapshot.isPcTargetTaken);

            rig.Check ({ 0x28, 0x02 }, { "AF 0000" }, "Z=0", "7 T-states");
            Assert::IsFalse (rig.GetLine (rig.kAt).isTargetTaken);
            Assert::IsFalse (rig.snapshot.isPcTargetTaken);

            rig.Check ({ 0x10, 0x02 }, { "B 01" }, "B=01", "B=00; 8 T-states");
            rig.Check ({ 0xE2, 0x00, 0x02 }, { "AF 0004" }, "P/V=1", "10 T-states");

            //  Another line has what it reads, and no effect.
            line = &rig.Show ({ 0x00, 0x28, 0x02 }, { "AF 0040" });
            Assert::AreEqual (std::string (""),    line->annotation);
            Assert::AreEqual (std::string ("Z=1"), rig.GetLine (rig.kAt + 1).annotation);
            Assert::AreEqual (std::string (""),    rig.GetLine (rig.kAt + 1).effect);
        }



        TEST_METHOD (APortIsNotRead)
        {
            EffectRig  rig (Card::Premium);



            rig.Check ({ 0xDB, 0x10 }, { "A 41" },              "A=41 port $10",         "A=?; 11 T-states");
            rig.Check ({ 0xD3, 0x10 }, { "A 41" },              "A=41 port $10",         "port $10=41; 11 T-states");
            rig.Check ({ 0xED, 0x78 }, { "AF 0000", "BC 0022" }, "BC=0022 port $22",     "A=? S=? Z=? P/V=?; 12 T-states");
        }



        TEST_METHOD (ASwitchIsNotReadOrWritten)
        {
            Byte  value = 0;



            for (Card card : { Card::SoftCard, Card::ZRam })
            {
                EffectRig                             rig  (card);
                DebuggerViewSnapshot::CodeLine        line;



                //  E010H is $C010, which clears the keyboard strobe, and E050H is
                //  $C050, graphics.
                rig.machine.GetRefs().keyboard->PressKey ('A');
                line = rig.Show ({ 0x3A, 0x10, 0xE0 });
                Assert::IsTrue   (line.effect.starts_with ("A="), TextEncoding::NarrowToWide (line.effect).c_str());
                Assert::IsFalse  (line.annotation.contains ("$E010="), L"no value");
                Assert::IsTrue   (rig.target.TryPeekIo (0xC000, value));
                Assert::AreEqual ((Byte) 0xC1, value, L"the key is still there");

                line = rig.Show ({ 0x32, 0x50, 0xE0 }, { "A 00" });
                Assert::IsFalse  (line.annotation.contains ("$E050"), TextEncoding::NarrowToWide (line.annotation).c_str());
                Assert::IsFalse  (line.effect.contains ("$E050"),     TextEncoding::NarrowToWide (line.effect).c_str());
                Assert::IsTrue   (line.annotation.size() > std::string ("A=00 ").size(), L"what the switch does");
            }
        }



        TEST_METHOD (AnAddressHasItsSymbol)
        {
            EffectRig  rig (Card::SoftCard);



            rig.PutZ80 (0x2000, { 0x34 });
            rig.RunOk  ("SYM COUNT = 2000");
            rig.Check  ({ 0x7E }, { "HL 2000" }, "HL=2000 $2000=34; COUNT", "A=34; 7 T-states");

            //  The operand has the symbol, so it isn't there again.
            rig.Check  ({ 0x3A, 0x00, 0x20 }, {}, "$2000=34", "A=34; 13 T-states");
        }



        TEST_METHOD (AHaltedZ80)
        {
            EffectRig  rig (Card::Premium);



            rig.Check ({ 0x76, 0x3C }, {}, "", "halted until an interrupt; 4 T-states");
            rig.Step();
            rig.Build();
            Assert::AreEqual (std::string ("halted until an interrupt"), rig.GetLine (rig.kAt + 1).effect);
            Assert::AreEqual (std::string ("A=00"),                      rig.GetLine (rig.kAt + 1).annotation);
            Assert::AreEqual (std::string ("none"),                      rig.GetAuto ("R:Z80:A"), L"the next instruction isn't next");
        }



        TEST_METHOD (UnknownMemoryIsMarked)
        {
            MockExpressionContext          memory;
            Z80Registers                   registers;
            Z80InstructionTouches::Result  touches;



            memory.unreadable = { 0x2000 };
            registers.af      = 0;
            registers.hl      = 0x2000;

            memory.memory[0]  = 0x7E;                                                          // LD A,(HL)
            touches           = Z80InstructionTouches::Find (memory, registers, 0);
            Assert::AreEqual (Z80InstructionSemantics::kA, touches.unknownRegisters);
            Assert::IsFalse  (touches.isPcUnknown);

            memory.memory[0]  = 0x35;                                                          // DEC (HL)
            touches           = Z80InstructionTouches::Find (memory, registers, 0);
            Assert::AreEqual ((size_t) 1, touches.writes.size());
            Assert::IsTrue   (touches.writes[0].isUnknown);
            Assert::AreEqual ((size_t) 1, touches.addresses.size());
            Assert::IsTrue   (touches.addresses[0].isRead && touches.addresses[0].isWrite);
            Assert::IsTrue   ((touches.unknownFlags & Z80InstructionSemantics::kSign) != 0);
            Assert::IsFalse  ((touches.unknownFlags & Z80InstructionSemantics::kCarry) != 0, L"DEC leaves the carry");

            registers.sp      = 0x2000;
            memory.memory[0]  = 0xC9;                                                          // RET
            touches           = Z80InstructionTouches::Find (memory, registers, 0);
            Assert::IsTrue   (touches.isPcUnknown);
            Assert::IsTrue   (touches.addresses.empty());

            memory.unreadable = { 0x0000 };
            Assert::IsFalse  (Z80InstructionTouches::Find (memory, registers, 0).isKnown);
        }



        TEST_METHOD (NothingChanges)
        {
            for (Card card : kCards)
            {
                EffectRig     rig    (card);
                Z80Registers  before;
                Byte          value  = 0;



                rig.PutZ80 (0x2000, { 0x34 });
                rig.RunOk  ("R HL 2000");
                before = rig.target.GetZ80Registers();
                (void) rig.Show ({ 0x36, 0x77 });                                               // LD (HL),77H
                Assert::IsTrue   (before == rig.target.GetZ80Registers());
                Assert::IsTrue   (rig.target.TryPeekZ80 (0x2000, value));
                Assert::AreEqual ((Byte) 0x34, value);
            }
        }



        TEST_METHOD (TheAutomaticWatches)
        {
            for (Card card : kCards)
            {
                EffectRig  rig (card);



                rig.PutZ80 (0x2000, { 0x34 });
                rig.RunOk  ("SYM COUNT = 2000");
                rig.PutZ80 (rig.kAt, { 0x86, 0x28, 0x00 });                                     // ADD A,(HL); JR Z
                rig.RunOk  ("R HL 2000");
                rig.Build();

                Assert::AreEqual (std::string ("A=00 read written"),              rig.GetAuto ("R:Z80:A"));
                Assert::AreEqual (std::string ("HL=2000 read"),                   rig.GetAuto ("R:Z80:HL"));
                Assert::AreEqual (std::string ("P/V=0 written"),                  rig.GetAuto ("F:Z80:P/V"));
                Assert::AreEqual (std::string ("COUNT Z80:$2000=34 read"),        rig.GetAuto ("M:Z80:2000"));
                Assert::AreEqual (card != Card::Premium,                          rig.snapshot.autoWatches[(size_t) rig.GetAutoIndex ("M:Z80:2000")].memory.has_value());
                Assert::IsFalse  (rig.snapshot.branchedFrom.has_value());

                //  After a step, the ones only the last instruction had are there too.
                rig.Step();
                rig.Build();
                Assert::AreEqual (std::string ("A=34 read written previous"),     rig.GetAuto ("R:Z80:A"));
                Assert::AreEqual (std::string ("Z=0 read"),                       rig.GetAuto ("F:Z80:Z"));
                Assert::AreEqual (std::string ("COUNT Z80:$2000=34 read previous"), rig.GetAuto ("M:Z80:2000"));

                rig.Build();
                Assert::AreEqual (std::string ("A=34 read written previous"),     rig.GetAuto ("R:Z80:A"), L"a second build at one stop");

                //  A change made at the stop isn't a step.
                rig.RunOk ("R BC 1234");
                rig.Build();
                Assert::AreEqual (std::string ("none"),                           rig.GetAuto ("R:Z80:A"));
                rig.RunOk ("R PC 0100");
                rig.RunOk ("R HL 2002");
                rig.Build();
                rig.RunOk ("R PC 0101");
                rig.Build();
                Assert::AreEqual (std::string ("none"),                           rig.GetAuto ("R:Z80:A"), L"the PC was set");

                rig.RunOk ("CPU 6502");
                rig.Build();
                Assert::IsTrue   (std::ranges::none_of (rig.snapshot.autoWatches, [] (const DebuggerViewSnapshot::AutoWatchLine & line) { return line.key.contains ("Z80:"); }));
            }
        }



        TEST_METHOD (AStepThroughABranchHasItsLine)
        {
            EffectRig  rig (Card::SoftCard);



            (void) rig.Show ({ 0x18, 0x02 });
            rig.Step();
            rig.Build();
            Assert::AreEqual ((Word) 0x0104, rig.snapshot.pc);
            Assert::IsTrue   (rig.snapshot.branchedFrom == rig.kAt);
        }



        TEST_METHOD (AnAutomaticWatchCanBeEdited)
        {
            for (Card card : kCards)
            {
                EffectRig   rig   (card);
                Byte                   value = 0;
                WatchEdits::WatchUndo  undo;
                auto        edit  = [&rig, &undo] (const char * key, const char * text)
                {
                    int                          index   = 0;
                    std::vector<DebuggerAction>  actions;



                    rig.Build();
                    index   = rig.GetAutoIndex (key);
                    undo    = WatchEdits::GetWatchUndo (rig.snapshot, std::nullopt, index, 1, CommandMode::AppleWin).value();
                    actions = WatchEdits::GetWatchEditActions (rig.snapshot, std::nullopt, index, 1, text, CommandMode::AppleWin);
                    Assert::AreEqual ((size_t) 1, actions.size());
                    rig.view->GetCommands().ExecuteAction (rig.session, actions[0]);
                };
                auto        restore = [&rig, &undo]() { rig.view->GetCommands().ExecuteAction (rig.session, undo.actions.at (0)); };



                rig.PutZ80 (0x2000, { 0x34 });
                rig.PutZ80 (rig.kAt, { 0x86 });
                rig.RunOk  ("R HL 2000");
                rig.RunOk  ("R AF 1201");

                edit ("R:Z80:HL", "2002");
                Assert::AreEqual ((Word) 0x2002, rig.target.GetZ80Registers().hl);
                restore();
                Assert::AreEqual ((Word) 0x2000, rig.target.GetZ80Registers().hl);

                edit ("F:Z80:P/V", "1");
                Assert::AreEqual ((Word) 0x1205, rig.target.GetZ80Registers().af);
                restore();
                Assert::AreEqual ((Word) 0x1201, rig.target.GetZ80Registers().af);

                edit ("M:Z80:2000", "77");
                Assert::IsTrue   (rig.target.TryPeekZ80 (0x2000, value));
                Assert::AreEqual ((Byte) 0x77, value);
                restore();
                Assert::IsTrue   (rig.target.TryPeekZ80 (0x2000, value));
                Assert::AreEqual ((Byte) 0x34, value);
            }
        }



        TEST_METHOD (TheTypeOfAnAutomaticWatch)
        {
            Assert::AreEqual (std::wstring (L"Memory"),   WatchesPane::GetAutoType ("M:Z80:2000", "Z80:$2000"));
            Assert::AreEqual (std::wstring (L"Symbol"),   WatchesPane::GetAutoType ("M:Z80:2000", "COUNT Z80:$2000"));
            Assert::AreEqual (std::wstring (L"Register"), WatchesPane::GetAutoType ("R:Z80:HL",   "HL"));
        }
    };
}
