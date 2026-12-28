#include "Pch.h"

#include "DebuggerTests/HandlerTestRig.h"
#include "Debugger/DebugHandlerSet.h"
#include "Debugger/Project/DebugProject.h"
#include "Debugger/Project/DebugProjectStore.h"
#include "Debugger/Project/ProgramStartMonitor.h"
#include "Debugger/Project/ProjectSwitchGuard.h"
#include "HResultAssert.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  DebugProjectTests
//
//  The debug project's engine part, its JSON and its store, over in-memory
//  files (FR-166 to FR-168, FR-170, SC-046): what one session sets comes
//  back in another; a symbol file beside the project is written relative to
//  it; the store opens, saves, saves under a name and copies an unreadable
//  file aside; and a save waits two seconds past the last change.
//
////////////////////////////////////////////////////////////////////////////////

namespace DebuggerTests
{
    TEST_CLASS (DebugProjectTests)
    {
    public:

        struct SessionRig
        {
            HandlerRig<BreakpointHandlers>  rig;
            DebugHandlerSet                 handlers;

            SessionRig()
            {
                handlers.Attach (rig.session);
            }
        };

        static void Capture (DebugProject & project, DebugSession & session, const ExecutionHandlers * execution = nullptr)
        {
            project.CaptureItems    (session);
            project.CaptureSettings (session, execution);
        }





        static void Apply (DebugProject & project, DebugSession & session, std::vector<std::string> & failures)
        {
            project.ApplyItems    (session, failures);
            project.ApplySettings (session, failures);
        }





        static std::string List (SessionRig & session, const std::string & line)
        {
            std::string  text;



            for (const std::string & each : session.rig.RunOk (line).text)
            {
                text += each + "\n";
            }

            return text;
        }


        //  Two projects that each open the other switch back and forth until
        //  the guard pauses switching; a scope outside them ends the pause.
        TEST_METHOD (SwitchesBackAndForthAreHeld)
        {
            ProjectSwitchGuard  guard;
            ProjectScope        demo;
            ProjectScope        machine;
            ProjectScope        other;
            uint64_t            now     = 1000;
            int                 allowed = 0;



            demo.kind    = ProjectScopeKind::HostFile;
            demo.key     = "demo";
            machine.kind = ProjectScopeKind::Machine;
            machine.key  = "Apple //e Enhanced";
            other.kind   = ProjectScopeKind::HostFile;
            other.key    = "other";

            for (int i = 0; i < 20; i++, now += 16)
            {
                allowed += guard.TryAllow ((i % 2 == 0) ? machine : demo, now) ? 1 : 0;
            }

            Assert::AreEqual ((int) ProjectSwitchGuard::kMaxSwitches, allowed, L"a few switches, then none");
            Assert::IsTrue   (guard.IsHeld());
            Assert::IsFalse  (guard.TryAllow (demo, now + 10 * ProjectSwitchGuard::kWindowMs), L"paused however long it lasts");
            Assert::IsTrue   (guard.TryAllow (other, now), L"a new debug file ends the pause");
            Assert::IsFalse  (guard.IsHeld());
            Assert::IsTrue   (guard.TryAllow (demo, now + 1), L"and the old scopes switch again");
        }

        //  A known member of the wrong type makes the text no project, so
        //  the store sets the file aside and a save never replaces it.
        TEST_METHOD (AMemberOfTheWrongTypeMakesTheTextNoProject)
        {
            DebugProject  damaged;
            std::string   why;



            Assert::IsFalse (DebugProject::TryParse (R"({"format":"casso-debug-project","version":2,"items":{"breakpoints":"BP 300"}})", L"C:\\Work", damaged, why));
            Assert::IsTrue  (why.find ("breakpoints") != std::string::npos, TextEncoding::NarrowToWide (why).c_str());
        }


        //  A project from before the levels is not read.
        TEST_METHOD (AProjectFromAnEarlierVersionIsNotRead)
        {
            DebugProject  project;
            std::string   why;



            Assert::IsFalse (DebugProject::TryParse (R"({"format":"casso-debug-project","version":1,"breakpoints":["BP 300"]})", L"C:\\Work", project, why));
            Assert::IsTrue  (why.find ("earlier version") != std::string::npos, TextEncoding::NarrowToWide (why).c_str());
        }





        //  Breakpoints with a name and a disabled one, a watch, a zero-page
        //  pointer, a bookmark, a data block, a step filter and a symbol file
        //  set in one session are all there in the next, through the JSON.
        TEST_METHOD (WhatOneSessionSetsComesBackInAnother)
        {
            std::unique_ptr<SessionRig>    firstRig  = std::make_unique<SessionRig>();
            std::unique_ptr<SessionRig>    secondRig = std::make_unique<SessionRig>();
            SessionRig                   & first     = *firstRig;
            SessionRig                   & second    = *secondRig;
            DebugProject                   project;
            DebugProject                   read;
            std::string                    error;
            std::vector<std::string>       failures;



            first.rig.files.WriteAllText (L"C:\\Work\\prog.sym", "0900 PRINTIT\n");
            second.rig.files.WriteAllText (L"C:\\Work\\prog.sym", "0900 PRINTIT\n");

            first.rig.RunOk ("SYMUSER LOAD prog.sym");
            first.rig.RunOk ("BP PRINTIT");
            first.rig.RunOk ("BPM 400:40F");
            first.rig.RunOk ("BPBASIC 100");
            first.rig.RunOk ("BPNAME 0 \"Print it\"");
            first.rig.RunOk ("BPD 1");
            first.rig.RunOk ("WA 300");
            first.rig.RunOk ("ZP0 6");
            first.rig.RunOk ("BMA 800");
            first.rig.RunOk ("DB TABLE = 1000:100F");
            first.rig.RunOk ("SKIP 0A00.0A20");

            Capture (project, first.rig.session);

            Assert::IsTrue (DebugProject::TryParse (project.ToJson (L"C:\\Work"), L"C:\\Work", read, error), TextEncoding::NarrowToWide (error).c_str());
            Apply (read, second.rig.session, failures);

            Assert::IsTrue   (failures.empty(), failures.empty() ? L"" : TextEncoding::NarrowToWide (failures.front()).c_str());
            Assert::AreEqual (List (first, "BPL"),  List (second, "BPL"));
            Assert::AreEqual (List (first, "WL"),   List (second, "WL"));
            Assert::AreEqual (List (first, "ZPL"),  List (second, "ZPL"));
            Assert::AreEqual (List (first, "BML"),  List (second, "BML"));
            Assert::AreEqual (List (first, "DB"),   List (second, "DB"));
            Assert::AreEqual (List (first, "SKIP"), List (second, "SKIP"));
            Assert::IsTrue   (List (second, "BPL").find ("\"Print it\"") != std::string::npos);
            Assert::IsTrue   (List (second, "BPL").find ("BASIC line 100") != std::string::npos);
            Assert::IsTrue   (List (second, "WL").find ("0300") != std::string::npos);
            Assert::IsTrue   (List (second, "DB").find ("TABLE") != std::string::npos);
            Assert::IsTrue   (List (second, "SKIP").find ("0A00") != std::string::npos);
            Assert::AreEqual ((size_t) 1, second.rig.session.GetFiles().GetSymbolLoads().size());
        }

        //  A load replaces its table, so the session has one load a table
        //  and a project replays only a table's last file. A project from
        //  before listed every file the table had been loaded from, BASIC
        //  programs among them; its BASIC programs are passed over.
        TEST_METHOD (OnlyATablesLastSymbolFileIsLoadedAgain)
        {
            std::unique_ptr<SessionRig>    firstRig  = std::make_unique<SessionRig>();   // heap: two rigs overflow the frame (C6262)
            std::unique_ptr<SessionRig>    secondRig = std::make_unique<SessionRig>();
            SessionRig                   & first     = *firstRig;
            SessionRig                   & second    = *secondRig;
            DebugProject                   project;
            std::vector<std::string>       failures;
            Word                           address   = 0;



            first.rig.files.WriteAllText (L"C:\\Work\\one.sym", "0900 FIRST\n");
            first.rig.files.WriteAllText (L"C:\\Work\\two.sym", "0A00 SECOND\n");
            first.rig.RunOk ("SYMUSER LOAD one.sym");
            first.rig.RunOk ("SYMUSER LOAD two.sym");
            Assert::AreEqual ((size_t) 1, first.rig.session.GetFiles().GetSymbolLoads().size(), L"the second load replaced the first");

            second.rig.files.WriteAllText (L"C:\\Work\\one.sym",  "0900 FIRST\n");
            second.rig.files.WriteAllText (L"C:\\Work\\game.bas", "10 HOME\n20 VTAB 5\n30 END\n");
            project.symbolFiles = { { SymbolTableId::User, L"C:\\Work\\one.sym", 0 }, { SymbolTableId::User, L"C:\\Work\\game.bas", 0 } };
            Apply (project, second.rig.session, failures);

            Assert::IsTrue  (failures.empty(), failures.empty() ? L"" : TextEncoding::NarrowToWide (failures.front()).c_str());
            Assert::IsTrue  (second.rig.session.GetSymbols().TryResolveIn (SymbolTableId::User, "FIRST", address), L"the table's last symbol file");
            Assert::IsFalse (second.rig.session.GetSymbols().TryResolveIn (SymbolTableId::User, "HOME", address), L"not the BASIC program");
        }


        //  A symbol the user added comes back in the next session, ahead of a
        //  breakpoint set by its name; one removed, or in a table cleared,
        //  does not.
        TEST_METHOD (ASymbolTheUserAddedComesBack)
        {
            std::unique_ptr<SessionRig>    firstRig  = std::make_unique<SessionRig>();
            std::unique_ptr<SessionRig>    secondRig = std::make_unique<SessionRig>();
            SessionRig                   & first     = *firstRig;
            SessionRig                   & second    = *secondRig;
            DebugProject                   project;
            DebugProject                   read;
            std::string                    error;
            std::vector<std::string>       failures;
            Word                           address   = 0;



            first.rig.RunOk ("SYMUSER DRAWLINE = 6000");
            first.rig.RunOk ("SYMUSER2 GONE = 6100");
            first.rig.RunOk ("SYMUSER2 CLEAR");
            first.rig.RunOk ("SYMUSER LATER = 6200");
            first.rig.RunOk ("SYMUSER ! LATER");
            first.rig.RunOk ("BP DRAWLINE");

            Capture (project, first.rig.session);

            Assert::IsTrue (DebugProject::TryParse (project.ToJson (L"C:\\Work"), L"C:\\Work", read, error), TextEncoding::NarrowToWide (error).c_str());
            Apply (read, second.rig.session, failures);

            Assert::IsTrue   (failures.empty(), failures.empty() ? L"" : TextEncoding::NarrowToWide (failures.front()).c_str());
            Assert::IsTrue   (second.rig.session.TryResolveSymbol ("DRAWLINE", address), L"the symbol is back");
            Assert::AreEqual ((Word) 0x6000, address);
            Assert::IsFalse  (second.rig.session.TryResolveSymbol ("GONE", address),  L"its table was cleared");
            Assert::IsFalse  (second.rig.session.TryResolveSymbol ("LATER", address), L"it was removed");
            Assert::AreEqual (List (first, "BPL"), List (second, "BPL"), L"the breakpoint set by its name with it");
        }

        //  A project saved with the same breakpoint twice restores it once,
        //  and the second is no failure.
        TEST_METHOD (ASavedDuplicateBreakpointRestoresOnce)
        {
            std::unique_ptr<SessionRig>    rigHeap  = std::make_unique<SessionRig>();
            SessionRig                   & session  = *rigHeap;
            DebugProject                   project;
            std::vector<std::string>       failures;



            project.breakpoints = { { 0, "BP C283" }, { 1, "BP C283" } };
            Apply (project, session.rig.session, failures);

            Assert::IsTrue   (failures.empty(), failures.empty() ? L"" : TextEncoding::NarrowToWide (failures.front()).c_str());
            Assert::AreEqual ((size_t) 1, session.rig.session.GetBreakpoints().GetAll().size());
        }

        //  A breakpoint that can't be set, as one on a symbol no longer defined,
        //  doesn't change the others' numbers and states.
        TEST_METHOD (ABreakpointThatFailsLeavesTheOthers)
        {
            std::unique_ptr<SessionRig>    rigHeap  = std::make_unique<SessionRig>();
            SessionRig                   & session  = *rigHeap;
            DebugProject                   project;
            std::vector<std::string>       failures;
            BreakpointListData             list;



            project.breakpoints = { { 0, "BP NOSUCHLABEL" }, { 1, "BP 0400" }, { 2, "BP 0500", false, false, true, "five" } };
            Apply (project, session.rig.session, failures);

            BreakpointHandlers::ListAll (session.rig.session, list);

            Assert::AreEqual ((size_t) 1, failures.size(), L"the one that can't be set");
            Assert::AreEqual ((size_t) 2, list.breakpoints.size());
            Assert::AreEqual (1, list.breakpoints[0].id);
            Assert::IsTrue   (list.breakpoints[0].enabled);
            Assert::AreEqual (2, list.breakpoints[1].id);
            Assert::IsFalse  (list.breakpoints[1].enabled);
            Assert::AreEqual (std::string ("five"), list.breakpoints[1].name);
        }


        //  A logging breakpoint's message and its running on come back with
        //  the project, through its JSON.
        TEST_METHOD (ABreakpointsLogComesBackWithTheProject)
        {
            std::unique_ptr<SessionRig>    firstRig  = std::make_unique<SessionRig>();
            std::unique_ptr<SessionRig>    secondRig = std::make_unique<SessionRig>();
            SessionRig                   & first     = *firstRig;
            SessionRig                   & second    = *secondRig;
            DebugProject                   project;
            DebugProject                   read;
            std::string                    error;
            std::vector<std::string>       failures;
            BreakpointListData             list;



            first.rig.RunOk ("BP 0300");
            first.rig.RunOk (std::format ("BPLOG {} GO \"A={{A}}\"", first.rig.session.GetBreakpoints().GetAll().at (0).id));

            Capture (project, first.rig.session, &first.handlers.GetExecution());

            Assert::IsTrue (DebugProject::TryParse (project.ToJson (L"C:\\Work"), L"C:\\Work", read, error), TextEncoding::NarrowToWide (error).c_str());
            Apply (read, second.rig.session, failures);

            BreakpointHandlers::ListAll (second.rig.session, list);

            Assert::AreEqual ((size_t) 1, list.breakpoints.size());
            Assert::AreEqual (std::string ("A={A}"), list.breakpoints[0].log);
            Assert::IsFalse  (list.breakpoints[0].stops, L"GO runs on");
        }

        //  A breakpoint's group comes back with the project, and a project
        //  with no groups loads with none.
        TEST_METHOD (ABreakpointsGroupComesBack)
        {
            std::unique_ptr<SessionRig>    firstRig  = std::make_unique<SessionRig>();
            std::unique_ptr<SessionRig>    secondRig = std::make_unique<SessionRig>();
            SessionRig                   & first     = *firstRig;
            SessionRig                   & second    = *secondRig;
            DebugProject                   project;
            DebugProject                   read;
            std::string                    error;
            std::vector<std::string>       failures;
            BreakpointListData             list;



            first.rig.RunOk ("BP 0300");
            first.rig.RunOk (std::format ("BPGROUP Loop {}", first.rig.session.GetBreakpoints().GetAll().at (0).id));

            Capture (project, first.rig.session, &first.handlers.GetExecution());

            Assert::IsTrue (DebugProject::TryParse (project.ToJson (L"C:\\Work"), L"C:\\Work", read, error), TextEncoding::NarrowToWide (error).c_str());
            Apply (read, second.rig.session, failures);

            BreakpointHandlers::ListAll (second.rig.session, list);

            Assert::AreEqual ((size_t) 1, list.breakpoints.size());
            Assert::AreEqual (std::string ("Loop"), list.breakpoints[0].group);

            read.breakpoints[0].group.clear();
            Assert::IsTrue (DebugProject::TryParse (read.ToJson (L"C:\\Work"), L"C:\\Work", project, error), L"a project with no groups");
            Assert::IsTrue (project.breakpoints[0].group.empty());
        }

        //  The session's other state comes back too: a symbol table turned
        //  off, the CD directory, the stopwatch, the profiler, the command
        //  mode and the trip count's mark; and the window's states by name.
        TEST_METHOD (TheSessionsSettingsAndTheWindowsStatesComeBack)
        {
            std::unique_ptr<SessionRig>    firstRig  = std::make_unique<SessionRig>();
            std::unique_ptr<SessionRig>    secondRig = std::make_unique<SessionRig>();
            SessionRig                   & first     = *firstRig;
            SessionRig                   & second    = *secondRig;
            DebugProject                   project;
            DebugProject                   read;
            std::string                    error;
            std::vector<std::string>       failures;



            first.rig.RunOk ("SYMDOS33 OFF");
            first.rig.RunOk ("CD \"C:\\Work\"");
            first.rig.RunOk ("STOPWATCH 300 310");
            first.rig.RunOk ("PROFILE ON");
            first.rig.session.SetCycleMarker (1234);
            first.rig.RunOk ("MODE MONITOR");

            Capture (project, first.rig.session, &first.handlers.GetExecution());
            project.windowStrings = { { "console", "BP 300\nG\n" }, { "heatMapOptions", "reads" } };

            Assert::IsTrue (DebugProject::TryParse (project.ToJson (L"C:\\Work"), L"C:\\Work", read, error), TextEncoding::NarrowToWide (error).c_str());
            Apply (read, second.rig.session, failures);

            Assert::IsTrue   (failures.empty(), failures.empty() ? L"" : TextEncoding::NarrowToWide (failures.front()).c_str());
            Assert::IsFalse  (second.rig.session.GetSymbols().IsEnabled (SymbolTableId::Dos33), L"the table stays off");
            Assert::IsTrue   (second.rig.session.GetSymbols().IsEnabled (SymbolTableId::Main));
            Assert::IsTrue   (second.rig.session.GetHostFiles().GetCurrentDirectory() == L"C:\\Work");
            Assert::IsTrue   (second.rig.session.GetMode() == CommandMode::Monitor);
            Assert::AreEqual ((uint64_t) 1234, second.rig.session.GetCycleMarker());
            Assert::IsTrue   (std::ranges::find (read.settings, std::string ("STOPWATCH 0300 0310")) != read.settings.end());
            Assert::IsTrue   (std::ranges::find (read.settings, std::string ("PROFILE ON")) != read.settings.end());
            Assert::IsTrue   (read.windowStrings == project.windowStrings, L"the window's states through the JSON");
        }

        //  The window's layout is the window's: a project doesn't write it,
        //  and one saved with it loads without it.
        TEST_METHOD (TheLayoutIsNeitherSavedNorRestored)
        {
            DebugProject  project;
            DebugProject  read;
            DebugProject  older;
            std::string   error;
            std::string   text;
            std::string   olderText = "{\"format\":\"casso-debug-project\",\"settings\":{\"window\":{\"layout\":\"split\",\"openViews\":\"panel=mmu\",\"closedPanes\":\"watches\","
                                      "\"focusedPane\":\"mmu\",\"commandBarDock\":\"left\",\"timelineDock\":\"bottom\",\"console\":\"G\"}}}";



            project.windowStrings = { { "console", "G" }, { "focusedPane", "mmu" }, { "closedPanes", "watches" } };
            text = project.ToJson (L"C:\\Work");

            Assert::IsTrue (text.find ("focusedPane") == std::string::npos, TextEncoding::NarrowToWide (text).c_str());
            Assert::IsTrue (text.find ("closedPanes") == std::string::npos, TextEncoding::NarrowToWide (text).c_str());
            Assert::IsTrue (DebugProject::TryParse (text, L"C:\\Work", read, error), TextEncoding::NarrowToWide (error).c_str());
            Assert::IsTrue (read.windowStrings == std::map<std::string, std::string> { { "console", "G" } }, L"only the console's text is read back");

            Assert::IsTrue (DebugProject::TryParse (olderText, L"C:\\Work", older, error), TextEncoding::NarrowToWide (error).c_str());
            Assert::IsTrue (older.windowStrings == std::map<std::string, std::string> { { "console", "G" } }, L"an older project's layout is left out");
        }

        //  Every breakpoint, watchpoint, watch and bookmark comes back under
        //  its own id, gaps and all, and the next one added takes the id it
        //  would have taken in the first session.
        TEST_METHOD (EachItemKeepsItsIdAndTheNextIdIsKept)
        {
            std::unique_ptr<SessionRig>    firstRig  = std::make_unique<SessionRig>();
            std::unique_ptr<SessionRig>    secondRig = std::make_unique<SessionRig>();
            SessionRig                   & first     = *firstRig;
            SessionRig                   & second    = *secondRig;
            DebugProject                   project;
            DebugProject                   read;
            std::string                    error;
            std::vector<std::string>       failures;
            BreakpointListData             list;
            std::vector<int>               ids;



            first.rig.RunOk ("BP 300");
            first.rig.RunOk ("BPM 400");
            first.rig.RunOk ("BP 302");
            first.rig.RunOk ("BPC 0");
            first.rig.RunOk ("WA 300");
            first.rig.RunOk ("WA 301");
            first.rig.RunOk ("WC 0");
            first.rig.RunOk ("BMA 800");
            first.rig.RunOk ("BMA 900");
            first.rig.RunOk ("BMC 0");

            Capture (project, first.rig.session);

            Assert::IsTrue (DebugProject::TryParse (project.ToJson (L"C:\\Work"), L"C:\\Work", read, error), TextEncoding::NarrowToWide (error).c_str());
            Apply (read, second.rig.session, failures);
            Assert::IsTrue (failures.empty(), failures.empty() ? L"" : TextEncoding::NarrowToWide (failures.front()).c_str());

            BreakpointHandlers::ListAll (second.rig.session, list);

            for (const BreakpointInfo & each : list.breakpoints)
            {
                ids.push_back (each.id);
            }

            Assert::IsTrue   ((std::vector<int> { 1, 2 }) == ids, L"the watchpoint and the breakpoint are ids 1 and 2");
            Assert::AreEqual (1, second.rig.session.GetWatches().GetAll()[0].id, L"the watch is id 1");
            Assert::AreEqual (1, second.rig.session.GetBookmarks().GetAll()[0].id, L"the bookmark is id 1");

            Assert::IsTrue   (second.rig.RunOk ("BP 500").text.front().find ("3") != std::string::npos, L"the next breakpoint is 3");
            Assert::AreEqual (2, second.rig.session.GetWatches().Add (0x0302), L"the next watch is 2");
        }



        //  TF ON and TF OFF can run again with nothing changed, as a debug
        //  project runs them when it opens.
        TEST_METHOD (TfOnAndOffCanRunAgain)
        {
            SessionRig  rig;
            Reply       reply;



            rig.rig.RunOk ("TF ON \"trace.txt\"");
            reply = rig.rig.RunOk ("TF ON \"trace.txt\"");
            Assert::IsTrue   (reply.text.front().find ("Trace on") != std::string::npos, L"on, not turned off");
            Assert::AreEqual (std::string ("TF ON \"trace.txt\""), rig.handlers.GetExecution().MakeScript().back());

            rig.rig.RunOk ("TF OFF");
            reply = rig.rig.RunOk ("TF OFF");
            Assert::IsTrue   (reply.text.front().find ("Trace off") != std::string::npos);
            Assert::AreEqual (std::string ("TF OFF"), rig.handlers.GetExecution().MakeScript().back());
        }

        //  A symbol file beside or below the project's file is written
        //  relative to it, so the project moves with its program; one
        //  elsewhere is written whole.
        TEST_METHOD (APathInsideTheProjectsFolderIsRelative)
        {
            DebugProject  project;
            DebugProject  read;
            std::string   json;
            std::string   error;



            project.symbolFiles = { { SymbolTableId::User, L"C:\\Work\\Prog\\build\\prog.dbg", 0x0800 },
                                    { SymbolTableId::User2, L"D:\\Shared\\rom.sym", 0 } };
            project.breakpointUndo = "2|1:0||";

            json = project.ToJson (L"C:\\Work\\Prog");

            Assert::IsTrue (json.find ("\"build\\\\prog.dbg\"") != std::string::npos, TextEncoding::NarrowToWide (json).c_str());
            Assert::IsTrue (json.find ("\"D:\\\\Shared\\\\rom.sym\"") != std::string::npos, TextEncoding::NarrowToWide (json).c_str());

            Assert::IsTrue (DebugProject::TryParse (json, L"E:\\Moved", read, error));
            Assert::AreEqual (std::wstring (L"E:\\Moved\\build\\prog.dbg"), read.symbolFiles[0].path, L"moved with the project");
            Assert::AreEqual (std::wstring (L"D:\\Shared\\rom.sym"),        read.symbolFiles[1].path);
            Assert::AreEqual (0x0800, read.symbolFiles[0].offset);
            Assert::AreEqual (std::string ("2|1:0||"), read.breakpointUndo);
        }

        //  The scope's automatic file; a save under a name writes that file
        //  and points the automatic one at it, so the scope opens it.
        TEST_METHOD (TheStoreOpensSavesAndFollowsANamedProject)
        {
            InMemoryFileSystem         files;
            DebugProjectStore          store (files, L"C:\\Data\\DebugProjects");
            ProjectScope               scope   = ProjectScope::GetLevels ("Apple //e", { "C:\\Disks\\Game.dsk" })[1];
            DebugProject               project;
            DebugProject               again;
            std::vector<std::string>   notices;



            AssertSucceeded (store.Open (scope, project, notices), L"store.Open");
            Assert::IsTrue (project.isAutomatic && project.breakpoints.empty() && notices.empty(), L"a new scope opens empty");
            Assert::AreEqual (store.GetAutomaticPath (scope), project.filePath);

            project.breakpoints     = { { 0, "BP 0300" } };
            project.startupCommands = { { "ECHO ready", CommandMode::AppleWin }, { "r", CommandMode::WinDbg } };
            AssertSucceeded (store.Save (project), L"store.Save");
            AssertSucceeded (store.Open (scope, again, notices), L"store.Open");
            Assert::IsTrue (again.breakpoints == project.breakpoints && again.startupCommands == project.startupCommands);

            AssertSucceeded (store.SaveAs (project, L"C:\\Work\\game.cassoproj"), L"store.SaveAs");
            Assert::IsFalse (project.isAutomatic);
            Assert::IsTrue  (files.Exists (L"C:\\Work\\game.cassoproj"));

            AssertSucceeded (store.Open (scope, again, notices), L"store.Open");
            Assert::IsFalse (again.isAutomatic, L"the automatic file points at the chosen one");
            Assert::AreEqual (std::wstring (L"C:\\Work\\game.cassoproj"), again.filePath);

            files.Delete (L"C:\\Work\\game.cassoproj");
            AssertSucceeded (store.Open (scope, again, notices), L"store.Open");
            Assert::IsTrue (again.isAutomatic && again.breakpoints.empty());
            Assert::AreEqual ((size_t) 1, notices.size(), L"the chosen file has gone");
        }

        //  A save under the automatic file's path writes the project
        //  there and no redirect over it, and opening a redirect file opens
        //  the project it points at, not an empty one.
        TEST_METHOD (TheAutomaticPathIsNeverARedirectToItself)
        {
            InMemoryFileSystem         files;
            DebugProjectStore          store (files, L"C:\\Data\\DebugProjects");
            ProjectScope               scope   = ProjectScope::GetLevels ("Apple //e", { "C:\\Disks\\Game.dsk" })[1];
            DebugProject               project;
            DebugProject               again;
            std::vector<std::string>   notices;



            AssertSucceeded (store.Open (scope, project, notices), L"store.Open");

            project.breakpoints = { { 0, "BP 0300" } };
            AssertSucceeded (store.SaveAs (project, store.GetAutomaticPath (scope)), L"store.SaveAs");
            AssertSucceeded (store.Open (scope, again, notices), L"store.Open");
            Assert::IsTrue (again.breakpoints == project.breakpoints, L"the project, not a redirect to itself");

            AssertSucceeded (store.SaveAs (project, L"C:\\Work\\game.cassoproj"), L"store.SaveAs");
            AssertSucceeded (store.OpenFile (store.GetAutomaticPath (scope), again, notices), L"store.OpenFile");
            Assert::IsTrue   (again.breakpoints == project.breakpoints, L"the redirect's project");
            Assert::AreEqual (std::wstring (L"C:\\Work\\game.cassoproj"), again.filePath);
        }

        //  A file that is not a project is copied aside under a dated name,
        //  never deleted, and an empty project opens with a notice.
        TEST_METHOD (AnUnreadableFileIsCopiedAside)
        {
            InMemoryFileSystem         files;
            DebugProjectStore          store (files, L"C:\\Data\\DebugProjects", [] { return std::string ("20261015-013000"); });
            ProjectScope               scope = ProjectScope::GetLevels ("Apple //e", {})[0];
            DebugProject               project;
            std::vector<std::string>   notices;



            files.WriteAllText (store.GetAutomaticPath (scope), "{ this is not");

            AssertSucceeded (store.Open (scope, project, notices), L"store.Open");
            Assert::IsTrue   (project.breakpoints.empty());
            Assert::AreEqual ((size_t) 1, notices.size());
            Assert::IsTrue   (files.Exists (store.GetAutomaticPath (scope) + L".unreadable-20261015-013000"));
            Assert::AreEqual (std::string ("{ this is not"), files.PeekContent (store.GetAutomaticPath (scope) + L".unreadable-20261015-013000"));
        }



        //  A project file another program has open cannot be read for now,
        //  which is not the same as not being a project: no copy is made,
        //  and the empty project that opens is never saved over it.
        TEST_METHOD (AFileThatCannotBeReadIsNotSavedOver)
        {
            InMemoryFileSystem         files;
            DebugProjectStore          store (files, L"C:\\Data\\DebugProjects", [] { return std::string ("20261015-013000"); });
            ProjectScope               scope = ProjectScope::GetLevels ("Apple //e", {})[0];
            DebugProject               project;
            std::vector<std::string>   notices;
            std::wstring               path  = store.GetAutomaticPath (scope);
            HRESULT                    hr    = S_OK;



            files.WriteAllText (path, "the user's project");
            files.SetReadError (path, HRESULT_FROM_WIN32 (ERROR_SHARING_VIOLATION));

            AssertSucceeded (store.Open (scope, project, notices), L"store.Open");
            Assert::AreEqual ((size_t) 1, notices.size());
            Assert::IsFalse  (files.Exists (path + L".unreadable-20261015-013000"), L"nothing was read to copy");
            hr = store.Save (project);
            Assert::IsTrue   (FAILED (hr), L"the save is refused");
            Assert::AreEqual (std::string ("the user's project"), files.PeekContent (path));
        }

        TEST_METHOD (ASaveWaitsTwoSecondsPastTheLastChange)
        {
            InMemoryFileSystem  files;
            DebugProjectStore   store (files, L"C:\\Data");



            Assert::IsFalse (store.IsSaveDue (10'000));

            store.MarkChanged (1000);
            store.MarkChanged (1500);
            Assert::IsFalse (store.IsSaveDue (3499), L"each change starts the wait again");
            Assert::IsTrue  (store.IsSaveDue (3500));

            store.ClearChanged();
            Assert::IsFalse (store.IsSaveDue (9000));
        }

        //  The machine's level, then the disk's and the program's when there is
        //  one, each with a separate file; a disk is the same on any machine
        //  and in any case.
        TEST_METHOD (TheLevelsAreTheMachinesTheDisksAndThePrograms)
        {
            ProgramStarts              starts;
            std::vector<ProjectScope>  levels;
            std::vector<ProjectScope>  other;



            Assert::AreEqual ((size_t) 1, ProjectScope::GetLevels ("Apple //e", starts).size(), L"nothing booted");

            starts.bootDisk    = "C:\\Disks\\Game.dsk";
            starts.program     = ProgramStarts::Program::DiskFile;
            starts.programPath = "C:\\Disks\\Game.dsk";
            starts.programFile = "TOOLS/EDIT.SYSTEM";
            levels             = ProjectScope::GetLevels ("Apple //e", starts);

            starts.bootDisk = "c:\\disks\\GAME.dsk";
            other           = ProjectScope::GetLevels ("Apple //c", starts);

            Assert::AreEqual    ((size_t) 3, levels.size());
            Assert::IsTrue      (levels[0].GetLevel() == ProjectLevel::Machine && levels[1].GetLevel() == ProjectLevel::Disk && levels[2].GetLevel() == ProjectLevel::Program);
            Assert::AreEqual    (std::string ("Game.dsk"),    levels[1].label);
            Assert::AreEqual    (std::string ("EDIT.SYSTEM"), levels[2].label);
            Assert::AreNotEqual (levels[1].GetFileName(), levels[2].GetFileName());
            Assert::AreNotEqual (levels[0].GetFileName(), other[0].GetFileName(), L"two machine types");
            Assert::AreEqual    (levels[1].GetFileName(), other[1].GetFileName(), L"one disk on both");

            starts.program     = ProgramStarts::Program::HostFile;
            starts.programPath = "C:\\Work\\prog.bin";
            Assert::IsTrue   (ProjectScope::GetLevels ("Apple //e", starts)[2].kind == ProjectScopeKind::HostFile);
            Assert::AreEqual (std::string ("prog.bin"), ProjectScope::GetLevels ("Apple //e", starts)[2].label);
        }





        //  An item gets the level new items go to, a breakpoint in ROM the
        //  machine's, and one on a symbol the level of the symbol's file.
        TEST_METHOD (EachNewItemGetsItsLevel)
        {
            std::unique_ptr<SessionRig>    rigHeap = std::make_unique<SessionRig>();
            DebugSession                 & session = rigHeap->rig.session;



            rigHeap->rig.files.WriteAllText (L"C:\\Work\\disk.sym", "0900 PRINTIT\n");

            session.GetLevels().SetInnermost (ProjectLevel::Disk);
            rigHeap->rig.RunOk ("SYMUSER LOAD disk.sym");
            session.GetLevels().SetInnermost (ProjectLevel::Program);

            rigHeap->rig.RunOk ("BP 0300");
            rigHeap->rig.RunOk ("BP FDED");
            rigHeap->rig.RunOk ("BP PRINTIT");
            rigHeap->rig.RunOk ("BPM 400");
            rigHeap->rig.RunOk ("WA 300");
            session.GetLevels().SetNewItemLevel (ProjectLevel::Machine);
            rigHeap->rig.RunOk ("BMA 800");
            rigHeap->rig.RunOk ("SKIP 0A00.0A20");

            Assert::IsTrue (session.GetBreakpoints().GetAll()[0].level == ProjectLevel::Program);
            Assert::IsTrue (session.GetBreakpoints().GetAll()[1].level == ProjectLevel::Machine, L"in ROM");
            Assert::IsTrue (session.GetBreakpoints().GetAll()[2].level == ProjectLevel::Disk,    L"on the disk's symbol");
            Assert::IsTrue (session.GetWatchpoints().GetAll()[0].level == ProjectLevel::Program);
            Assert::IsTrue (session.GetWatches().GetAll()[0].level     == ProjectLevel::Program);
            Assert::IsTrue (session.GetBookmarks().GetAll()[0].level   == ProjectLevel::Machine);
            Assert::IsTrue (session.GetStepFilter().GetEntries()[0].level == ProjectLevel::Machine);
        }





        //  A level opens over the ones outside it: an outer item with a number
        //  the inner one saved takes the next free one, a pointer a free slot.
        //  Only its items are removed with it.
        TEST_METHOD (ALevelOpensOverTheOuterOnesAndIsRemoved)
        {
            std::unique_ptr<SessionRig>    rigHeap = std::make_unique<SessionRig>();
            DebugSession                 & session = rigHeap->rig.session;
            DebugProject                   program;
            std::vector<std::string>       failures;
            Breakpoint                     found;
            WatchItem                      item;



            rigHeap->rig.RunOk ("BP 0300");
            rigHeap->rig.RunOk ("WA 300");
            rigHeap->rig.RunOk ("ZP0 6");

            program.scope.kind  = ProjectScopeKind::HostFile;
            program.breakpoints = { { 0, "BP 0300" }, { 4, "BP 0500" } };
            program.watches     = { { 0, "WA 0400" } };
            program.pointers    = { { 0, "ZP0 0008" } };
            program.stepFilters = { "SKIP 0A00.0A20" };
            program.dataBlocks  = { "DB 1000:100F" };
            program.ApplyItems (session, failures);

            Assert::IsTrue   (failures.empty(), failures.empty() ? L"" : TextEncoding::NarrowToWide (failures.front()).c_str());
            Assert::AreEqual ((size_t) 3, session.GetBreakpoints().GetAll().size(), L"$0300 at both levels");
            Assert::IsTrue   (session.GetBreakpoints().TryFind (0, found) && found.level == ProjectLevel::Program);
            Assert::IsTrue   (session.GetBreakpoints().TryFind (5, found) && found.level == ProjectLevel::Machine, L"the machine's moved past the program's");
            Assert::IsTrue   (session.GetWatches().TryFind (0, item)  && item.address == 0x0400);
            Assert::IsTrue   (session.GetZeroPage().TryFind (0, item) && item.address == 8);
            Assert::IsTrue   (session.GetZeroPage().TryFind (1, item) && item.address == 6, L"the machine's pointer has a free slot");

            program.CaptureItems (session);
            Assert::AreEqual ((size_t) 2, program.breakpoints.size(), L"the program's alone");
            Assert::AreEqual ((size_t) 1, program.pointers.size());

            DebugProject::RemoveItems (session, ProjectLevel::Program, failures);
            Assert::AreEqual ((size_t) 1, session.GetBreakpoints().GetAll().size());
            Assert::AreEqual ((size_t) 1, session.GetWatches().GetAll().size());
            Assert::AreEqual ((size_t) 1, session.GetZeroPage().GetAll().size());
            Assert::IsTrue   (session.GetStepFilter().GetEntries().empty() && session.GetDataBlocks().GetAll().empty());
        }





        //  A table with the program's symbol file has the disk's again once the
        //  program's level is removed, with the symbols added to the table.
        TEST_METHOD (ATableHasTheOuterLevelsFileAgain)
        {
            std::unique_ptr<SessionRig>    rigHeap = std::make_unique<SessionRig>();
            DebugSession                 & session = rigHeap->rig.session;
            std::vector<std::string>       failures;
            Word                           address = 0;



            rigHeap->rig.files.WriteAllText (L"C:\\Work\\disk.sym", "0900 OUTER\n");
            rigHeap->rig.files.WriteAllText (L"C:\\Work\\prog.sym", "0A00 INNER\n");

            session.GetLevels().SetInnermost (ProjectLevel::Disk);
            rigHeap->rig.RunOk ("SYMUSER LOAD disk.sym");
            rigHeap->rig.RunOk ("SYMUSER ADDED = 0B00");
            session.GetLevels().SetInnermost (ProjectLevel::Program);
            rigHeap->rig.RunOk ("SYMUSER LOAD prog.sym");

            Assert::AreEqual ((size_t) 2, session.GetFiles().GetSymbolLoads().size(), L"each level's file");

            DebugProject::RemoveItems (session, ProjectLevel::Program, failures);

            Assert::IsTrue  (session.GetSymbols().TryResolveIn (SymbolTableId::User, "OUTER", address));
            Assert::IsTrue  (session.GetSymbols().TryResolveIn (SymbolTableId::User, "ADDED", address));
            Assert::IsFalse (session.GetSymbols().TryResolveIn (SymbolTableId::User, "INNER", address));
        }





        //  A file that isn't there is one failure, and stays in the project.
        TEST_METHOD (AMissingSymbolFileStaysInTheProject)
        {
            std::unique_ptr<SessionRig>    rigHeap = std::make_unique<SessionRig>();
            DebugProject                   project;
            std::vector<std::string>       failures;



            project.symbolFiles = { { SymbolTableId::User, L"C:\\Work\\gone.sym", 0 } };
            project.ApplyItems (rigHeap->rig.session, failures);
            Assert::AreEqual ((size_t) 1, failures.size());

            project.CaptureItems (rigHeap->rig.session);
            Assert::AreEqual ((size_t) 1, project.symbolFiles.size());
        }





        //  An inner level's data block covers part of an outer one's, which is
        //  whole again when the inner level ends.
        TEST_METHOD (AnInnerDataBlockCoversAnOuterOne)
        {
            DataBlockTable  table;
            DataBlockEntry  entry;



            table.Add ("OUTER", 0x1000, 0x10FF, DataBlockKind::Bytes, 8, ProjectLevel::Disk);
            table.Add ("INNER", 0x1040, 0x104F, DataBlockKind::Bytes, 8, ProjectLevel::Program);

            Assert::AreEqual ((size_t) 3, table.GetAll().size());
            Assert::IsTrue   (table.TryFindAt (0x1048, entry) && entry.name == "INNER");

            table.ClearLevel (ProjectLevel::Program);
            Assert::AreEqual ((size_t) 1, table.GetAll().size());
            Assert::AreEqual ((Word) 0x10FF, table.GetAll()[0].last);
        }    };
}
