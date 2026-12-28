#include "Pch.h"

#include "ControllerRig.h"
#include "Debugger/DebuggerController.h"
#include "Debugger/DebugSession.h"
#include "Debugger/Project/DebugProjectStore.h"
#include "Debugger/Project/ProgramStartMonitor.h"
#include "Devices/Disk/DiskImageStore.h"
#include "Machines/Apple2/Common/NibbleFormat.h"
#include "EmuTests/FixtureRomSource.h"
#include "InMemoryPipeTransport.h"
#include "Shell/EmulatorShell.h"
#include "Shell/ShellDebugger.h"
#include "Shell/HeadlessMachineFactory.h"
#include "Shell/MachineBuilder.h"
#include "Ui/Debugger/ConsoleLinks.h"
#include "Ui/Debugger/ProjectSettingsDialog.h"
#include "UiTests/InMemoryFileSystem.h"
#include "HResultAssert.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





namespace ProjectShellTests
{
    static constexpr const wchar_t  * s_kpszFolder = L"C:\\Projects";





    ////////////////////////////////////////////////////////////////////////////////
    //
    //  ProjectRig
    //
    //  A shell over a //e, its debugger's projects in a folder of the test's
    //  own file system. Attach and Detach open and close a debugger as the
    //  CPU thread does, over a transport of the test's.
    //
    ////////////////////////////////////////////////////////////////////////////////

    class ProjectRig
    {
    public:
        InMemoryPipeTransport            transport;
        InMemoryFileSystem               files;
        InMemoryFileSystem               channelFiles;
        std::unique_ptr<EmulatorShell>   shell    = std::make_unique<EmulatorShell>();
        MachineBuildServices             services;
        MachineBuilder                   builder  { shell->GetMachine(), services };     // the machine's memory calls it on each bank switch
        DebuggerController             * debugger = nullptr;



        explicit ProjectRig (TestMachine::Slots slots = TestMachine::Slots::Empty)
        {
            FixtureRomSource  source;
            std::string       error;
            HRESULT           hr      = S_OK;



            hr = HeadlessMachineFactory::Build (shell->GetMachine(), builder, source, "Apple2e", slots, TestMachine::kSeed, error);
            AssertSucceeded (hr, L"the shell's machine builds");

            shell->GetMachine().PowerCycle();
            shell->GetDebugger().GetProject().SetStore (std::make_unique<DebugProjectStore> (files, s_kpszFolder));
        }



        ~ProjectRig()
        {
            Detach();
            shell.reset();
        }



        void Attach()
        {
            std::unique_ptr<DebuggerController>  controller;
            HRESULT                              hr         = S_OK;



            controller = std::make_unique<DebuggerController> (shell->GetMachine(), ControllerRig::Paused (shell->GetCpuManager()), transport, channelFiles, nullptr, 1);

            hr = controller->Open();
            AssertSucceeded (hr, L"the debugger opens");

            debugger = controller.get();
            shell->GetDebugger().AttachDebugger (std::move (controller));
            shell->GetDebugger().GetProject().Service();
        }



        void Detach()
        {
            if (shell->GetDebugger().IsDebuggerOpen())
            {
                shell->GetDebugger().CloseDebugger();
            }

            debugger = nullptr;
        }



        Reply Run (const std::string & line)
        {
            Reply  reply = debugger->GetSession().ExecuteLine (line, CommandMode::AppleWin);



            shell->GetDebugger().GetProject().Service();
            return reply;
        }



        //  A disk booted, or a program started, on the machine.
        void Start (const std::string & disk, const std::string & file = {})
        {
            ProgramStarts  starts;



            starts.bootDisk    = disk;
            starts.program     = file.empty() ? ProgramStarts::Program::None : ProgramStarts::Program::DiskFile;
            starts.programPath = file.empty() ? std::string() : disk;
            starts.programFile = file;

            shell->GetMachine().GetStartMonitor().SetStarts (starts);
            shell->GetDebugger().GetProject().Service();
        }

        //  The labels of the levels in effect, the machine's first left out.
        std::vector<std::string> GetLabels()
        {
            Reply                       reply  = Run ("PROJECT");
            const ProjectData         * data   = std::get_if<ProjectData> (&reply.data);
            std::vector<std::string>    labels;



            Assert::IsNotNull (data, L"PROJECT lists the levels");

            for (size_t i = 1; i < data->levels.size(); i++)
            {
                labels.push_back (data->levels[i].label);
            }

            return labels;
        }

