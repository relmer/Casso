#include "Pch.h"

#include "Debugger/AppleWinFormatter.h"
#include "Debugger/Handlers/BreakpointHandlers.h"
#include "Debugger/Handlers/ConfigHandlers.h"
#include "Debugger/Handlers/ExecutionHandlers.h"
#include "Debugger/Project/DebugProject.h"
#include "HandlerTestRig.h"
#include "Ui/Debugger/BreakpointImport.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  UnstableOpcodeBreakTests
//
//  BRKUNSTABLE on real machines: the opcodes it stops before and what the
//  stop reports, the opcodes it passes over, the setting in each command
//  mode, the 65C02 it isn't available on, and the saved debug project.
//
////////////////////////////////////////////////////////////////////////////////

namespace DebuggerTests
{
    TEST_CLASS (UnstableOpcodeBreakTests)
    {
    public:

        class Rig : public MachineHandlerRig<BreakpointHandlers>
        {
        public:
            static constexpr uint64_t  kBudget = 2000;

            ExecutionHandlers  execution;

            explicit Rig (const std::string & id = "Apple2e") : MachineHandlerRig (id)
            {
                session.AddHandler (&execution);
                session.SetBudget  (kBudget);
            }
        };

        struct Unstable
        {
            Byte         opcode;
            const char * mnemonic;
        };

        static constexpr Word      kProgram    = 0x0300;
        static constexpr Word      kSecond     = 0x0302;
        static constexpr Unstable  kUnstable[] =
        {
            { 0x8B, "ANE" }, { 0xAB, "LXA" }, { 0x93, "SHA" }, { 0x9F, "SHA" }, { 0x9E, "SHX" }, { 0x9C, "SHY" }, { 0x9B, "TAS" },
        };



        //  $0300: LDX #$00 / the opcode with the operand $30 $04 / a spin.
        static void LoadOpcode (Rig & rig, Byte opcode)
        {
            rig.Load (kProgram, { 0xA2, 0x00, opcode, 0x30, 0x04, 0x4C, 0x05, 0x03 }, kProgram);
        }



        //  Each stops before it runs, and the stop has the mnemonic and the
        //  address. Going on runs it, with no second stop.
        TEST_METHOD (EachUnstableOpcodeStopsWithItsMnemonicAndAddress)
        {
            for (const Unstable & each : kUnstable)
            {
                Rig           rig;
                std::wstring  what = std::format (L"${:02X}", each.opcode);

                LoadOpcode (rig, each.opcode);
                rig.RunOk ("BRKUNSTABLE ON");
                rig.RunOk ("G");

                Assert::IsTrue   (rig.LastStop().reason == StopReason::UnstableOpcode, what.c_str());
                Assert::AreEqual (kSecond, rig.LastStop().pc, what.c_str());
                Assert::AreEqual (std::string (each.mnemonic), rig.LastStop().mnemonic, what.c_str());
                Assert::IsFalse  (rig.LastStop().breakpointId.has_value(), what.c_str());
                Assert::AreEqual (std::format ("Unstable opcode: {} at $0302", each.mnemonic), AppleWinFormatter::FormatStop (rig.LastStop()), what.c_str());

                rig.RunOk ("T");
                Assert::IsTrue      (rig.LastStop().reason == StopReason::Step, what.c_str());
                Assert::AreNotEqual (kSecond, rig.LastStop().pc, what.c_str());
                Assert::IsTrue      (rig.LastStop().mnemonic.empty(), what.c_str());
            }
        }



        //  Off, and off by default, nothing stops the run but its budget.
        TEST_METHOD (UnstableOpcodesRunWhileTheBreakIsOff)
        {
            Rig  rig;



            LoadOpcode (rig, 0x9E);
            rig.RunOk ("G");
            Assert::IsTrue (rig.LastStop().reason == StopReason::Budget, L"off by default");

            rig.RunOk ("BRKUNSTABLE ON");
            rig.RunOk ("BRKUNSTABLE OFF");
            LoadOpcode (rig, 0x9E);
            rig.RunOk ("G");
            Assert::IsTrue (rig.LastStop().reason == StopReason::Budget, L"turned off");
        }



        //  Of every opcode the 6502 has, only the unstable ones are a stop.
        TEST_METHOD (NoOtherOpcodeIsAStop)
        {
            Rig          rig;
            std::string  mnemonic;



            rig.RunOk ("BRKUNSTABLE ON");

            for (int opcode = 0; opcode <= 0xFF; opcode++)
            {
                bool  isUnstable = std::ranges::any_of (kUnstable, [opcode] (const Unstable & each) { return each.opcode == opcode; });

                rig.target.TryPoke (kProgram, (Byte) opcode);
                Assert::AreEqual (isUnstable, rig.session.GetStops().TryGetUnstableStop (kProgram, mnemonic), std::format (L"${:02X}", opcode).c_str());
            }
        }



        //  The stable undocumented opcodes run on, LAS and SBX among them.
        TEST_METHOD (StableUndocumentedOpcodesDoNotStop)
        {
            static constexpr Byte  kStable[] = { 0xBB, 0xCB, 0xA7, 0x87, 0x0B, 0x4B, 0x6B, 0xEB, 0x07, 0x1A };



            for (Byte opcode : kStable)
            {
                Rig  rig;

                rig.Load (kProgram, { 0xA2, 0x00, opcode, 0xEA, 0xEA, 0x4C, 0x05, 0x03 }, kProgram);
                rig.RunOk ("BRKUNSTABLE ON");
                rig.RunOk ("G");

                Assert::IsTrue (rig.LastStop().reason == StopReason::Budget, std::format (L"${:02X}", opcode).c_str());
            }
        }



        //  A breakpoint at the same instruction is what the stop reports.
        TEST_METHOD (ABreakpointAtTheOpcodeIsTheReason)
        {
            Rig  rig;



            LoadOpcode (rig, 0x9C);
            rig.RunOk ("BRKUNSTABLE ON");
            rig.RunOk ("BP 302");
            rig.RunOk ("G");

            Assert::IsTrue (rig.LastStop().reason == StopReason::Breakpoint);
            Assert::IsTrue (rig.LastStop().breakpointId.has_value());
        }



        //  Every command mode has the command, and each form reports the
        //  setting.
        TEST_METHOD (EveryModeSetsAndReportsIt)
        {
            static constexpr std::pair<CommandMode, const char *>  kModes[] =
            {
                { CommandMode::AppleWin, "" }, { CommandMode::Monitor, "/" }, { CommandMode::GSSquared, "" }, { CommandMode::WinDbg, "!" }, { CommandMode::Casso, "" },
            };



            for (const auto & [mode, prefix] : kModes)
            {
                Rig           rig;
                std::string   command = std::string (prefix) + "BRKUNSTABLE";
                std::wstring  what    = std::format (L"mode {}", (int) mode);
                Reply         reply;

                reply = rig.session.ExecuteLine (command, mode);
                Assert::IsTrue   (reply.status == CommandStatus::Ok, what.c_str());
                Assert::AreEqual (std::string ("Break on unstable opcode: off"), std::get<MessageData> (reply.data).lines.at (0), what.c_str());

                reply = rig.session.ExecuteLine (command + " ON", mode);
                Assert::IsTrue   (reply.status == CommandStatus::Ok, what.c_str());
                Assert::AreEqual (std::string ("Break on unstable opcode: on"), std::get<MessageData> (reply.data).lines.at (0), what.c_str());
                Assert::IsTrue   (rig.session.GetStops().HasUnstableBreak(), what.c_str());

                reply = rig.session.ExecuteLine (command + " MAYBE", mode);
                Assert::IsTrue   (reply.status == CommandStatus::Error, what.c_str());
                Assert::IsTrue   (rig.session.GetStops().HasUnstableBreak(), what.c_str());

                rig.session.ExecuteLine (command + " OFF", mode);
                Assert::IsFalse  (rig.session.GetStops().HasUnstableBreak(), what.c_str());
            }
        }



        //  A 65C02 runs those opcodes as NOPs, so the break is an error on it.
        TEST_METHOD (A65C02DoesNotTakeTheBreak)
        {
            Rig  rig ("Apple2eEnhanced");



            rig.RunFails ("BRKUNSTABLE ON", "not available");
            Assert::IsFalse (rig.session.GetStops().HasUnstableBreak());
            Assert::IsFalse (rig.session.GetStops().HasUnstableOpcodes());

            rig.RunOk ("BRKUNSTABLE OFF");
            LoadOpcode (rig, 0x9E);
            rig.RunOk ("G");
            Assert::IsTrue (rig.LastStop().reason == StopReason::Budget);
        }



        //  Clearing every breakpoint turns it off, as another machine does.
        TEST_METHOD (ItGoesWithTheOtherBreakpoints)
        {
            Rig  rig;



            rig.RunOk ("BRKUNSTABLE ON");
            rig.RunOk ("BPC *");
            Assert::IsFalse (rig.session.GetStops().HasUnstableBreak());

            rig.RunOk ("BRKUNSTABLE ON");
            rig.session.OnMachineChanged ("Apple2e");
            Assert::IsFalse (rig.session.GetStops().HasUnstableBreak());
        }



        //  The debug project has the setting, and applying it to another
        //  session turns the break on there. A project saved with it off
        //  turns it off.
        TEST_METHOD (TheDebugProjectSavesIt)
        {
            Rig                       first;
            std::unique_ptr<Rig>      second   = std::make_unique<Rig>();     // on the heap, as two are too large for the stack
            DebugProject              on;
            DebugProject              off;
            std::vector<std::string>  failures;



            off.CaptureItems (first.session);
            off.CaptureSettings (first.session);
            first.RunOk ("BRKUNSTABLE ON");
            on.CaptureItems (first.session);
            on.CaptureSettings (first.session);

            Assert::IsTrue  (std::ranges::find (on.settings,  "BRKUNSTABLE ON") != on.settings.end());
            Assert::IsFalse (std::ranges::find (off.settings, "BRKUNSTABLE ON") != off.settings.end());

            on.ApplyItems (second->session, failures);
            on.ApplySettings (second->session, failures);
            Assert::IsTrue  (second->session.GetStops().HasUnstableBreak());

            off.ApplyItems (second->session, failures);
            off.ApplySettings (second->session, failures);
            Assert::IsFalse (second->session.GetStops().HasUnstableBreak());
        }



        //  A project saved with the break on opens on a 65C02 with no
        //  failed line for it, and its breakpoints are set there.
        TEST_METHOD (AProjectWithItOpensOnA65C02)
        {
            Rig                       first;
            std::unique_ptr<Rig>      second   = std::make_unique<Rig> ("Apple2eEnhanced");
            DebugProject              project;
            std::vector<std::string>  failures;



            first.RunOk ("BRKUNSTABLE ON");
            first.RunOk ("BP 0300");
            project.CaptureItems (first.session);
            project.CaptureSettings (first.session);

            project.ApplyItems (second->session, failures);
            project.ApplySettings (second->session, failures);

            //  The rig has no watch handlers, so the script's watch lines fail.
            Assert::IsTrue   (std::ranges::none_of (failures, [] (const std::string & line) { return line.contains ("BRKUNSTABLE"); }), L"no failed line for the break");
            Assert::IsFalse  (second->session.GetStops().HasUnstableBreak());
            Assert::AreEqual ((size_t) 1, second->session.GetBreakpoints().GetAll().size());
        }



        //  So do BPLOAD and LOAD for a file BPSAVE wrote. RUN is for a script
        //  the user wrote, and the line is an error there, as it is typed.
        TEST_METHOD (ASavedScriptWithItLoadsOnA65C02)
        {
            Rig             rig ("Apple2eEnhanced");
            ConfigHandlers  config;
            Reply           reply;



            rig.session.AddHandler (&config);
            AssertSucceeded (rig.files.WriteAllText (L"C:\\Work\\bps.txt", "BPC *\r\nBRKUNSTABLE ON\r\nBP 0300\r\n"), L"WriteAllText");

            for (const char * verb : { "BPLOAD bps.txt", "LOAD bps.txt" })
            {
                reply = rig.RunOk (verb);

                Assert::IsFalse  (rig.session.GetStops().HasUnstableBreak());
                Assert::AreEqual ((size_t) 1, rig.session.GetBreakpoints().GetAll().size(), L"the breakpoint after the line is set");
                Assert::IsTrue   (std::ranges::none_of (reply.text, [] (const std::string & line) { return line.contains ("unstable"); }), L"nothing about the line");
            }

            rig.RunFails ("RUN bps.txt", "not available");
        }



        //  The Breakpoints pane's import doesn't count the line as skipped.
        TEST_METHOD (AnImportWithItCountsNoSkippedLineOnA65C02)
        {
            Rig  rig ("Apple2eEnhanced");
            int  skipped = 0;



            skipped = BreakpointImport::Run (rig.session, "BPC *\nBRKUNSTABLE ON\nBP 0300\n",
                                             [&rig] (const std::string & line, CommandMode mode) { return rig.session.ExecuteLine (line, mode); });

            Assert::AreEqual (0, skipped);
            Assert::AreEqual ((size_t) 1, rig.session.GetBreakpoints().GetAll().size());
        }
    };
}
