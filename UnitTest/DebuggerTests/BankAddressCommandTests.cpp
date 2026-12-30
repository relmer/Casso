#include "Pch.h"

#include "Debugger/Handlers/BreakpointHandlers.h"
#include "Debugger/Handlers/MemoryHandlers.h"
#include "Debugger/Handlers/MonitorHandlers.h"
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


        TEST_METHOD (AppleII_ABankIsAnIllegalAddress)
        {
            BreakRig  rig;
            Reply     reply;



            reply = Run (rig, "BP BANK2:3000", CommandMode::AppleWin);
            Assert::AreEqual (std::string ("illegal address"), reply.error.label);
        }
    };
}
