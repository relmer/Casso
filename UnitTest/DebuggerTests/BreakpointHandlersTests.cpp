#include "Pch.h"

#include "Debugger/Handlers/BreakpointHandlers.h"
#include "Debugger/Handlers/BreakpointGroupHandlers.h"
#include "Debugger/Handlers/ConfigHandlers.h"
#include "Debugger/Handlers/SymbolHandlers.h"
#include "HandlerTestRig.h"
#include "TestHelpers.h"
#include "MockExpressionContext.h"
#include "Debugger/BreakpointTable.h"
#include "Machines/Apple2/Common/VideoTiming.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointHandlersTests
//
//  Setting, managing, editing and saving breakpoints and watchpoints through
//  the parser and the formatter, against the mock target.
//
////////////////////////////////////////////////////////////////////////////////

namespace DebuggerTests
{
    TEST_CLASS (BreakpointHandlersTests)
    {
    public:

        using Rig        = HandlerRig<BreakpointHandlers>;
        using MachineRig = MachineHandlerRig<BreakpointHandlers>;

        static std::vector<std::string> List (Rig & rig)
        {
            return rig.RunOk ("BPL").text;
        }

        // The opcodes BRK <length> ON arms on the machine's own CPU, in
        // ascending order and written as hex, so a mismatch shows both lists.
        static std::string ArmOpcodes (const char * machine, int length)
        {
            MachineRig   rig (machine);
            std::string  opcodes;
            std::string  on  = std::format ("BRK {} ON", length);
            std::string  off = std::format ("BRK {} OFF", length);



            rig.RunOk (on);

            for (const Breakpoint & entry : rig.session.GetBreakpoints().GetAll())
            {
                if (entry.kind == BreakpointKind::Opcode)
                {
                    opcodes += std::format ("{:02X} ", entry.opcode);
                }
            }

            rig.RunOk (off);
            Assert::IsTrue (rig.session.GetBreakpoints().GetAll().empty(), L"OFF clears every entry ON added");
            return opcodes;
        }



        //  WinDbg's r access is a read or a write, and w is a write alone.
        TEST_METHOD (WinDbg_BaR_StopsOnAReadAndOnAWrite)
        {
            for (BusAccess access : { BusAccess::Read, BusAccess::Write })
            {
                Rig  readOrWrite;
                Rig  writeOnly;



                (void) readOrWrite.session.ExecuteLine ("MODE WINDBG", CommandMode::AppleWin);
                (void) writeOnly.session.ExecuteLine   ("MODE WINDBG", CommandMode::AppleWin);

                (void) readOrWrite.RunOk ("ba r1 400");
                (void) writeOnly.RunOk   ("ba w1 400");
                Assert::IsTrue (readOrWrite.RunOk ("bl").text.at (0).find ("rw1") != std::string::npos);

                readOrWrite.session.GetWatchpoints().OnWatchedAccess (0x0400, 0x12, access, std::nullopt);
                writeOnly.session.GetWatchpoints().OnWatchedAccess   (0x0400, 0x12, access, std::nullopt);

                Assert::IsTrue (readOrWrite.session.HasPendingStop());
                Assert::IsTrue (writeOnly.session.HasPendingStop() == (access == BusAccess::Write));
            }
        }



        //  BPLOG sets a breakpoint's message, GO makes its hits run on, and
        //  CLEAR takes the message off and makes hits stop again.
        TEST_METHOD (BplogSetsAMessageAndWhetherAHitStops)
        {
            Rig  rig;



            rig.RunOk ("BP 0300");
            rig.RunOk (std::format ("BPLOG {} GO \"A={{A}} X={{X}}\"", rig.session.GetBreakpoints().GetAll().at (0).id));

            Assert::AreEqual (std::string ("A={A} X={X}"), rig.session.GetBreakpoints().GetAll().at (0).log);
            Assert::IsFalse  (rig.session.GetBreakpoints().GetAll().at (0).stops, L"GO runs on");

            rig.RunOk (std::format ("BPLOG {} \"stopping\"", rig.session.GetBreakpoints().GetAll().at (0).id));
            Assert::IsTrue   (rig.session.GetBreakpoints().GetAll().at (0).stops, L"without GO a hit stops");

            rig.RunOk (std::format ("BPLOG {} CLEAR", rig.session.GetBreakpoints().GetAll().at (0).id));
            Assert::IsTrue   (rig.session.GetBreakpoints().GetAll().at (0).log.empty());
        }


        //  BPGROUP puts breakpoints and watchpoints in a group, a name matching
        //  it without regard to case and written as first typed; ! takes them
        //  out, and the group is gone once nothing is in it. An unknown id is
        //  an error, and grouping is all or nothing.
        TEST_METHOD (BpgroupPutsBreakpointsInAGroupAndTakesThemOut)
        {
            Rig  rig;
            int  first  = 0;
            int  second = 0;
            int  memory = 0;



            rig.RunOk ("BP 0300");
            rig.RunOk ("BP 0310");
            rig.RunOk ("BPM 0400");

            first  = rig.session.GetBreakpoints().GetAll().at (0).id;
            second = rig.session.GetBreakpoints().GetAll().at (1).id;
            memory = rig.session.GetWatchpoints().GetAll().at (0).id;

            rig.RunOk (std::format ("BPGROUP Loop {},{}", first, memory));
            rig.RunOk (std::format ("BPGROUP LOOP #{}", second));

            Assert::AreEqual (std::string ("Loop"), rig.session.GetBreakpoints().GetAll().at (1).group, L"written as first typed");
            Assert::AreEqual (std::string ("Loop"), rig.session.GetWatchpoints().GetAll().at (0).group, L"a watchpoint too");
            Assert::IsTrue   (rig.RunOk ("BPGROUP").text.at (0).starts_with ("Group \"Loop\":"), L"listed");

            rig.RunFails (std::format ("BPGROUP Other {} 999", first), "no such breakpoint");
            Assert::AreEqual (std::string ("Loop"), rig.session.GetBreakpoints().GetAll().at (0).group, L"all or nothing");

            rig.RunOk (std::format ("BPGROUP ! {} {} {}", first, second, memory));

            Assert::IsTrue   (BreakpointGroupHandlers::GetGroups (rig.session).empty(), L"an empty group is gone");
            Assert::AreEqual (std::string ("No breakpoint groups."), rig.RunOk ("BPGROUP").text.at (0));
        }


        //  ENABLE, DISABLE, RENAME, UNGROUP and DELETE act on every breakpoint
        //  in a group; an unknown group, or a rename to another group's name,
        //  is an error.
        TEST_METHOD (BpgroupActsOnAWholeGroup)
        {
            Rig  rig;



            rig.RunOk ("BP 0300");
            rig.RunOk ("BP 0310");
            rig.RunOk ("BP 0320");
            rig.RunOk (std::format ("BPGROUP \"Two words\" {} {}", rig.session.GetBreakpoints().GetAll().at (0).id, rig.session.GetBreakpoints().GetAll().at (1).id));
            rig.RunOk (std::format ("BPGROUP Other {}", rig.session.GetBreakpoints().GetAll().at (2).id));

            rig.RunOk ("BPGROUP DISABLE \"two words\"");
            Assert::IsFalse (rig.session.GetBreakpoints().GetAll().at (0).enabled);
            Assert::IsFalse (rig.session.GetBreakpoints().GetAll().at (1).enabled);
            Assert::IsTrue  (rig.session.GetBreakpoints().GetAll().at (2).enabled, L"another group's is left alone");

            rig.RunOk ("BPGROUP ENABLE \"Two words\"");
            Assert::IsTrue  (rig.session.GetBreakpoints().GetAll().at (0).enabled);

            rig.RunFails ("BPGROUP RENAME \"Two words\" OTHER", "group exists");
            rig.RunOk    ("BPGROUP RENAME \"Two words\" Pair");
            Assert::AreEqual (std::string ("Pair"), rig.session.GetBreakpoints().GetAll().at (1).group);

            rig.RunOk ("BPGROUP UNGROUP Pair");
            Assert::IsTrue   (rig.session.GetBreakpoints().GetAll().at (0).group.empty(), L"ungrouped");
            Assert::AreEqual ((size_t) 3, rig.session.GetBreakpoints().GetAll().size(), L"and are set");

            rig.RunOk ("BPGROUP DELETE Other");
            Assert::AreEqual ((size_t) 2, rig.session.GetBreakpoints().GetAll().size(), L"the group's breakpoint deleted");

            rig.RunFails ("BPGROUP DELETE Nothing", "no such group");
            rig.RunFails ("BPGROUP FROB Pair", "invalid arguments");
        }


        //  After BPEDIT a breakpoint is in the same group, and BPSAVE's
        //  script has a line for it.
        TEST_METHOD (TheGroupIsTheSameAfterBpeditAndInTheScript)
        {
            Rig          rig;
            int          id     = 0;
            std::string  script;



            rig.RunOk ("BP 0300");
            id = rig.session.GetBreakpoints().GetAll().at (0).id;
            rig.RunOk (std::format ("BPGROUP Loop {}", id));
            rig.RunOk (std::format ("BPEDIT {} BP 0304", id));

            Assert::AreEqual (std::string ("Loop"), rig.session.GetBreakpoints().GetAll().at (0).group, L"after BPEDIT");

            script = BreakpointHandlers::MakeScript (rig.session);

            Assert::IsTrue (script.find ("BPGROUP Loop 0\n") != std::string::npos, TextEncoding::NarrowToWide (script).c_str());
        }


        //  A breakpoint's name, message and flags are the same after BPSAVE
        //  and BPLOAD. A temporary breakpoint is temporary after BPLOG.
        TEST_METHOD (BploadBringsBackTheNameTheMessageAndTheFlags)
        {
            Rig             rig;
            ConfigHandlers  config;
            int             id = 0;



            rig.session.AddHandler (&config);

            rig.RunOk ("BP 0300");
            id = rig.session.GetBreakpoints().GetAll().at (0).id;
            rig.RunOk (std::format ("BPCHANGE {} T", id));
            rig.RunOk (std::format ("BPLOG {} GO \"A={{A}}\"", id));
            rig.RunOk (std::format ("BPNAME {} \"loop\"", id));

            Assert::IsTrue (rig.session.GetBreakpoints().GetAll().at (0).temporary, L"BPLOG left it temporary");

            rig.RunOk ("BPSAVE bps.txt");
            rig.RunOk ("BPC *");
            rig.RunOk ("BPLOAD bps.txt");

            Assert::AreEqual ((size_t) 1, rig.session.GetBreakpoints().GetAll().size());
            Assert::AreEqual (std::string ("loop"),    rig.session.GetBreakpoints().GetAll().at (0).name);
            Assert::AreEqual (std::string ("A={A}"),   rig.session.GetBreakpoints().GetAll().at (0).log);
            Assert::IsFalse  (rig.session.GetBreakpoints().GetAll().at (0).stops);
            Assert::IsTrue   (rig.session.GetBreakpoints().GetAll().at (0).temporary);
        }


        //  BPLOAD runs a script BPSAVE wrote, which replaces the breakpoints.
        TEST_METHOD (BploadReplacesTheBreakpointsWithASavedScript)
        {
            Rig             rig;
            ConfigHandlers  config;



            rig.session.AddHandler (&config);

            rig.RunOk ("BP 0300");
            rig.RunOk ("BP 0310");
            rig.RunOk ("BPSAVE bps.txt");
            rig.RunOk ("BPC *");
            rig.RunOk ("BP 0400");
            rig.RunOk ("BPLOAD bps.txt");

            Assert::AreEqual ((size_t) 2, rig.session.GetBreakpoints().GetAll().size(), L"the saved breakpoints, and only those");
            Assert::AreEqual ((Word) 0x0300, rig.session.GetBreakpoints().GetAll().at (0).first);
            Assert::AreEqual ((Word) 0x0310, rig.session.GetBreakpoints().GetAll().at (1).first);

            rig.RunFails ("BPLOAD missing.txt", "file not found");
        }


        //  BPLOGS lists the last messages, before they are taken and after;
        //  a count of 0, past the limit or not a number is an error.
        TEST_METHOD (BplogsListsTheLastMessages)
        {
            auto  rig = std::make_unique<MachineHandlerRig<BreakpointHandlers>> ("Apple2e", TestMachine::Slots::Empty);



            //  LDA #$42 / JMP $0300
            for (Word at = 0; at < 5; at++)
            {
                (void) rig->session.GetTarget().TryPoke ((Word) (0x0300 + at), std::array<Byte, 5> { 0xA9, 0x42, 0x4C, 0x00, 0x03 }[at]);
            }

            rig->machine.GetCpu()->SetPC (0x0300);
            rig->session.SetBudget (200);
            rig->RunOk ("BP 0302");
            rig->RunOk (std::format ("BPLOG {} GO \"A={{A}}\"", rig->session.GetBreakpoints().GetAll().at (0).id));
            rig->RunOk ("G");

            Assert::AreEqual ((size_t) 3, rig->RunOk ("BPLOGS 3").text.size(), L"the last three, not yet taken");
            Assert::AreEqual (std::string ("Breakpoint #0: A=$42"), rig->RunOk ("BPLOGS 3").text.back());

            (void) rig->session.TakeHitLogs();

            Assert::AreEqual ((size_t) 3, rig->RunOk ("BPLOGS 3").text.size(), L"and once taken");

            for (const char * bad : { "BPLOGS 0", "BPLOGS 1001", "BPLOGS x", "BPLOGS 99999999999999999999" })
            {
                rig->RunFails (bad, "invalid arguments");
            }
        }


        //  A hit's message has each {expression} evaluated in hex, and one that
        //  can't be evaluated left as {?expression}.
        TEST_METHOD (ALogsExpressionsAreEvaluatedAtTheHit)
        {
            MockExpressionContext  context;



            context.registers["A"] = 0x42;
            context.memory[0x0300] = 0x07;
            context.symbols["COUNT"] = 0x0300;

            Assert::AreEqual (std::string ("Breakpoint #3: A=$42 count=$07 at $0300"),
                              BreakpointTable::FormatLog (3, "A={A} count={count.b} at {count}", context));
            Assert::AreEqual (std::string ("Breakpoint #3: {?nosuch}"), BreakpointTable::FormatLog (3, "{nosuch}", context));
        }


        //  BPEDIT changes a definition; the breakpoint's message and
        //  whether a hit stops are copied to the new one, on a breakpoint and on
        //  a memory breakpoint.
        TEST_METHOD (AnEditKeepsTheLogMessage)
        {
            Rig  rig;



            rig.RunOk ("BP 0300");
            rig.RunOk ("BPM 0400");
            rig.RunOk (std::format ("BPLOG {} GO \"pc={{PC}}\"", rig.session.GetBreakpoints().GetAll().at (0).id));
            rig.RunOk (std::format ("BPLOG {} \"a write\"",      rig.session.GetWatchpoints().GetAll().at (0).id));

            rig.RunOk (std::format ("BPEDIT {} BP 0310",  rig.session.GetBreakpoints().GetAll().at (0).id));
            rig.RunOk (std::format ("BPEDIT {} BPM 0410", rig.session.GetWatchpoints().GetAll().at (0).id));

            Assert::AreEqual ((int) 0x0310, (int) rig.session.GetBreakpoints().GetAll().at (0).first);
            Assert::AreEqual (std::string ("pc={PC}"), rig.session.GetBreakpoints().GetAll().at (0).log);
            Assert::IsFalse  (rig.session.GetBreakpoints().GetAll().at (0).stops);
            Assert::AreEqual (std::string ("a write"), rig.session.GetWatchpoints().GetAll().at (0).log);
        }


        //  BRKOP, BRK and BRKINT take an IF clause, and their definitions
        //  have it; BRK ON again sets the condition of the one BRK entry.
        TEST_METHOD (OpcodeBrkAndInterruptTakeIf)
        {
            Rig  rig;



            rig.RunOk ("BRKOP EA IF A == 1");
            rig.RunOk ("BRK ON IF X == 2");
            rig.RunOk ("BRKINT ON IF Y == 3");
            Assert::AreEqual (std::string ("BPC *\nBRKOP EA IF A == 1\nBRK ON IF X == 2\nBRKINT ON IF Y == 3\n"), BreakpointHandlers::MakeScript (rig.session));

            rig.RunOk ("BRK ON IF X == 4");
            Assert::AreEqual ((size_t) 3, rig.session.GetBreakpoints().GetAll().size());
            Assert::AreEqual (std::string ("X == 4"), rig.session.GetBreakpoints().GetAll()[1].condition.text);

            rig.RunFails ("BRK ON IF NOSUCHSYMBOL == 1", "invalid condition");
        }



        //  BRK ON with another condition on the BRK entry lists the entry with
        //  its new condition; only the same condition again has nothing to add.
        TEST_METHOD (BrkOnWithANewConditionListsTheEntry)
        {
            Rig          rig;
            std::string  changed;



            rig.RunOk ("BRK ON IF X == 2");

            changed = rig.RunOk ("BRK ON IF X == 4").text.at (0);

            Assert::IsTrue (changed.find ("X == 4") != std::string::npos, TextEncoding::NarrowToWide (changed).c_str());
            Assert::IsTrue (rig.RunOk ("BRK ON IF X == 4").text.at (0).starts_with ("Nothing to add"));
        }



        //  A second execution breakpoint over the same addresses with the same
        //  condition is an error with the first one's number; another
        //  condition or another range is a breakpoint of its own.
        TEST_METHOD (BP_TheSameBreakpointTwiceIsAnError)
        {
            Rig  rig;



            rig.RunOk    ("BP C283");
            rig.RunFails ("BP C283", "breakpoint already set");
            rig.RunOk    ("BP C283 IF A == 1");
            rig.RunOk    ("BP C283:C285");
            Assert::AreEqual ((size_t) 3, rig.session.GetBreakpoints().GetAll().size());
        }



        //  A BPV scanline break has no id, so it is listed after the table's
        //  entries, and alone when there are none.
        TEST_METHOD (BPL_ListsTheVideoBreak)
        {
            Rig                       rig;
            std::vector<std::string>  lines;



            rig.session.SetVideoBreak (0xA0, 0xA0);

            lines = List (rig);
            Assert::AreEqual (std::string ("Video break on scanlines $A0-$A0, removed after its first stop."), lines.at (0));

            rig.RunOk ("BP 300");
            lines = List (rig);
            Assert::AreEqual ((size_t) 2, lines.size());
            Assert::AreEqual (std::string ("Video break on scanlines $A0-$A0, removed after its first stop."), lines.at (1));

            rig.session.ClearVideoBreak();
            Assert::AreEqual ((size_t) 1, List (rig).size(), L"the line goes with the break");
        }



        //  A BPBEAM break is listed as the BPV break is.
        TEST_METHOD (BPL_ListsTheBeamBreak)
        {
            Rig                       rig;
            std::vector<std::string>  lines;



            rig.session.SetBeamBreak (0x54 * VideoTiming::kCyclesPerScanline + 0x30);
            lines = List (rig);

            Assert::AreEqual ((size_t) 1, lines.size());
            Assert::AreEqual (std::string ("Beam break at scanline $54, cycle $30, removed after its first stop."), lines.at (0));

            rig.session.ClearBeamBreak();

            Assert::AreEqual (std::string ("No breakpoints."), List (rig).at (0), L"the line goes with the break");
        }


        //  BPDISK fails with no Disk II controller; with one, the set line and
        //  BPL have the event, and BPSAVE's line sets it again.
        TEST_METHOD (BPDISK_SetsListsAndSaves)
        {
            Rig    bare;
            Rig    rig;
            Reply  set;



            bare.RunFails ("BPDISK READ 11 0", "no Disk II controller");

            rig.target.machineInfo.disks = { "", "" };
            set = rig.RunOk ("BPDISK D1 READ 11 0");

            Assert::AreEqual (std::string ("Set disk breakpoint #0 (sector read, track $11 sector $00, drive 1)"), set.text.at (0));
            Assert::IsTrue   (List (rig).at (0).find ("on disk sector read, track $11 sector $00, drive 1") != std::string::npos);
            Assert::AreEqual (std::string ("BPDISK D1 READ 11 0"), BreakpointHandlers::MakeDefinition (BreakpointHandlers::MakeInfo (rig.session.GetBreakpoints().GetAll().at (0))));

            set = rig.RunOk ("BPDISK RWTS 11 0 READ");
            Assert::IsTrue (set.text.at (0).ends_with (", unresolved: $03D9 has no JMP yet"), L"an RWTS breakpoint before DOS has filled its vector");
        }


        TEST_METHOD (BRK_Lengths_NmosTable)
        {
            // Stable undocumented opcodes take their table lengths, the
            // unstable ones not in the table take their column's operand
            // length, and only the twelve JAMs count as one byte.
            Assert::AreEqual (std::string ("02 12 1A 22 32 3A 42 52 5A 62 72 7A 92 B2 D2 DA F2 FA "),
                              ArmOpcodes ("Apple2e", 1));

            Assert::AreEqual (std::string ("03 04 07 0B 13 14 17 23 27 2B 33 34 37 43 44 47 4B 53 54 57 63 64 67 6B 73 74 77 "
                                           "80 82 83 87 89 8B 93 97 A3 A7 AB B3 B7 C2 C3 C7 CB D3 D4 D7 E2 E3 E7 EB F3 F4 F7 "),
                              ArmOpcodes ("Apple2e", 2));

            Assert::AreEqual (std::string ("0C 0F 1B 1C 1F 2F 3B 3C 3F 4F 5B 5C 5F 6F 7B 7C 7F "
                                           "8F 9B 9C 9E 9F AF BB BF CF DB DC DF EF FB FC FF "),
                              ArmOpcodes ("Apple2e", 3));
        }



        TEST_METHOD (BRK_Lengths_CmosTable)
        {
            // Every 65C02 opcode is defined; the undocumented ones are the NOP
            // fill, at their real one-, two- and three-byte lengths.
            Assert::AreEqual (std::string ("03 0B 13 1B 23 2B 33 3B 43 4B 53 5B 63 6B 73 7B "
                                           "83 8B 93 9B A3 AB B3 BB C3 CB D3 DB E3 EB F3 FB "),
                              ArmOpcodes ("Apple2eEnhanced", 1));

            Assert::AreEqual (std::string ("02 22 42 44 54 62 82 C2 D4 E2 F4 "), ArmOpcodes ("Apple2eEnhanced", 2));
            Assert::AreEqual (std::string ("5C DC FC "),                         ArmOpcodes ("Apple2eEnhanced", 3));
        }



        TEST_METHOD (BP_BPX_SetAndList)
        {
            Rig                       rig;
            std::vector<std::string>  list;



            Assert::AreEqual (std::string ("Breakpoint #0 set at $0300"),       rig.RunOk ("BP 300").text.at (0));
            Assert::AreEqual (std::string ("Breakpoint #1 set at $0300-$030F"), rig.RunOk ("bpx 300,10").text.at (0));
            Assert::AreEqual (std::string ("Breakpoint #2 set when PC<FA62"),   rig.RunOk ("BP < FA62").text.at (0));
            Assert::IsTrue   (rig.target.hookInstalled);

            list = List (rig);
            Assert::AreEqual ((size_t) 3, list.size());
            Assert::AreEqual (std::string ("#0 enabled  at $0300, hits 0"),       list[0]);
            Assert::AreEqual (std::string ("#1 enabled  at $0300-$030F, hits 0"), list[1]);
            Assert::AreEqual (std::string ("#2 enabled  when PC<FA62, hits 0"),   list[2]);
        }



        TEST_METHOD (BPR_Condition_StopsWhenTrue)
        {
            Rig  rig;



            Assert::AreEqual (std::string ("Breakpoint #0 set when A=41"), rig.RunOk ("BPR A = 41").text.at (0));
            Assert::AreEqual (std::string ("Breakpoint #1 set when S<10"), rig.RunOk ("bpr s < 10").text.at (0));

            Assert::IsFalse (rig.session.ShouldStopBefore (0x0300), L"A is not $41 yet");
            rig.target.registers.a = 0x41;
            Assert::IsTrue  (rig.session.ShouldStopBefore (0x0300));
        }



        TEST_METHOD (Watchpoints_ModesAliasesAndBPA)
        {
            Rig                       rig;
            std::vector<std::string>  both;



            Assert::AreEqual (std::string ("Breakpoint #0 set on read of $C019"),                        rig.RunOk ("BPMR C019").text.at (0));
            Assert::AreEqual (std::string ("Breakpoint #1 set on write of $0400, before the access"),    rig.RunOk ("BPMW 400 before").text.at (0));
            Assert::AreEqual (std::string ("Breakpoint #2 set on read or write of $C030"),               rig.RunOk ("BPIO C030").text.at (0));
            Assert::IsTrue   (rig.target.watchedPages[0xC0]);
            Assert::IsFalse  (rig.target.watchedPages[0x04], L"a before-mode watch puts no page in the mask");

            both = rig.RunOk ("BPA 300").text;
            Assert::AreEqual ((size_t) 2, both.size());
            Assert::AreEqual (std::string ("#3 enabled  at $0300, hits 0"),                  both[0]);
            Assert::AreEqual (std::string ("#4 enabled  on read or write of $0300, hits 0"), both[1]);
            Assert::IsTrue   (rig.target.watchedPages[0x03]);
        }



        TEST_METHOD (BRK_BRKOP_BRKINT_Forms)
        {
            static constexpr size_t  kNmosOneByte = 18;   // six implied NOPs and twelve JAMs

            TestCpu                   cpu;
            Rig                       rig;
            std::vector<std::string>  lines;



            cpu.InitForTest();
            rig.target.instructionSet = cpu.GetInstructionSet();

            Assert::AreEqual (std::string ("#0 enabled  on BRK, hits 0"), rig.RunOk ("BRK ON").text.at (0));
            lines = rig.RunOk ("BRK").text;
            Assert::AreEqual (std::string ("BRK opcode: on"),                                  lines.at (0));
            Assert::AreEqual (std::string ("Invalid opcodes: 1-byte off 2-byte off 3-byte off"), lines.at (1));
            Assert::IsTrue   (rig.session.ShouldStopBefore (0x0300), L"memory holds $00, a BRK");

            Assert::AreEqual (std::string ("BRK opcode: off"), rig.RunOk ("BRK 0 OFF").text.at (0));
            Assert::IsFalse  (rig.session.ShouldStopBefore (0x0300));

            lines = rig.RunOk ("BRK 1 ON").text;
            Assert::AreEqual (kNmosOneByte, lines.size(), L"one entry per undocumented one-byte opcode");
            Assert::AreEqual (std::string ("Invalid opcodes: 1-byte on 2-byte off 3-byte off"), rig.RunOk ("BRK").text.at (1));
            Assert::AreEqual (std::string ("Invalid opcodes: 1-byte off 2-byte off 3-byte off"), rig.RunOk ("BRK 1 OFF").text.at (1));
            Assert::IsTrue   (List (rig).at (0) == "No breakpoints.");

            // Ids keep counting past the cleared opcode entries, so only the
            // description is pinned here.
            Assert::IsTrue   (rig.RunOk ("BRKOP 6C").text.at (0).ends_with ("on opcode $6C, hits 0"));
            Assert::AreEqual ((size_t) 1, rig.RunOk ("BRKOP").text.size());
            rig.RunFails ("BRK sideways", "invalid arguments");

            Assert::IsTrue   (rig.RunOk ("BRKINT ON").text.at (0).ends_with ("set on interrupt"));
            Assert::AreEqual (std::string ("Break on interrupt: on"),         rig.RunOk ("BRKINT").text.at (0));
            Assert::AreEqual (std::string ("Break on interrupt: off"),        rig.RunOk ("BRKINT OFF").text.at (0));
            Assert::AreEqual ((size_t) 1, List (rig).size(), L"only the opcode entry remains");
            rig.RunFails ("BRKINT maybe", "invalid arguments");
        }



        //  A breakpoint set by a symbol has it: BPSAVE writes the symbol, and
        //  when the symbols are loaded again with the routine moved, the
        //  breakpoint moves with it, with a line in the reply. A breakpoint
        //  set by a number has no symbol.
        TEST_METHOD (BP_EditedToASymbol_FollowsTheSymbol)
        {
            Rig             rig;
            SymbolHandlers  symbols;



            rig.session.AddHandler (&symbols);
            rig.files.WriteAllText (L"C:\\Work\\prog.sym", "0900 PRINTIT\n");
            rig.RunOk ("SYMUSER LOAD prog.sym");

            rig.RunOk ("BP 300");
            rig.RunOk ("BPEDIT 0 BP PRINTIT");

            Assert::AreEqual (std::string ("PRINTIT"), rig.session.GetBreakpoints().GetAll().at (0).symbol, L"the edit takes the symbol");

            rig.files.WriteAllText (L"C:\\Work\\prog.sym", "0940 PRINTIT\n");
            rig.RunOk ("SYMUSER LOAD prog.sym");

            Assert::IsTrue  (rig.session.ShouldStopBefore (0x0940), L"it stops at the symbol's new address");
            Assert::IsFalse (rig.session.ShouldStopBefore (0x0900), L"and not at the old one");
        }



        TEST_METHOD (BP_BySymbol_FollowsTheSymbolWhenSymbolsReload)
        {
            Rig                       rig;
            SymbolHandlers            symbols;
            std::vector<std::string>  lines;
            std::string               all;



            rig.session.AddHandler (&symbols);
            rig.files.WriteAllText (L"C:\\Work\\prog.sym", "0900 PRINTIT\n");
            rig.RunOk ("SYMUSER LOAD prog.sym");

            rig.RunOk ("BP PRINTIT");
            rig.RunOk ("BP 300");
            rig.RunOk ("BPSAVE bp.txt");

            Assert::IsTrue (rig.files.PeekContent (L"C:\\Work\\bp.txt").find ("BP PRINTIT") != std::string::npos, L"the symbol is saved, not its address");
            Assert::IsTrue (rig.files.PeekContent (L"C:\\Work\\bp.txt").find ("BP 0300") != std::string::npos, L"a number is saved as one");

            rig.files.WriteAllText (L"C:\\Work\\prog.sym", "0940 PRINTIT\n");
            lines = rig.RunOk ("SYMUSER LOAD prog.sym").text;

            for (const std::string & line : lines)
            {
                all += line + "\n";
            }

            Assert::IsTrue  (all.find ("Breakpoint #0 moved from $0900 to $0940, the address of PRINTIT.") != std::string::npos, TextEncoding::NarrowToWide (all).c_str());
            Assert::IsTrue  (rig.session.ShouldStopBefore (0x0940), L"it stops at the symbol's new address");
            Assert::IsFalse (rig.session.ShouldStopBefore (0x0900), L"and not at the old one");
            Assert::IsTrue  (rig.session.ShouldStopBefore (0x0300), L"the one set by number is where it was");
        }


        //  A mnemonic sets every opcode of it on this CPU: JSR one, LDA the
        //  6502's eight. A byte sets its opcode, an opcode set twice is one
        //  entry, and a word that is no instruction adds nothing.
        TEST_METHOD (BRKOP_TakesMnemonics)
        {
            TestCpu                   cpu;
            Rig                       rig;
            std::vector<std::string>  lines;



            cpu.InitForTest();
            rig.target.instructionSet = cpu.GetInstructionSet();

            lines = rig.RunOk ("BRKOP JSR").text;
            Assert::AreEqual ((size_t) 1, lines.size());
            Assert::IsTrue   (lines.at (0).ends_with ("on opcode $20, hits 0"));

            lines = rig.RunOk ("BRKOP lda").text;
            Assert::AreEqual ((size_t) 8, lines.size(), L"immediate, zero page, zero page X, absolute, absolute X and Y, and both indirect");

            lines = rig.RunOk ("BRKOP 20 EA").text;
            Assert::AreEqual ((size_t) 2, lines.size());
            Assert::AreEqual ((size_t) 10, List (rig).size(), L"$20 was already set, so ten entries in all");

            rig.RunFails ("BRKOP FOO", "unknown mnemonic");
            Assert::AreEqual ((size_t) 10, List (rig).size());
        }


        //  BRKOP 00, or BRKOP BRK, is the BRK breakpoint, so it and BRK ON are
        //  one entry.
        TEST_METHOD (BRKOP_OnTheBrkOpcodeIsTheBrkBreakpoint)
        {
            TestCpu  cpu;
            Rig      rig;



            cpu.InitForTest();
            rig.target.instructionSet = cpu.GetInstructionSet();

            Assert::IsTrue   (rig.RunOk ("BRKOP 00").text.at (0).ends_with ("on BRK, hits 0"));
            Assert::IsTrue   (rig.RunOk ("BRKOP BRK").text.at (0).ends_with ("on BRK, hits 0"));
            rig.RunOk ("BRK ON");

            Assert::AreEqual ((size_t) 1, List (rig).size(), L"one entry that stops on BRK");
            Assert::AreEqual (std::string ("No opcode breakpoints."), rig.RunOk ("BRKOP").text.at (0));
        }


        //  BRKOP alone lists only the opcode entries, so with none it says
        //  that rather than that there are no breakpoints at all.
        TEST_METHOD (BRKOP_AloneWithNoOpcodeEntriesSaysSo)
        {
            Rig  rig;



            rig.RunOk ("BP 300");

            Assert::AreEqual (std::string ("No opcode breakpoints."), rig.RunOk ("BRKOP").text.at (0));
        }



        TEST_METHOD (BRK_All_CoversTheBrkOpcode)
        {
            Rig  rig;



            rig.RunOk ("BRK ALL ON");
            Assert::AreEqual (std::string ("BRK opcode: on"), rig.RunOk ("BRK").text.at (0));
            Assert::IsTrue   (rig.session.ShouldStopBefore (0x0300), L"memory holds $00, a BRK");

            rig.RunOk ("BRK ALL OFF");
            Assert::AreEqual (std::string ("BRK opcode: off"), rig.RunOk ("BRK").text.at (0));
            Assert::IsFalse  (rig.session.ShouldStopBefore (0x0300));
        }



        TEST_METHOD (BRK_ReportAndOff_CoverAnOpcodeEntryOnBrk)
        {
            Rig  rig;



            rig.RunOk ("BRKOP 00");
            Assert::AreEqual (std::string ("BRK opcode: on"),  rig.RunOk ("BRK").text.at (0));
            Assert::AreEqual (std::string ("BRK opcode: off"), rig.RunOk ("BRK 0 OFF").text.at (0));
            Assert::IsFalse  (rig.session.ShouldStopBefore (0x0300), L"the opcode entry on BRK is cleared too");
        }



        TEST_METHOD (BPSAVE_OneEntry_IsSingular)
        {
            Rig  rig;



            rig.RunOk ("BP 300");
            Assert::AreEqual (std::string ("Saved 1 breakpoint to C:\\Work\\bp.txt."), rig.RunOk ("BPSAVE bp.txt").text.at (0));
        }



        TEST_METHOD (Manage_ClearDisableEnable)
        {
            Rig  rig;



            rig.RunOk ("BP 300");
            rig.RunOk ("BPM 400");

            Assert::AreEqual (std::string ("Breakpoint #1 disabled."), rig.RunOk ("BPD 1").text.at (0));
            Assert::AreEqual (std::string ("#1 disabled on read or write of $0400, hits 0"), List (rig).at (1));
            Assert::IsFalse  (rig.target.watchedPages[0x04], L"a disabled watch leaves the mask");

            Assert::AreEqual (std::string ("Breakpoint #1 enabled."), rig.RunOk ("BPE 1").text.at (0));
            Assert::IsTrue   (rig.target.watchedPages[0x04]);

            Assert::AreEqual (std::string ("Removed breakpoint 0 (exec 0300)"), rig.RunOk ("BPC 0").text.at (0));
            rig.RunFails ("BPC 7", "no such breakpoint");
            rig.RunFails ("BPD 7", "no such breakpoint");

            Assert::AreEqual ((size_t) 1, rig.RunOk ("BPD *").text.size());
            Assert::IsFalse  (rig.target.hookInstalled, L"nothing enabled, no hook");

            Assert::AreEqual (std::string ("All breakpoints cleared."), rig.RunOk ("BPC *").text.at (0));
            Assert::AreEqual (std::string ("No breakpoints."),          List (rig).at (0));
            Assert::AreEqual (std::string ("Breakpoint #0 set at $0300"), rig.RunOk ("BP 300").text.at (0), L"numbering restarts once the table is empty");
        }



        TEST_METHOD (BPEDIT_ReplacesUnderSameId_ResetsHits)
        {
            Rig         rig;
            Breakpoint  breakpoint;
            Watchpoint  watchpoint;



            rig.RunOk ("BP 300");
            rig.RunOk ("BPM 400");
            rig.RunOk ("BPCHANGE 0 T");
            Assert::IsTrue   (rig.session.ShouldStopBefore (0x0300));
            Assert::IsTrue   (rig.session.GetBreakpoints().TryFind (0, breakpoint));
            Assert::AreEqual ((uint32_t) 1, breakpoint.hits);

            Assert::AreEqual (std::string ("Breakpoint #0 set on write of $0500, temporary"), rig.RunOk ("BPEDIT 0 BPMW 500").text.at (0));
            Assert::IsFalse  (rig.session.GetBreakpoints().TryFind (0, breakpoint));
            Assert::IsTrue   (rig.session.GetWatchpoints().TryFind (0, watchpoint));
            Assert::AreEqual ((uint32_t) 0, watchpoint.hits);
            Assert::IsTrue   (watchpoint.temporary, L"flags carry over to the new definition");
            Assert::IsTrue   (rig.target.watchedPages[0x05]);
            Assert::AreEqual (std::string ("#0 enabled  on write of $0500, temporary, hits 0"), List (rig).at (0));

            Assert::AreEqual (std::string ("Breakpoint #1 set at $0310"), rig.RunOk ("BPEDIT 1 BP 310").text.at (0));
            Assert::IsFalse  (rig.target.watchedPages[0x04]);
            Assert::IsTrue   (rig.session.GetBreakpoints().TryFind (1, breakpoint));

            Assert::AreEqual (std::string ("Breakpoint #1 set when A=1"),        rig.RunOk ("BPEDIT 1 BPR A 1").text.at (0));
            Assert::AreEqual (std::string ("Breakpoint #1 set on opcode $6C"),   rig.RunOk ("BPEDIT 1 BRKOP 6C").text.at (0));

            rig.RunFails ("BPEDIT 5 BP 300", "no such breakpoint");
            rig.RunFails ("BPEDIT 1 BPL",    "invalid arguments");
            rig.RunFails ("BPEDIT 1 FROB",   "invalid arguments");
            rig.RunFails ("BPEDIT 1",        "invalid arguments");
            Assert::AreEqual ((size_t) 2, List (rig).size());
        }


        //  BRK and BRKINT set one entry each only when turned on, so only that
        //  form can replace an entry.
        TEST_METHOD (BPEDIT_TakesBrkOnAndBrkintOn)
        {
            Rig  rig;



            rig.RunOk ("BP 300");
            Assert::AreEqual (std::string ("Breakpoint #0 set on BRK"),       rig.RunOk ("BPEDIT 0 BRK ON").text.at (0));
            Assert::AreEqual (std::string ("Breakpoint #0 set on BRK"),       rig.RunOk ("BPEDIT 0 BRK 0 ON").text.at (0));
            Assert::AreEqual (std::string ("Breakpoint #0 set on interrupt"), rig.RunOk ("BPEDIT 0 BRKINT ON").text.at (0));

            rig.RunFails ("BPEDIT 0 BRK ALL ON", "invalid arguments");
            rig.RunFails ("BPEDIT 0 BRK 1 ON",   "invalid arguments");
            rig.RunFails ("BPEDIT 0 BRK OFF",    "invalid arguments");
            rig.RunFails ("BPEDIT 0 BRKINT OFF", "invalid arguments");
            rig.RunFails ("BPEDIT 0 BRKINT",     "invalid arguments");
            Assert::AreEqual ((size_t) 1, List (rig).size());
        }



        TEST_METHOD (BPCHANGE_Flags)
        {
            Rig  rig;



            rig.RunOk ("BP 300");

            Assert::AreEqual (std::string ("Breakpoint #0 set at $0300"),                        rig.RunOk ("BPCHANGE 0 e").text.at (0));
            Assert::AreEqual (std::string ("#0 disabled at $0300, hits 0"),                      List (rig).at (0));
            Assert::AreEqual (std::string ("#0 enabled  at $0300, temporary, hits 0"),           (rig.RunOk ("BPCHANGE 0 ET"), List (rig).at (0)));
            Assert::AreEqual (std::string ("#0 enabled  at $0300, temporary, counts only, hits 0"), (rig.RunOk ("BPCHANGE 0 s"), List (rig).at (0)));
            Assert::AreEqual (std::string ("#0 enabled  at $0300, hits 0"),                      (rig.RunOk ("BPCHANGE 0 tS"), List (rig).at (0)));

            rig.RunFails ("BPCHANGE 0 Q", "invalid arguments");
            rig.RunFails ("BPCHANGE 4 E", "no such breakpoint");
            rig.RunFails ("BPCHANGE 0",   "invalid arguments");
        }



        TEST_METHOD (BPSAVE_WritesScript_ReplayRestoresTheTable)
        {
            static constexpr const char * kExpected =
                "BPC *\n"
                "BP 0300\n"
                "BPM 0400:040F BEFORE\n"
                "BPR A =41\n"
                "BRKOP 6C\n"
                "BPD 1\n"
                "BPCHANGE 2 Ts\n";

            Rig                       rig;
            std::vector<std::string>  before;
            std::string               script;
            size_t                    replayed = 0;



            rig.RunOk ("BP 300");
            rig.RunOk ("BPM 400:40F BEFORE");
            rig.RunOk ("BPR A = 41");
            rig.RunOk ("BRKOP 6C");
            rig.RunOk ("BPD 1");
            rig.RunOk ("BPCHANGE 2 Ts");
            before = List (rig);

            Assert::AreEqual (std::string ("Saved 4 breakpoints to C:\\Work\\bp.txt."), rig.RunOk ("BPSAVE bp.txt").text.at (0));
            Assert::AreEqual (std::string (kExpected), rig.files.PeekContent (L"C:\\Work\\bp.txt"));

            rig.RunOk ("BPC *");
            rig.RunOk ("BP 1234");
            script = rig.files.PeekContent (L"C:\\Work\\bp.txt");

            for (size_t start = 0, end = script.find ('\n'); end != std::string::npos; start = end + 1, end = script.find ('\n', start))
            {
                rig.RunOk (script.substr (start, end - start));
                ++replayed;
            }

            Assert::AreEqual ((size_t) 7, replayed);
            Assert::IsTrue   (before == List (rig), L"the replayed table lists as the saved one did");

            rig.RunFails ("BPSAVE", "invalid arguments");
            rig.session.GetHostFiles().SetFileSystem (nullptr);
            rig.RunFails ("BPSAVE x.txt", "no file access");
        }

        //  Each disk breakpoint saves as one BPDISK line, marks and the
        //  user's IF included, and an RWTS breakpoint's request stays out of
        //  its condition both ways.
        TEST_METHOD (BPSAVE_DiskBreakpoints_ReplayRestoresTheTable)
        {
            Rig                       rig;
            std::vector<Breakpoint>   before;
            std::string               script;



            rig.target.machineInfo.disks = { "", "" };
            rig.RunOk ("BPDISK D2 READ 3 4 ADDR D5 AA 96 DATA D5 AA AD PASSED");
            rig.RunOk ("BPDISK RWTS 11 READ IF A == 21");
            rig.RunOk ("BPDISK HEAD T 1:3 BUMP");
            before = rig.session.GetBreakpoints().GetAll();

            rig.RunOk ("BPSAVE bp.txt");
            script = rig.files.PeekContent (L"C:\\Work\\bp.txt");
            Assert::IsTrue (script.find ("BPDISK RWTS 11 READ IF A == 21\n") != std::string::npos, TextEncoding::NarrowToWide (script).c_str());

            rig.RunOk ("BPC *");

            for (size_t start = 0, end = script.find ('\n'); end != std::string::npos; start = end + 1, end = script.find ('\n', start))
            {
                rig.RunOk (script.substr (start, end - start));
            }

            Assert::AreEqual (before.size(), rig.session.GetBreakpoints().GetAll().size());

            for (size_t at = 0; at < before.size(); at++)
            {
                const Breakpoint  & replayed = rig.session.GetBreakpoints().GetAll().at (at);



                Assert::IsTrue   (before[at].disk == replayed.disk, std::format (L"entry {}", at).c_str());
                Assert::AreEqual (before[at].condition.text, replayed.condition.text);
            }
        }
    };
}
