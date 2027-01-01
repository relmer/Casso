#include "Pch.h"

#include "Debugger/Handlers/BreakpointHandlers.h"
#include "Debugger/Handlers/DataDirectiveHandlers.h"
#include "Debugger/Handlers/MemoryHandlers.h"
#include "Debugger/Handlers/MonitorHandlers.h"
#include "Debugger/ReplyJson.h"
#include "HandlerTestRig.h"
#include "TestHelpers.h"
#include "Core/TextEncoding.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  BankAddressCommandTests
//
//  The bank-qualified address in each command mode: `:` in the Casso and
//  WinDbg modes, `/` in the Monitor and GSSquared modes. A breakpoint set
//  with one stores the bank and prints it; a bank the machine lacks, or an
//  address outside the bank's range, is an illegal address.
//
////////////////////////////////////////////////////////////////////////////////

namespace DebuggerTests
{
    TEST_CLASS (BankAddressCommandTests)
    {
    public:

        using BreakRig  = HandlerRig<BreakpointHandlers>;
        using MemoryRig = HandlerRig<MemoryHandlers>;


        struct ListRig : HandlerRig<DataDirectiveHandlers>
        {
            TestCpu  cpu;

            ListRig()
            {
                cpu.InitForTest();
                target.instructionSet = cpu.GetInstructionSet();
            }
        };


        //  The spaces a 128K Apple /// lists.
        static void ListApple3Spaces (MockDebugTarget & target)
        {
            target.spaces = { { "BANK0",  0x2000, 0x9FFF }, { "BANK1",  0x2000, 0x9FFF }, { "BANK2", 0x2000, 0x9FFF },
                              { "SYSTEM", 0x0000, 0x1FFF }, { "SYSTEM", 0xA000, 0xFFFF }, { "ROM",   0xF000, 0xFFFF } };
        }

        static Reply Run (BreakRig & rig, const std::string & line, CommandMode mode)
        {
            Reply  reply = rig.session.ExecuteLine (line, mode);



            rig.session.FormatReply (reply, mode);
            return reply;
        }

        //  The listing's lines, with the target back in the current view.
        static std::vector<std::string> ListLines (ListRig & rig, const std::string & line, CommandMode mode)
        {
            std::wstring  where = TextEncoding::NarrowToWide (line);
            Reply         reply = rig.session.ExecuteLine (line, mode);



            Assert::AreEqual ((int) CommandStatus::Ok, (int) reply.status, where.c_str());
            Assert::IsTrue   (rig.target.spaceSelections.empty() || rig.target.spaceSelections.back().empty(), where.c_str());

            rig.session.FormatReply (reply, mode);
            return reply.text;
        }

        static void AssertStartsWith (const std::string & text, const std::string & start)
        {
            Assert::AreEqual (start, text.substr (0, start.size()));
        }

        static void AssertOneBreakpointAt (BreakRig & rig, const DebugAddress & expected, const std::string & line)
        {
            std::wstring  where = TextEncoding::NarrowToWide (line);



            Assert::AreEqual ((size_t) 1, rig.session.GetBreakpoints().GetAll().size(), where.c_str());
            Assert::IsTrue   (DebugAddress::MakeInSpace (rig.session.GetBreakpoints().GetAll().at (0).space, rig.session.GetBreakpoints().GetAll().at (0).first) == expected, where.c_str());
        }

        static std::string JoinText (const Reply & reply)
        {
            std::string  text;



            for (const std::string & line : reply.text)
            {
                text += line + "\n";
            }

            return text;
        }



        TEST_METHOD (Casso_SetsAndListsABankBreakpoint)
        {
            BreakRig  rig;



            ListApple3Spaces (rig.target);

            Assert::AreEqual ((int) CommandStatus::Ok, (int) Run (rig, "BP bank2:3000", CommandMode::AppleWin).status);
            AssertOneBreakpointAt (rig, DebugAddress::MakeBank (2, 0x3000), "BP bank2:3000");
            Assert::IsTrue (JoinText (Run (rig, "BPL", CommandMode::AppleWin)).find ("BANK2:$3000") != std::string::npos, L"the list prints the bank");
        }


        TEST_METHOD (WinDbg_SetsABankBreakpoint)
        {
            BreakRig  rig;



            ListApple3Spaces (rig.target);

            Assert::AreEqual ((int) CommandStatus::Ok, (int) Run (rig, "bp SYSTEM:A000", CommandMode::WinDbg).status);
            AssertOneBreakpointAt (rig, DebugAddress::MakeSystem (0xA000), "bp SYSTEM:A000");
            Assert::IsTrue (JoinText (Run (rig, "bl", CommandMode::WinDbg)).find ("SYSTEM:a000") != std::string::npos, TextEncoding::NarrowToWide (JoinText (Run (rig, "bl", CommandMode::WinDbg))).c_str());
        }


        TEST_METHOD (GSSquared_SetsABankBreakpointWithASlash)
        {
            BreakRig  rig;



            ListApple3Spaces (rig.target);

            Assert::AreEqual ((int) CommandStatus::Ok, (int) Run (rig, "bp BANK1/4000", CommandMode::GSSquared).status);
            AssertOneBreakpointAt (rig, DebugAddress::MakeBank (1, 0x4000), "bp BANK1/4000");
            Assert::IsTrue (JoinText (Run (rig, "bp", CommandMode::GSSquared)).find ("BANK1/4000") != std::string::npos && JoinText (Run (rig, "bp", CommandMode::GSSquared)).find ("/00/") == std::string::npos, TextEncoding::NarrowToWide (JoinText (Run (rig, "bp", CommandMode::GSSquared))).c_str());
        }


        TEST_METHOD (Monitor_ReadsABankWithASlash)
        {
            MemoryRig        rig;
            MonitorHandlers  monitor;
            Reply            reply;



            rig.session.AddHandler (&monitor);
            ListApple3Spaces (rig.target);

            reply = rig.session.ExecuteLine ("BANK2/3000", CommandMode::Monitor);
            Assert::AreEqual ((int) CommandStatus::Ok, (int) reply.status);
            Assert::IsFalse  (rig.target.spaceSelections.empty(), L"the bank was selected");
            Assert::AreEqual (std::string ("BANK2"), rig.target.spaceSelections.at (0));
            Assert::IsTrue   (rig.target.spaceSelections.back().empty(), L"and the current view after");
        }


        TEST_METHOD (Monitor_ListsTheResolvedAccessWithASlash)
        {
            TestCpu                      cpu;
            HandlerRig<MonitorHandlers>  rig;
            Reply                        reply;



            cpu.InitForTest();
            rig.target.instructionSet = cpu.GetInstructionSet();

            reply = rig.session.ExecuteLine ("300L", CommandMode::Monitor);
            Assert::AreEqual ((int) CommandStatus::Ok, (int) reply.status);
            Assert::IsFalse  (rig.target.disassemblySeparators.empty(), L"GetDisassemblyMachine was not called");
            Assert::AreEqual (DebugAddress::kSlash, rig.target.disassemblySeparators.back());
        }


        TEST_METHOD (Separator_IsTheModes)
        {
            static constexpr std::pair<const char *, char>  kModes[] =
            {
                { "MODE CASSO",     DebugAddress::kColon },
                { "MODE WINDBG",    DebugAddress::kColon },
                { "MODE MONITOR",   DebugAddress::kSlash },
                { "MODE GSSQUARED", DebugAddress::kSlash },
            };



            for (const auto & [line, separator] : kModes)
            {
                BreakRig      rig;
                std::wstring  where = TextEncoding::NarrowToWide (line);



                rig.RunOk (line);
                Assert::AreEqual (separator, rig.session.GetSeparator(), where.c_str());
            }
        }

        TEST_METHOD (SavedScript_KeepsTheBank)
        {
            BreakRig  rig;
            BreakRig  loaded;



            ListApple3Spaces (rig.target);
            ListApple3Spaces (loaded.target);
            Run (rig, "BP BANK2:3000", CommandMode::AppleWin);
            Run (rig, "BPMW ROM:F000", CommandMode::AppleWin);

            Assert::AreEqual (std::string ("BPC *\nBP BANK2:3000\nBPMW ROM:$F000\n"), BreakpointHandlers::MakeScript (rig.session));

            Run (loaded, "BP BANK2:3000",  CommandMode::AppleWin);
            Run (loaded, "BPMW ROM:$F000", CommandMode::AppleWin);

            Assert::AreEqual (BreakpointHandlers::MakeScript (rig.session), BreakpointHandlers::MakeScript (loaded.session), L"the lines read back");
        }


        TEST_METHOD (IllegalAddress_AbsentBankOutOfRangeOrOtherMachinesSpace)
        {
            BreakRig  rig;



            ListApple3Spaces (rig.target);

            for (const char * line : { "BP BANK5:3000", "BP BANK2:A000", "BP ROM:E000", "BP AUX:3000" })
            {
                Reply         reply = Run (rig, line, CommandMode::AppleWin);
                std::wstring  where = TextEncoding::NarrowToWide (line);



                Assert::AreEqual ((int) CommandStatus::Error, (int) reply.status, where.c_str());
                Assert::AreEqual (std::string ("illegal address"), reply.error.label, where.c_str());
            }

            Assert::IsTrue (rig.session.GetBreakpoints().GetAll().empty(), L"none was set");
        }


        static void AddPrint (BreakRig & rig, const DebugAddress & at)
        {
            SymbolTable  & symbols = rig.session.GetSymbols();



            symbols.Add        (SymbolTableId::User, "PRINT", at);
            symbols.SetEnabled (SymbolTableId::User, true);
        }



        TEST_METHOD (Symbol_InABank_SetsTheBreakpointInThatBank)
        {
            static constexpr std::tuple<const char *, CommandMode, Word>  kLines[] =
            {
                { "BP PRINT",             CommandMode::AppleWin,  0x3000 },
                { "BP PRINT+3",           CommandMode::AppleWin,  0x3003 },
                { "BP PRINT IF A=1",      CommandMode::AppleWin,  0x3000 },
                { "bp PRINT",             CommandMode::WinDbg,    0x3000 },
            };



            for (const auto & [line, mode, address] : kLines)
            {
                BreakRig  rig;
                Reply     reply;



                ListApple3Spaces (rig.target);
                AddPrint         (rig, DebugAddress::MakeBank (2, 0x3000));

                reply = Run (rig, line, mode);
                Assert::AreEqual ((int) CommandStatus::Ok, (int) reply.status, TextEncoding::NarrowToWide (line + (": " + reply.error.detail)).c_str());
                AssertOneBreakpointAt (rig, DebugAddress::MakeBank (2, address), line);
            }
        }


        TEST_METHOD (Address_NotTypedAsABanksSymbol_IsInTheCurrentView)
        {
            for (const char * line : { "BP 3000", "BP 3000 IF *PRINT=1", "BP 3008" })
            {
                BreakRig  rig;



                ListApple3Spaces (rig.target);
                AddPrint         (rig, DebugAddress::MakeBank (2, 0x3000));

                Assert::AreEqual ((int) CommandStatus::Ok, (int) Run (rig, line, CommandMode::AppleWin).status, TextEncoding::NarrowToWide (line).c_str());
                Assert::IsTrue   (rig.session.GetBreakpoints().GetAll().at (0).space.IsCurrentView(), TextEncoding::NarrowToWide (line).c_str());
            }
        }


        TEST_METHOD (Symbol_MovedToAnotherBank_TakesItsBreakpointAlong)
        {
            BreakRig                  rig;
            std::vector<std::string>  lines;



            ListApple3Spaces (rig.target);
            AddPrint         (rig, DebugAddress::MakeBank (2, 0x3000));
            Run              (rig, "BP PRINT", CommandMode::AppleWin);
            AddPrint         (rig, DebugAddress::MakeBank (1, 0x3000));

            BreakpointHandlers::FollowSymbols (rig.session, lines);

            AssertOneBreakpointAt (rig, DebugAddress::MakeBank (1, 0x3000), "BP PRINT");
            Assert::AreEqual ((size_t) 1, lines.size());
            Assert::AreEqual (std::string ("Breakpoint #0 moved from BANK2:$3000 to BANK1:$3000, the address of PRINT."), lines[0]);
        }


        TEST_METHOD (Disassemble_ListsABankInEachMode)
        {
            struct Mode
            {
                CommandMode  mode;
                const char * line;
                size_t       first;      // the first instruction's line
                const char * start;
            };

            static const Mode  s_kModes[] =
            {
                { CommandMode::AppleWin,  "U bank2:3000",  0, "BANK2:3000: " },
                { CommandMode::WinDbg,    "u BANK2:3000",  0, "BANK2:3000 "  },
                { CommandMode::Monitor,   "BANK2/3000L",   0, "BANK2/3000- " },
                { CommandMode::GSSquared, "l BANK2/3000",  1, "BANK2/3000: " },
                { CommandMode::GSSquared, "BANK2/3000l",   1, "BANK2/3000: " },
            };



            for (const Mode & each : s_kModes)
            {
                ListRig                   rig;
                MonitorHandlers           monitor;
                std::vector<std::string>  lines;



                rig.session.AddHandler (&monitor);
                ListApple3Spaces (rig.target);

                lines = ListLines (rig, each.line, each.mode);
                Assert::IsTrue   (lines.size() > each.first, TextEncoding::NarrowToWide (each.line).c_str());
                AssertStartsWith (lines[each.first], each.start);
                Assert::AreEqual (std::string ("BANK2"), rig.target.spaceSelections.at (0));
            }
        }


        TEST_METHOD (Disassemble_WithNoAddressContinuesInTheBank)
        {
            struct Mode
            {
                CommandMode  mode;
                const char * first;
                const char * next;
                char         separator;
            };

            static const Mode  s_kModes[] =
            {
                { CommandMode::AppleWin, "U BANK2:3000", "U", ':' },
                { CommandMode::Monitor,  "BANK2/3000L",  "L", '/' },
            };



            for (const Mode & each : s_kModes)
            {
                ListRig                   rig;
                MonitorHandlers           monitor;
                std::vector<std::string>  lines;
                std::string               bank    = std::string ("BANK2") + each.separator;



                rig.session.AddHandler (&monitor);
                ListApple3Spaces (rig.target);

                (void) ListLines (rig, each.first, each.mode);
                rig.target.spaceSelections.clear();

                lines = ListLines (rig, each.next, each.mode);
                AssertStartsWith    (lines.at (0), bank);
                Assert::AreNotEqual (bank + "3000", lines.at (0).substr (0, bank.size() + 4));
                Assert::AreEqual    (std::string ("BANK2"), rig.target.spaceSelections.at (0));
            }
        }


        TEST_METHOD (Disassemble_StopsAtTheEndOfTheBank)
        {
            ListRig                   rig;
            MonitorHandlers           monitor;
            std::vector<std::string>  lines;



            rig.session.AddHandler (&monitor);
            ListApple3Spaces (rig.target);
            std::ranges::fill (rig.target.memory, (Byte) 0xEA);

            lines = ListLines (rig, "U BANK2:9FFE", CommandMode::AppleWin);
            Assert::AreEqual ((size_t) 2, lines.size());
            AssertStartsWith (lines[1], "BANK2:9FFF: ");

            lines = ListLines (rig, "U", CommandMode::AppleWin);
            AssertStartsWith (lines.at (0), "A000: ");

            lines = ListLines (rig, "BANK2/9FFEL", CommandMode::Monitor);
            Assert::AreEqual ((size_t) 2, lines.size());

            lines = ListLines (rig, "L", CommandMode::Monitor);
            AssertStartsWith (lines.at (0), "A000- ");
        }


        TEST_METHOD (Disassemble_APlainAddressListsTheCurrentView)
        {
            ListRig  rig;



            ListApple3Spaces (rig.target);

            (void) ListLines (rig, "U BANK2:3000", CommandMode::AppleWin);
            AssertStartsWith (ListLines (rig, "U 3000", CommandMode::AppleWin).at (0), "3000: ");
            AssertStartsWith (ListLines (rig, "U", CommandMode::AppleWin).at (0).substr (4), ": ");
        }


        TEST_METHOD (Disassemble_AnAddressOutsideTheBankIsAnIllegalAddress)
        {
            ListRig  rig;



            ListApple3Spaces (rig.target);
            Assert::AreEqual (std::string ("illegal address"), rig.session.ExecuteLine ("U BANK2:A000", CommandMode::AppleWin).error.label);
            Assert::AreEqual (std::string ("illegal address"), rig.session.ExecuteLine ("U BANK9:3000", CommandMode::AppleWin).error.label);
        }


        TEST_METHOD (Disassemble_JsonHasTheBank)
        {
            ListRig  rig;
            Reply    reply;



            ListApple3Spaces (rig.target);

            reply = rig.session.ExecuteLine ("U BANK2:3000", CommandMode::AppleWin);
            Assert::IsTrue (ReplyJson::WriteReply (reply, std::nullopt).find ("\"space\":\"BANK2\"") != std::string::npos);

            reply = rig.session.ExecuteLine ("U 3000", CommandMode::AppleWin);
            Assert::IsTrue (ReplyJson::WriteReply (reply, std::nullopt).find ("\"space\"") == std::string::npos, L"the current view has none");
        }


        static Reply RunFormatted (MemoryRig & rig, const std::string & line, CommandMode mode)
        {
            Reply  reply = rig.session.ExecuteLine (line, mode);



            rig.session.FormatReply (reply, mode);
            return reply;
        }


        TEST_METHOD (Dump_ListsABankInEachMode)
        {
            struct Mode
            {
                CommandMode  mode;
                const char * line;
                const char * start;
            };

            static const Mode  s_kModes[] =
            {
                { CommandMode::AppleWin,  "D bank2:3000",          "BANK2:3000: "  },
                { CommandMode::WinDbg,    "db BANK2:3000",         "BANK2:3000  "  },
                { CommandMode::WinDbg,    "dw BANK2:3000",         "BANK2:3000  "  },
                { CommandMode::WinDbg,    "da BANK2:3000",         "BANK2:3000  "  },
                { CommandMode::Monitor,   "BANK2/3000",            "BANK2/3000- "  },
                { CommandMode::GSSquared, "BANK2/3000",            "BANK2/3000: "  },
                { CommandMode::GSSquared, "BANK2/3000.301F",       "BANK2/3000: "  },
                { CommandMode::AppleWin,  "D 3000",                "3000: "        },
                { CommandMode::GSSquared, "3000",                  "00/3000: "     },
            };



            for (const Mode & each : s_kModes)
            {
                MemoryRig        rig;
                MonitorHandlers  monitor;
                Reply            reply;



                rig.session.AddHandler (&monitor);
                ListApple3Spaces (rig.target);

                reply = RunFormatted (rig, each.line, each.mode);
                Assert::IsFalse  (reply.text.empty(), TextEncoding::NarrowToWide (each.line).c_str());
                AssertStartsWith (reply.text[0], each.start);
            }
        }


        TEST_METHOD (Dump_WithNoAddressContinuesInTheBank_UntilItsEnd)
        {
            MemoryRig  rig;
            Reply      reply;



            ListApple3Spaces (rig.target);

            (void) rig.session.ExecuteLine ("D BANK2:3000", CommandMode::AppleWin);
            rig.target.spaceSelections.clear();

            reply = RunFormatted (rig, "D", CommandMode::AppleWin);
            AssertStartsWith (reply.text.at (0), "BANK2:3040: ");
            Assert::AreEqual (std::string ("BANK2"), rig.target.spaceSelections.at (0));
            Assert::IsTrue   (rig.target.spaceSelections.back().empty(), L"the target is back in the current view");

            reply = RunFormatted (rig, "D BANK2:9FF0", CommandMode::AppleWin);
            Assert::AreEqual ((size_t) 2, reply.text.size());
            AssertStartsWith (reply.text[1], "BANK2:9FF8: ");

            reply = RunFormatted (rig, "D", CommandMode::AppleWin);
            AssertStartsWith (reply.text.at (0), "A000: ");
        }


        TEST_METHOD (Dump_JsonHasTheBank)
        {
            MemoryRig  rig;
            Reply      reply;



            ListApple3Spaces (rig.target);

            reply = rig.session.ExecuteLine ("D BANK2:3000", CommandMode::AppleWin);
            Assert::IsTrue (ReplyJson::WriteReply (reply, std::nullopt).find ("\"space\":\"BANK2\"") != std::string::npos);

            reply = rig.session.ExecuteLine ("D 3000", CommandMode::AppleWin);
            Assert::IsTrue (ReplyJson::WriteReply (reply, std::nullopt).find ("\"space\"") == std::string::npos, L"the current view has none");
        }


        TEST_METHOD (Enter_PrintsTheBankItWrote)
        {
            MemoryRig  rig;
            Reply      reply;



            ListApple3Spaces (rig.target);

            reply = RunFormatted (rig, "MEB BANK2:3000 12 34", CommandMode::AppleWin);
            AssertStartsWith (reply.text.at (0), "BANK2:3000: 12 34");
        }


        TEST_METHOD (AppleII_ABankIsAnIllegalAddress)
        {
            BreakRig  rig;
            Reply     reply;



            reply = Run (rig, "BP BANK2:3000", CommandMode::AppleWin);
            Assert::AreEqual (std::string ("illegal address"), reply.error.label);
        }
    };
}