        std::vector<Word> GetBreakpointAddresses()
        {
            Reply                       reply  = debugger->GetSession().ExecuteLine ("BPL", CommandMode::AppleWin);
            const BreakpointListData  * list   = std::get_if<BreakpointListData> (&reply.data);
            std::vector<Word>           result;



            Assert::IsNotNull (list, L"BPL lists the breakpoints");

            for (const BreakpointInfo & info : list->breakpoints)
            {
                result.push_back (info.address);
            }

            return result;
        }
    };





    TEST_CLASS (ProjectShellTests)
    {
    public:

        ////////////////////////////////////////////////////////////////////////////////
        //
        //  ABreakpointComesBackWithTheNextDebugger
        //
        ////////////////////////////////////////////////////////////////////////////////

        TEST_METHOD (ABreakpointComesBackWithTheNextDebugger)
        {
            ProjectRig  rig;



            rig.Attach();
            rig.Run ("BP 300");
            rig.Detach();

            Assert::AreEqual ((size_t) 1, rig.files.FileCount(), L"the machine's project is written as the debugger closes");

            rig.Attach();

            Assert::IsTrue (rig.GetBreakpointAddresses() == std::vector<Word> { 0x0300 }, L"the breakpoint is set again");
        }





        ////////////////////////////////////////////////////////////////////////////////
        //
        //  ATemporaryMachineWritesNoAutomaticProject
        //
        ////////////////////////////////////////////////////////////////////////////////

        TEST_METHOD (ATemporaryMachineWritesNoAutomaticProject)
        {
            ProjectRig  rig;



            rig.shell->GetMachine().GetConfig().isTemporary = true;

            rig.Attach();
            rig.Run ("BP 300");
            rig.Detach();

            Assert::AreEqual ((size_t) 0, rig.files.FileCount());
        }





        ////////////////////////////////////////////////////////////////////////////////
        //
        //  ProjectListsTheLevels
        //
        ////////////////////////////////////////////////////////////////////////////////

        TEST_METHOD (ProjectListsTheLevels)
        {
            ProjectRig            rig;
            Reply                 reply;
            const ProjectData   * data  = nullptr;



            rig.Attach();
            rig.Start ("C:\\Disks\\game.dsk", "EDIT.SYSTEM");
            rig.Run ("BP 300");
            reply = rig.Run ("PROJECT");
            data  = std::get_if<ProjectData> (&reply.data);

            Assert::IsTrue    (reply.status == CommandStatus::Ok, L"PROJECT succeeds");
            Assert::IsNotNull (data);
            Assert::AreEqual  ((size_t) 3, data->levels.size());
            Assert::AreEqual  (std::string ("machine"),     data->levels[0].scope);
            Assert::AreEqual  (std::string ("game.dsk"),    data->levels[1].label);
            Assert::AreEqual  (std::string ("EDIT.SYSTEM"), data->levels[2].label);
            Assert::AreEqual  ((size_t) 0, data->levels[1].items);
            Assert::AreEqual  ((size_t) 1, data->levels[2].items, L"the breakpoint is the program's");
            Assert::IsTrue    (data->levels[2].isAutomatic);
            Assert::IsTrue    (data->newItems == ProjectLevel::Program, L"new items go to the innermost");
        }





        ////////////////////////////////////////////////////////////////////////////////
        //
        //  TheSessionHasTheLevelsAndTheirCounts
        //
        ////////////////////////////////////////////////////////////////////////////////

        TEST_METHOD (TheSessionHasTheLevelsAndTheirCounts)
        {
            ProjectRig                          rig;
            std::shared_ptr<const ProjectData>  data;



            rig.Attach();
            rig.Start ("C:\\Disks\\game.dsk");
            rig.Run ("BP 300");
            rig.Run ("PROJECT NEW machine");
            data = rig.debugger->GetSession().GetLevels().GetProjects();

            Assert::IsNotNull (data.get(), L"the windows' copy of the levels");
            Assert::AreEqual  ((size_t) 2, data->levels.size());
            Assert::AreEqual  (std::string ("game.dsk"), data->levels[1].label);
            Assert::AreEqual  ((size_t) 1, data->levels[1].items, L"the breakpoint is counted");
            Assert::IsTrue    (data->newItems == ProjectLevel::Machine, L"new items go to the machine now");
        }





        ////////////////////////////////////////////////////////////////////////////////
        //
        //  SaveAsWritesTheFileAndPointsTheScopeAtIt
        //
        ////////////////////////////////////////////////////////////////////////////////

        TEST_METHOD (SaveAsWritesTheFileAndPointsTheScopeAtIt)
        {
            ProjectRig  rig;
            Reply       reply;



            rig.Attach();
            rig.Run ("BP 300");
            reply = rig.Run ("PROJECT SAVEAS \"C:\\Work\\game.cassoproj\"");

            Assert::IsTrue (reply.status == CommandStatus::Ok, L"PROJECT SAVEAS succeeds");
            Assert::IsTrue (rig.files.Exists (L"C:\\Work\\game.cassoproj"), L"the chosen file is written");
            Assert::IsTrue (rig.files.PeekContent (L"C:\\Work\\game.cassoproj").find ("BP 0300") != std::string::npos ||
                            rig.files.PeekContent (L"C:\\Work\\game.cassoproj").find ("BP 300")  != std::string::npos,
                            L"with the breakpoint in it");

            rig.Run ("BP 400");
            rig.Detach();
            rig.Attach();

            Assert::IsTrue (rig.GetBreakpointAddresses() == std::vector<Word> { 0x0300, 0x0400 }, L"the scope opens the chosen file, saved since");
        }





        ////////////////////////////////////////////////////////////////////////////////
        //
        //  StartupCommandsRunWhenTheProjectOpens
        //
        ////////////////////////////////////////////////////////////////////////////////

        TEST_METHOD (StartupCommandsRunWhenTheProjectOpens)
        {
            ProjectRig  rig;



            rig.Attach();
            rig.Run ("BP 300");
            rig.shell->GetDebugger().SetDebuggerStartupCommands ({ { "BP 500", CommandMode::AppleWin } });
            rig.shell->GetDebugger().GetProject().Service();
            rig.Detach();

            rig.Attach();

            Assert::IsTrue (rig.GetBreakpointAddresses() == std::vector<Word> { 0x0300, 0x0500 }, L"the project's breakpoint, then the startup command's");
        }





        ////////////////////////////////////////////////////////////////////////////////
        //
        //  ABloadOpensTheProgramsLevel
        //
        //  Both levels' breakpoints are set. A disk's boot removes the program's,
        //  and the next BLOAD sets it again.
        //
        ////////////////////////////////////////////////////////////////////////////////

        TEST_METHOD (ABloadOpensTheProgramsLevel)
        {
            ProjectRig  rig;



            rig.channelFiles.WriteAllText (L"C:\\Work\\prog.bin", std::string ("\xA9\x41\x60", 3));

            rig.Attach();
            rig.Run ("BP 300");
            rig.Run ("BLOAD C:\\Work\\prog.bin 300");
            rig.Run ("BP 400");

            Assert::IsTrue (rig.GetLabels() == std::vector<std::string> { "prog.bin" });
            Assert::IsTrue (rig.GetBreakpointAddresses() == std::vector<Word> { 0x0300, 0x0400 }, L"both levels' breakpoints");

            rig.Start ("C:\\Disks\\game.dsk");
            Assert::IsTrue (rig.GetLabels() == std::vector<std::string> { "game.dsk" }, L"the boot ends the program's level");
            Assert::IsTrue (rig.GetBreakpointAddresses() == std::vector<Word> { 0x0300 }, L"the machine's alone");

            rig.Run ("BLOAD C:\\Work\\prog.bin 300");
            Assert::IsTrue (rig.GetBreakpointAddresses() == std::vector<Word> { 0x0300, 0x0400 }, L"the program's is back");

            rig.Detach();
            Assert::AreEqual ((size_t) 3, rig.files.FileCount(), L"a file a level");
        }





        ////////////////////////////////////////////////////////////////////////////////
        //
        //  AStartReplacesItsLevelAndTheOnesInsideIt
        //
        ////////////////////////////////////////////////////////////////////////////////

        TEST_METHOD (AStartReplacesItsLevelAndTheOnesInsideIt)
        {
            ProjectRig  rig;



            rig.Attach();
            rig.Start ("C:\\Disks\\one.dsk");
            rig.Run   ("BP 300");
            rig.Start ("C:\\Disks\\one.dsk", "FIRST");
            rig.Run   ("BP 400");

            rig.Start ("C:\\Disks\\one.dsk", "SECOND");
            rig.Run   ("BPC 1");
            rig.Run   ("BP 500");
            Assert::IsTrue (rig.GetBreakpointAddresses() == std::vector<Word> { 0x0300, 0x0500 }, L"the disk's stays");

            rig.Start ("C:\\Disks\\one.dsk", "FIRST");
            Assert::IsTrue (rig.GetBreakpointAddresses() == std::vector<Word> { 0x0300, 0x0400 });

            rig.Start ("C:\\Disks\\two.dsk");
            Assert::IsTrue (rig.GetBreakpointAddresses().empty(), L"another disk ends both");

            rig.Start ("C:\\Disks\\one.dsk", "SECOND");
            Assert::IsTrue (rig.GetBreakpointAddresses() == std::vector<Word> { 0x0300, 0x0500 });
        }





        ////////////////////////////////////////////////////////////////////////////////
        //
        //  MergeAddsTheItemsOfTheLevelsThatEnded
        //
        //  A breakpoint both have is not added again, and a disabled one is
        //  added disabled.
        //
        ////////////////////////////////////////////////////////////////////////////////

        TEST_METHOD (MergeAddsTheItemsOfTheLevelsThatEnded)
        {
            ProjectRig                  rig;
            Reply                       reply;
            const BreakpointListData  * list = nullptr;



            rig.Attach();
            rig.Start ("C:\\Disks\\one.dsk", "SECOND");
            rig.Run   ("BP 500");
            rig.Start ("C:\\Disks\\one.dsk", "FIRST");
            rig.Run   ("BP 300");
            rig.Run   ("BPD 1");
            rig.Start ("C:\\Disks\\one.dsk", "SECOND");

            Assert::IsTrue (rig.GetBreakpointAddresses() == std::vector<Word> { 0x0500 });

            rig.Run ("PROJECT MERGE");
            reply = rig.Run ("BPL");
            list  = std::get_if<BreakpointListData> (&reply.data);

            Assert::IsNotNull (list);
            Assert::AreEqual  ((size_t) 2, list->breakpoints.size(), L"$0500 is not added twice");
            Assert::IsTrue    (list->breakpoints[0].enabled);
            Assert::AreEqual  ((Word) 0x0300, list->breakpoints[1].address);
            Assert::IsFalse   (list->breakpoints[1].enabled);
            Assert::IsTrue    (list->breakpoints[1].level == ProjectLevel::Program);
        }





        ////////////////////////////////////////////////////////////////////////////////
        //
        //  AProgramWithNoFileStartsWithTheLastOnesItems
        //
        ////////////////////////////////////////////////////////////////////////////////

        TEST_METHOD (AProgramWithNoFileStartsWithTheLastOnesItems)
        {
            ProjectRig                                    rig;
            std::shared_ptr<const DebuggerViewSnapshot>   snapshot;
            std::vector<std::string>                      lines;
            std::vector<ConsoleLinks::Link>               links;



            rig.channelFiles.WriteAllText (L"C:\\Work\\one.bin", std::string ("\xA9\x41\x60", 3));
            rig.channelFiles.WriteAllText (L"C:\\Work\\two.bin", std::string ("\xA9\x42\x60", 3));

            rig.Attach();
            rig.Run ("BLOAD C:\\Work\\one.bin 300");
            rig.Run ("BP 300");
            (void) rig.shell->GetDebugger().TakeDebuggerUpdate (snapshot, lines);

            rig.Run ("BLOAD C:\\Work\\two.bin 300");
            (void) rig.shell->GetDebugger().TakeDebuggerUpdate (snapshot, lines);

            Assert::IsTrue (rig.GetBreakpointAddresses() == std::vector<Word> { 0x0300 });
            Assert::IsTrue (std::ranges::any_of (lines, [&] (const std::string & line) { return ConsoleLinks::Parse (line, links) == L"Started the program project for two.bin: 1 breakpoint"; }),
                            L"the console's line");

            rig.Run ("BPC *");
            rig.Run ("BLOAD C:\\Work\\one.bin 300");
            rig.Run ("BLOAD C:\\Work\\two.bin 300");
            Assert::IsTrue (rig.GetBreakpointAddresses().empty(), L"a file with no items is not a missing one");
        }





        ////////////////////////////////////////////////////////////////////////////////
        //
        //  KeepMovesAnItemAndClearRemovesALevels
        //
        ////////////////////////////////////////////////////////////////////////////////

        TEST_METHOD (KeepMovesAnItemAndClearRemovesALevels)
        {
            ProjectRig  rig;
            Reply       reply;



            rig.Attach();
            rig.Start ("C:\\Disks\\one.dsk", "FIRST");
            rig.Run   ("BP 300");
            rig.Run   ("BP 400");
            rig.Run   ("WA 300");
            rig.Run   ("PROJECT KEEP DISK BP 0");
            rig.Run   ("PROJECT KEEP DISK W 0");

            reply = rig.Run ("PROJECT KEEP DISK BP 9");
            Assert::IsTrue (reply.status == CommandStatus::Error, L"no such breakpoint");

            rig.Start ("C:\\Disks\\one.dsk");
            Assert::IsTrue   (rig.GetBreakpointAddresses() == std::vector<Word> { 0x0300 }, L"the disk has it now");
            Assert::AreEqual ((size_t) 1, rig.debugger->GetSession().GetWatches().GetAll().size());

            reply = rig.Run ("PROJECT NEW PROGRAM");
            Assert::IsTrue (reply.status == CommandStatus::Error, L"no program is running");

            rig.Run ("PROJECT NEW MACHINE");
            rig.Run ("BP 500");
            rig.Run ("PROJECT CLEAR DISK");
            Assert::IsTrue (rig.GetBreakpointAddresses() == std::vector<Word> { 0x0500 }, L"the machine's alone");
        }





        ////////////////////////////////////////////////////////////////////////////////
        //
        //  OpenReplacesOneLevelsItems
        //
        ////////////////////////////////////////////////////////////////////////////////

        TEST_METHOD (OpenReplacesOneLevelsItems)
        {
            ProjectRig  rig;
            Reply       reply;



            rig.Attach();
            rig.Start ("C:\\Disks\\one.dsk", "FIRST");
            rig.Run   ("BP 300");
            rig.Run   ("PROJECT KEEP DISK BP 0");
            rig.Run   ("PROJECT SAVEAS DISK \"C:\\Work\\one.cassoproj\"");
            rig.Run   ("BPC 0");
            rig.Run   ("BP 400");

            reply = rig.Run ("PROJECT OPEN DISK \"C:\\Work\\one.cassoproj\"");

            Assert::IsTrue (reply.status == CommandStatus::Ok);
            Assert::IsTrue (rig.GetBreakpointAddresses() == std::vector<Word> { 0x0300, 0x0400 }, L"the disk's from the file, and the program's");
        }





        ////////////////////////////////////////////////////////////////////////////////
        //
        //  AnotherMachineEndsTheOldOnesItems
        //
        ////////////////////////////////////////////////////////////////////////////////

        TEST_METHOD (AnotherMachineEndsTheOldOnesItems)
        {
            ProjectRig  rig;



            rig.Attach();
            rig.Run ("BP 300");
            rig.Run ("WA 300");
            rig.shell->GetMachine().GetConfig().name = "Other";
            rig.shell->GetDebugger().NotifyDebugMachineChanged ("Other");
            rig.shell->GetDebugger().GetProject().Service();

            Assert::IsTrue (rig.GetBreakpointAddresses().empty());
            Assert::IsTrue (rig.debugger->GetSession().GetWatches().GetAll().empty());
        }





        ////////////////////////////////////////////////////////////////////////////////
        //
        //  EndSliceEndsOneSlice
        //
        ////////////////////////////////////////////////////////////////////////////////

        TEST_METHOD (EndSliceEndsOneSlice)
        {
            ProjectRig       rig;
            MachineRunner  & runner = rig.shell->GetMachine().GetRunner();



            runner.EndSlice();
            Assert::IsTrue (runner.RunCycles (1000) < 10, L"after the instruction in progress");
            Assert::IsTrue (runner.RunCycles (1000) >= 1000, L"the next one runs in full");
        }





        ////////////////////////////////////////////////////////////////////////////////
        //
        //  NoStoreMeansNoProject
        //
        ////////////////////////////////////////////////////////////////////////////////

        TEST_METHOD (NoStoreMeansNoProject)
        {
            ProjectRig  rig;
            Reply       reply;



            rig.shell->GetDebugger().GetProject().SetStore (nullptr);
            rig.Attach();
            reply = rig.Run ("PROJECT");

            Assert::IsTrue (reply.status == CommandStatus::Error, L"PROJECT fails without a store");
            Assert::AreEqual ((size_t) 0, rig.files.FileCount(), L"and nothing is written");
        }





        ////////////////////////////////////////////////////////////////////////////////
        //
        //  TheLevelsLineLinksTheProjectAndItsFile
        //
        //  "project" is linked to the project's file and the disk's name to its
        //  image file; neither path is written out.
        //
        ////////////////////////////////////////////////////////////////////////////////

        TEST_METHOD (TheLevelsLineLinksTheProjectAndItsFile)
        {
            DebugProject                     project;
            std::vector<ConsoleLinks::Link>  links;
            std::wstring                     shown;



            project.scope    = { ProjectScopeKind::Disk, "0123", "demo.dsk", "C:\\Disks\\demo.dsk" };
            project.filePath = L"C:\\Projects\\disk-1.cassoproj";
            shown            = ConsoleLinks::Parse (ShellDebugProject::GetLevelLine ("Opened", project), links);

            Assert::AreEqual (std::wstring (L"Opened the disk project for demo.dsk: 0 breakpoints"), shown);
            Assert::AreEqual ((size_t) 2, links.size());
            Assert::AreEqual (16, links[0].start, L"the word project");
            Assert::AreEqual (7,  links[0].length);
            Assert::AreEqual (project.filePath, links[0].path);
            Assert::AreEqual (28, links[1].start, L"the disk's name");
            Assert::AreEqual (8, links[1].length);
            Assert::AreEqual (std::wstring (L"C:\\Disks\\demo.dsk"), links[1].path);

            project.scope = { ProjectScopeKind::Machine, "Apple2e", "Apple2e" };
            shown         = ConsoleLinks::Parse (ShellDebugProject::GetLevelLine ("Opened", project), links);

            Assert::AreEqual (std::wstring (L"Opened the machine project for Apple2e: 0 breakpoints"), shown);
            Assert::AreEqual ((size_t) 1, links.size(), L"has no file to link");
        }





        ////////////////////////////////////////////////////////////////////////////////
        //
        //  TheConsoleGetsTheProjectLineWhenAProjectLoads
        //
        ////////////////////////////////////////////////////////////////////////////////

        TEST_METHOD (TheConsoleGetsTheProjectLineWhenAProjectLoads)
        {
            ProjectRig                                    rig;
            std::shared_ptr<const DebuggerViewSnapshot>   snapshot;
            std::vector<std::string>                      lines;
            std::vector<ConsoleLinks::Link>               links;
            bool                                          isFound = false;



            rig.Attach();
            rig.Run ("BP 300");
            rig.Detach();
            rig.Attach();

            (void) rig.shell->GetDebugger().TakeDebuggerUpdate (snapshot, lines);

            for (const std::string & line : lines)
            {
                if (ConsoleLinks::Parse (line, links).starts_with (L"Opened the machine project for ") && !links.empty())
                {
                    isFound = links[0].path.starts_with (L"C:\\Projects\\") && links[0].path.ends_with (L".cassoproj");
                }
            }

            Assert::IsTrue (isFound, L"with project linked to the project's file");
        }
    };





    TEST_CLASS (ProjectSettingsDialogTests)
    {
    public:

        ////////////////////////////////////////////////////////////////////////////////
        //
        //  ARowIsACommandInItsMode
        //
        ////////////////////////////////////////////////////////////////////////////////

        TEST_METHOD (ARowIsACommandInItsMode)
        {
            DebugProject::StartupCommand  command;
            std::wstring                  error;



            Assert::IsTrue   (ProjectSettingsDialog::TryMakeCommand (L"  300L ", L"monitor", command, error), L"a mode in any case");
            Assert::AreEqual (std::string ("300L"), command.text, L"trimmed");
            Assert::IsTrue   (command.mode == CommandMode::Monitor);

            Assert::IsTrue   (ProjectSettingsDialog::TryMakeCommand (L"BP 300", L"", command, error), L"no mode is AppleWin");
            Assert::IsTrue   (command.mode == CommandMode::AppleWin);

            Assert::IsFalse  (ProjectSettingsDialog::TryMakeCommand (L"   ", L"Casso", command, error), L"no text");
            Assert::IsFalse  (error.empty());

            Assert::IsFalse  (ProjectSettingsDialog::TryMakeCommand (L"BP 300", L"Forth", command, error), L"no such mode");
        }
    };
}
