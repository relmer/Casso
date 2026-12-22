#include "Pch.h"

#include "Debugger/DebuggerController.h"
#include "EmuTests/TestMachine.h"
#include "InMemoryPipeTransport.h"
#include "Shell/CpuManager.h"
#include "UiTests/InMemoryFileSystem.h"
#include "Core/TextEncoding.h"





using namespace Microsoft::VisualStudio::CppUnitTestFramework;





namespace DebuggerControllerTests
{
    ////////////////////////////////////////////////////////////////////////////////
    //
    //  DebuggerControllerTests
    //
    //  The debugger inside the running emulator, over a real machine and the
    //  in-memory transport, so a whole client conversation runs with no pipe.
    //
    ////////////////////////////////////////////////////////////////////////////////

    TEST_CLASS (DebuggerControllerTests)
    {
    public:

        class Rig
        {
        public:
            TestMachine            machine;
            CpuManager             cpuManager;
            InMemoryPipeTransport  transport;
            InMemoryFileSystem     files;
            DebuggerController     controller;



            explicit Rig (bool paused = false) :
                machine    (std::string ("Apple2e"), TestMachine::Slots::DiskOnly),
                controller (machine, InitCpu (cpuManager, paused), transport, files,
                            [] (ChannelHello & hello) { hello.title = "test"; hello.machine = "Apple2e"; },
                            4242)
            {
            }



            static CpuManager & InitCpu (CpuManager & cpu, bool paused)
            {
                cpu.SetPaused (paused);
                return cpu;
            }



            //  Opens, connects one client, sends one line, and pumps it through.
            ChannelConnectionId OpenAndSend (const std::string & line)
            {
                HRESULT              hr         = controller.Open();
                ChannelConnectionId  connection = 0;



                Assert::IsTrue (SUCCEEDED (hr), L"the channel opened");

                connection = transport.Connect();
                transport.Send (connection, line);
                controller.Pump();

                return connection;
            }
        };





        TEST_METHOD (OpeningStartsListening)
        {
            std::unique_ptr<Rig>    rigOwner = std::make_unique<Rig>();   // heap: the rig overflows the frame (C6262)
            Rig                   & rig      = *rigOwner;
            HRESULT                 hr       = S_OK;



            Assert::IsFalse (rig.transport.IsListening());

            hr = rig.controller.Open();

            Assert::IsTrue (SUCCEEDED (hr));
            Assert::IsTrue (rig.controller.IsOpen());
            Assert::IsTrue (rig.transport.IsListening());
        }





        //  Closing stops the server and drops clients, after telling them so.
        TEST_METHOD (ClosingDisconnectsClientsAfterSayingSo)
        {
            std::unique_ptr<Rig>    rigOwner = std::make_unique<Rig>();   // heap: the rig overflows the frame (C6262)
            Rig                   & rig      = *rigOwner;
            ChannelConnectionId  connection = rig.OpenAndSend (R"({"type":"command","id":1,"line":"R"})");
            size_t               before     = 0;



            before = rig.transport.Written (connection).size();

            rig.controller.Close();

            Assert::IsFalse (rig.controller.IsOpen());
            Assert::IsFalse (rig.transport.IsListening(), L"no longer accepting");
            Assert::IsTrue  (rig.transport.Written (connection).size() > before, L"a closing record went out first");
            Assert::IsTrue  (rig.transport.Written (connection).back().find ("closing") != std::string::npos);
            Assert::IsTrue  (rig.transport.GetConnections().empty(), L"and every client was dropped");
        }





        //  A debugger closed to free the pipe is not a request to forget what
        //  the user set up: breakpoints stay armed and a paused machine stays
        //  paused.
        TEST_METHOD (ClosingLeavesBreakpointsAndPauseAlone)
        {
            std::unique_ptr<Rig>    rigOwner   = std::make_unique<Rig> (true);   // heap: the rig overflows the frame (C6262)
            Rig                   & rig        = *rigOwner;
            ChannelConnectionId     connection = 0;



            connection = rig.OpenAndSend (R"({"type":"command","id":1,"line":"BP C600"})");
            Assert::IsTrue (connection != 0);

            Assert::AreEqual ((size_t) 1, rig.controller.GetSession().GetBreakpoints().GetAll().size(),
                              L"the client set a breakpoint");

            rig.controller.Close();

            Assert::AreEqual ((size_t) 1, rig.controller.GetSession().GetBreakpoints().GetAll().size(),
                              L"closing left it armed");
            Assert::IsTrue   (rig.cpuManager.IsPaused(), L"and left the machine paused");
        }





        //  `--debugger` opens at start without pausing: a debugger attaching to a
        //  running program must not stop it.
        TEST_METHOD (OpeningDoesNotPauseARunningMachine)
        {
            std::unique_ptr<Rig>    rigOwner = std::make_unique<Rig> (false);   // heap: the rig overflows the frame (C6262)
            Rig                   & rig      = *rigOwner;
            HRESULT                 hr       = S_OK;



            hr = rig.controller.Open();

            Assert::IsTrue  (SUCCEEDED (hr));
            Assert::IsFalse (rig.cpuManager.IsPaused());
            Assert::IsTrue  (rig.controller.GetSession().GetRunState() == RunState::FreeRunning);
        }





        TEST_METHOD (TheHandshakeDescribesThisInstance)
        {
            std::unique_ptr<Rig>    rigOwner = std::make_unique<Rig> (true);   // heap: the rig overflows the frame (C6262)
            Rig                   & rig      = *rigOwner;
            ChannelHello            hello    = rig.controller.GetInstance();



            Assert::AreEqual ((uint32_t) 4242, hello.pid);
            Assert::AreEqual (1, hello.protocol);
            Assert::AreEqual (std::string ("test"),    hello.title);
            Assert::AreEqual (std::string ("Apple2e"), hello.machine);
            Assert::IsTrue   (hello.isPaused);

            //  The machine's drives are reported, empty ones as null.
            Assert::IsFalse  (hello.disks.empty(), L"the drives are listed");
            Assert::IsFalse  (hello.disks[0].path.has_value(), L"an empty drive reads as null");
        }



        //  Both cards' drives, each with its slot: the main card's in 6, then
        //  the second card's in 5.
        TEST_METHOD (TheHandshakeHasBothDiskCardsDrives)
        {
            TestMachine            machine ("Apple2e", TestMachine::Slots::DiskOnly, [] (MachineConfig & config, MachineBuildServices &)
            {
                SlotConfig  second;



                second.slot   = 5;
                second.device = "disk-ii";
                config.slots.push_back (second);
            });
            CpuManager             cpuManager;
            InMemoryPipeTransport  transport;
            InMemoryFileSystem     files;
            DebuggerController     controller (machine, Rig::InitCpu (cpuManager, true), transport, files, [] (ChannelHello &) {}, 4242);
            ChannelHello           hello      = controller.GetInstance();
            std::string            drives;



            for (const ChannelDisk & disk : hello.disks)
            {
                drives += std::format ("S{},D{} ", disk.slot, disk.drive);
            }

            Assert::AreEqual (std::string ("S6,D1 S6,D2 S5,D1 S5,D2 "), drives);
        }





        //  The shell compares the count across a pump, so the window is
        //  refreshed after a step a client runs through the channel.
        TEST_METHOD (EveryLineRunIsCounted)
        {
            std::unique_ptr<Rig>    rigOwner = std::make_unique<Rig> (true);   // heap: the rig overflows the frame (C6262)
            Rig                   & rig      = *rigOwner;
            uint64_t                before   = rig.controller.GetLinesRun();



            rig.controller.RunLine ("R", CommandMode::AppleWin, {}, {}, false);
            rig.controller.RunLine ("not a command", CommandMode::AppleWin, {}, {}, false);

            Assert::AreEqual (before + 2, rig.controller.GetLinesRun(), L"a line that fails is counted too");
        }





        //  A mode a request names applies to that line only. Switching the
        //  session's mode would change it for every other client.
        TEST_METHOD (ARequestModeDoesNotSwitchTheSession)
        {
            std::unique_ptr<Rig>    rigOwner = std::make_unique<Rig> (true);   // heap: more than a function's stack allows (C6262)
            Rig                   & rig      = *rigOwner;
            Reply                   reply;



            //  `300.30F` is an examine in the Monitor and not a command at all
            //  in AppleWin, so its status says which mode the line ran in.
            reply = rig.controller.RunLine ("300.30F", CommandMode::Monitor, {}, {}, false);
            Assert::IsTrue (reply.status == CommandStatus::Ok, L"the line ran in the mode the request named");

            Assert::IsTrue (rig.controller.GetSession().GetMode() == CommandMode::AppleWin,
                            L"and the session's own mode is unchanged");

            reply = rig.controller.RunLine ("300.30F", {}, {}, {}, false);
            Assert::IsTrue (reply.status == CommandStatus::Unknown, L"a request naming no mode uses the session's");
        }





        //  HELP run through the channel returns the help text in every mode.
        TEST_METHOD (HelpReturnsItsTextInEveryMode)
        {
            std::unique_ptr<Rig>    rigOwner = std::make_unique<Rig> (true);   // heap: more than a function's stack allows (C6262)
            Rig                   & rig      = *rigOwner;
            Reply                   reply;



            for (auto [mode, line] : { std::pair { CommandMode::AppleWin,  "HELP"  }, std::pair { CommandMode::Casso,     "HELP"  },
                                       std::pair { CommandMode::Monitor,   "/HELP" }, std::pair { CommandMode::GSSquared, "help"  },
                                       std::pair { CommandMode::WinDbg,    ".help" } })
            {
                std::wstring  where = TextEncoding::NarrowToWide (std::format ("{} in mode {}", line, (int) mode));



                reply = rig.controller.RunLine (line, mode, {}, {}, false);
                Assert::IsTrue  (reply.status == CommandStatus::Ok, where.c_str());
                Assert::IsFalse (reply.text.empty(), where.c_str());
            }
        }





        //  A budget a request carries applies to that line's run, and the
        //  session's own budget comes back afterwards.
        TEST_METHOD (ARequestBudgetIsPutBackAfterTheLine)
        {
            std::unique_ptr<Rig>    rigOwner = std::make_unique<Rig> (true);   // heap: more than a function's stack allows (C6262)
            Rig                   & rig      = *rigOwner;
            Reply                   reply;



            rig.controller.GetSession().SetBudget (5000);

            reply = rig.controller.RunLine ("R", {}, 123, {}, false);
            Assert::IsFalse (reply.command.empty(), L"the line ran");

            Assert::IsTrue   (rig.controller.GetSession().GetBudget().has_value());
            Assert::AreEqual ((uint64_t) 5000, *rig.controller.GetSession().GetBudget());
        }





        //  A line that sets a budget of its own keeps it, though the request
        //  carried one for the line.
        TEST_METHOD (ABudgetLineKeepsItsBudget)
        {
            std::unique_ptr<Rig>    rigOwner = std::make_unique<Rig> (true);   // heap: the rig overflows the frame (C6262)
            Rig                   & rig      = *rigOwner;



            (void) rig.controller.RunLine ("BUDGET 777", {}, 123, {}, false);

            Assert::IsTrue   (rig.controller.GetSession().GetBudget().has_value());
            Assert::AreEqual ((uint64_t) 777, *rig.controller.GetSession().GetBudget());
        }



        //  A blank line ends an A block and is otherwise nothing.
        TEST_METHOD (ABlankLineEndsAnAssemblyBlockAndIsOtherwiseNothing)
        {
            std::unique_ptr<Rig>    rigOwner = std::make_unique<Rig> (true);   // heap: more than a function's stack allows (C6262)
            Rig                   & rig      = *rigOwner;
            Reply  reply = rig.controller.RunLine ("", {}, {}, {}, false);



            Assert::IsTrue (reply.status == CommandStatus::Ok, L"outside a block, nothing");

            (void) rig.controller.RunLine ("A 300", {}, {}, {}, false);
            (void) rig.controller.RunLine ("LDA #$41", {}, {}, {}, false);
            Assert::IsTrue  (rig.controller.GetSession().GetInterpreter().IsAssembling());

            (void) rig.controller.RunLine ("", {}, {}, {}, false);
            Assert::IsFalse (rig.controller.GetSession().GetInterpreter().IsAssembling(), L"the blank line ended the block");
        }



        //  A new machine ends an A block, whose opcodes were the old CPU's,
        //  and the session is paused or running as the new machine is.
        TEST_METHOD (AMachineChangeEndsAnAssemblyBlockAndTakesTheMachinesState)
        {
            std::unique_ptr<Rig>    rigOwner = std::make_unique<Rig> (true);   // heap: the rig overflows the frame (C6262)
            Rig                   & rig      = *rigOwner;



            (void) rig.controller.RunLine ("A 300", {}, {}, {}, false);
            Assert::IsTrue (rig.controller.GetSession().GetInterpreter().IsAssembling());

            rig.controller.GetSession().OnMachineChanged ("Apple //c", false);
            Assert::IsFalse (rig.controller.GetSession().GetInterpreter().IsAssembling());
            Assert::IsTrue  (rig.controller.GetSession().GetRunState() == RunState::FreeRunning, L"the new machine runs");

            rig.controller.GetSession().OnMachineChanged ("Apple //e", true);
            Assert::IsTrue  (rig.controller.GetSession().GetRunState() == RunState::Paused);
        }



        TEST_METHOD (APauseWithNoRunStopsTheMachineAndSaysSo)
        {
            std::unique_ptr<Rig>    rigOwner = std::make_unique<Rig> (false);   // heap: the rig overflows the frame (C6262)
            Rig                   & rig      = *rigOwner;



            rig.controller.RequestPause();
            Assert::IsFalse (rig.cpuManager.IsPaused(), L"the pause waits for its landing point");

            rig.controller.GetRunDriver().OnPausePointReached (0);

            Assert::IsTrue (rig.cpuManager.IsPaused());
            Assert::IsTrue (rig.controller.GetSession().GetRunState() == RunState::Paused);
        }



        //  A running Casso's debugger reads and writes host files: SYM LOAD in the
        //  window or from a pipe client goes through the file system it was built
        //  with, as it does in batch mode.
        TEST_METHOD (FileCommandsUseTheFileSystemItWasGiven)
        {
            std::unique_ptr<Rig>    rigOwner = std::make_unique<Rig> (true);   // heap: more than a function's stack allows (C6262)
            Rig                   & rig      = *rigOwner;
            Reply                   reply;



            rig.files.WriteAllText (L"C:\\syms\\demo.dbg", "Speak=$6067\n");

            reply = rig.controller.GetSession().ExecuteLine ("SYM LOAD \"C:\\syms\\demo.dbg\"", CommandMode::AppleWin);
            Assert::IsTrue (reply.status == CommandStatus::Ok, TextEncoding::NarrowToWide (reply.error.detail).c_str());

            reply = rig.controller.GetSession().ExecuteLine ("BSAVE \"C:\\out\\zp.bin\" 0:F", CommandMode::AppleWin);
            Assert::IsTrue (reply.status == CommandStatus::Ok, TextEncoding::NarrowToWide (reply.error.detail).c_str());
            Assert::IsTrue (rig.files.Exists (L"C:\\out\\zp.bin"), L"BSAVE wrote through it");

            reply = rig.controller.GetSession().ExecuteLine ("BP Speak", CommandMode::AppleWin);
            Assert::IsTrue (reply.status == CommandStatus::Ok, L"the loaded symbol resolves");
        }
    };
}
