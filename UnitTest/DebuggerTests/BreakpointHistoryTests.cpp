#include "Pch.h"
#include "Ui/Debugger/UndoText.h"
#include "Ui/Debugger/BreakpointActions.h"

#include "ControllerRig.h"
#include "Core/TextEncoding.h"
#include "Debugger/Handlers/BreakpointHandlers.h"
#include "Ui/Debugger/DebuggerViewState.h"





using namespace Microsoft::VisualStudio::CppUnitTestFramework;





namespace BreakpointHistoryTests
{
    ////////////////////////////////////////////////////////////////////////////////
    //
    //  HistoryRig
    //
    //  The breakpoints pane's actions, undo and redo run on a real session as
    //  the window's CPU thread runs them, with no window.
    //
    ////////////////////////////////////////////////////////////////////////////////

    class HistoryRig : public ControllerRig
    {
    public:
        std::vector<std::string>  Step (std::vector<DebuggerAction> actions)
        {
            BreakpointStep  step;

            step.actions = std::move (actions);
            return view.GetCommands().ExecuteBreakpointStep (controller.GetSession(), step);
        }

        std::vector<std::string>  Do (BreakpointStep::Kind kind, const std::string & path = std::string())
        {
            BreakpointStep  step;

            step.kind = kind;
            step.path = path;
            return view.GetCommands().ExecuteBreakpointStep (controller.GetSession(), step);
        }

        std::vector<BreakpointInfo>  List()
        {
            BreakpointListData  list;

            BreakpointHandlers::ListAll (controller.GetSession(), list);
            return list.breakpoints;
        }

        bool  CanUndo() { return view.Build (controller.GetSession()).canUndoBreakpoints; }
        bool  CanRedo() { return view.Build (controller.GetSession()).canRedoBreakpoints; }
    };





    ////////////////////////////////////////////////////////////////////////////////
    //
    //  UndoTests
    //
    ////////////////////////////////////////////////////////////////////////////////

    TEST_CLASS (UndoTests)
    {
    public:

        TEST_METHOD (ADeletedBreakpointComesBackWithItsKindRangeConditionStateAndWhenHit)
        {
            HistoryRig      rig;
            BreakpointInfo  before;
            BreakpointInfo  after;



            rig.Run ("BPMW 0400:04FF IF A=41");
            before = rig.List().at (0);
            rig.Run (std::format ("BPCHANGE {} eTs", before.id));
            before = rig.List().at (0);

            rig.Step ({ BreakpointActions::GetClearBreakpoint (before.id, CommandMode::AppleWin) });
            Assert::AreEqual ((size_t) 0, rig.List().size());

            rig.Do (BreakpointStep::Kind::Undo);
            Assert::AreEqual ((size_t) 1, rig.List().size());
            after = rig.List().at (0);

            Assert::AreEqual (BreakpointHandlers::MakeDefinition (before), BreakpointHandlers::MakeDefinition (after));
            Assert::IsFalse  (after.enabled);
            Assert::IsTrue   (after.temporary);
            Assert::IsFalse  (after.stops);

            rig.Do (BreakpointStep::Kind::Redo);
            Assert::AreEqual ((size_t) 0, rig.List().size(), L"redo deletes it again");
        }


        //  A breakpoint added back goes to the level it had, not to the one new
        //  items go to.
        TEST_METHOD (ADeletedBreakpointComesBackInItsLevel)
        {
            HistoryRig          rig;
            ProjectItemLevels & levels = rig.controller.GetSession().GetLevels();



            levels.SetInnermost (ProjectLevel::Disk);
            rig.Run ("BP 300");
            levels.SetInnermost (ProjectLevel::Program);

            rig.Step ({ BreakpointActions::GetClearBreakpoint (rig.List().at (0).id, CommandMode::AppleWin) });
            rig.Do   (BreakpointStep::Kind::Undo);

            Assert::AreEqual ((size_t) 1, rig.List().size());
            Assert::IsTrue   (rig.List().at (0).level == ProjectLevel::Disk);
        }


        //  Grouping two breakpoints is one step: one Undo takes both out of
        //  the group and Redo puts them back; deleting a group is undone with
        //  its breakpoints back in it.
        TEST_METHOD (AGroupActionIsOneStep)
        {
            HistoryRig   rig;
            CommandMode  aw = CommandMode::AppleWin;



            rig.Run ("BP 0300");
            rig.Run ("BP 0310");

            rig.Step ({ BreakpointActions::GetGroupBreakpoints (std::format ("\"Loop\" {},{}", rig.List().at (0).id, rig.List().at (1).id), aw) });
            Assert::AreEqual (std::string ("Loop"), rig.List().at (1).group);
            Assert::AreEqual (std::wstring (L"regroup 2 breakpoints"), rig.view.Build (rig.controller.GetSession()).undoBreakpointsText);

            rig.Do (BreakpointStep::Kind::Undo);
            Assert::IsTrue (rig.List().at (0).group.empty() && rig.List().at (1).group.empty(), L"one undo takes both out");

            rig.Do (BreakpointStep::Kind::Redo);
            Assert::AreEqual (std::string ("Loop"), rig.List().at (0).group);

            rig.Step ({ BreakpointActions::GetGroupBreakpoints ("DELETE \"Loop\"", aw) });
            Assert::AreEqual ((size_t) 0, rig.List().size());

            rig.Do (BreakpointStep::Kind::Undo);
            Assert::AreEqual ((size_t) 2, rig.List().size(), L"both back");
            Assert::AreEqual (std::string ("Loop"), rig.List().at (1).group, L"in the group");
        }


        //  The snapshot has the step Undo and Redo would act on, as their tips
        //  read it.
        TEST_METHOD (UndoAndRedoTextsNameTheStep)
        {
            HistoryRig            rig;
            CommandMode           aw = CommandMode::AppleWin;
            DebuggerViewSnapshot  snapshot;



            rig.Step ({ BreakpointActions::GetDefineBreakpoint (BreakpointDefinition::MakeExecute ("300"), aw) });
            Assert::AreEqual (std::wstring (L"add breakpoint #0"), rig.view.Build (rig.controller.GetSession()).undoBreakpointsText);

            rig.Step ({ BreakpointActions::GetDefineBreakpoint (BreakpointDefinition::MakeExecute ("301"), aw) });
            rig.Step ({ BreakpointActions::GetEnableAllBreakpoints (false, aw) });
            Assert::AreEqual (std::wstring (L"disable 2 breakpoints"), rig.view.Build (rig.controller.GetSession()).undoBreakpointsText);

            rig.Step ({ BreakpointActions::GetClearAllBreakpoints (aw) });
            snapshot = rig.view.Build (rig.controller.GetSession());
            Assert::AreEqual (std::wstring (L"delete 2 breakpoints"), snapshot.undoBreakpointsText);
            Assert::AreEqual (std::wstring(), snapshot.redoBreakpointsText);

            rig.Do (BreakpointStep::Kind::Undo);
            Assert::AreEqual (std::wstring (L"delete 2 breakpoints"), rig.view.Build (rig.controller.GetSession()).redoBreakpointsText);
            Assert::AreEqual (std::wstring (L"Undo delete 2 breakpoints"), UndoText::GetLabel (false, L"delete 2 breakpoints"));
        }



        TEST_METHOD (DisableAllIsOneStep)
        {
            HistoryRig  rig;



            rig.Run ("BP 0300");
            rig.Run ("BP 0302");
            rig.Run ("BPMR 0400");

            rig.Step ({ BreakpointActions::GetEnableAllBreakpoints (false, CommandMode::AppleWin) });
            Assert::IsFalse (rig.List().at (2).enabled);

            rig.Do (BreakpointStep::Kind::Undo);

            for (const BreakpointInfo & info : rig.List())
            {
                Assert::IsTrue (info.enabled);
            }

            Assert::IsFalse (rig.CanUndo(), L"the three were one step");
            Assert::IsTrue  (rig.CanRedo());
        }


        TEST_METHOD (DeleteAllIsOneStepAndUndoingItRestoresEvery)
        {
            HistoryRig  rig;



            rig.Run ("BP 0300");
            rig.Run ("BPMW 0400:0410");
            rig.Step ({ BreakpointActions::GetClearAllBreakpoints (CommandMode::AppleWin) });
            Assert::AreEqual ((size_t) 0, rig.List().size());

            rig.Do (BreakpointStep::Kind::Undo);
            Assert::AreEqual ((size_t) 2, rig.List().size());
        }


        TEST_METHOD (ANewActionClearsRedo)
        {
            HistoryRig  rig;



            rig.Step ({ BreakpointActions::GetDefineBreakpoint (BreakpointDefinition::MakeExecute ("0300"), CommandMode::AppleWin) });
            rig.Do   (BreakpointStep::Kind::Undo);
            Assert::IsTrue (rig.CanRedo());

            rig.Step ({ BreakpointActions::GetDefineBreakpoint (BreakpointDefinition::MakeExecute ("0302"), CommandMode::AppleWin) });
            Assert::IsFalse (rig.CanRedo());
        }


        TEST_METHOD (AnEditIsUndoneToItsOldDefinition)
        {
            HistoryRig  rig;
            int         id = 0;



            rig.Run ("BP 0300");
            id = rig.List().at (0).id;
            rig.Step ({ BreakpointActions::GetEditBreakpoint (id, BreakpointDefinition::MakeExecute ("0302"), CommandMode::AppleWin) });
            rig.Do   (BreakpointStep::Kind::Undo);

            Assert::AreEqual ((Word) 0x0300, rig.List().at (0).address);
            Assert::AreEqual (id,            rig.List().at (0).id);
        }


        TEST_METHOD (AStepOnABreakpointAddedBackFollowsItsNewId)
        {
            HistoryRig  rig;
            int         id = 0;



            rig.Run ("BP 0300");
            id = rig.List().at (0).id;
            rig.Step ({ BreakpointActions::GetClearBreakpoint (id, CommandMode::AppleWin) });
            rig.Do   (BreakpointStep::Kind::Undo);
            id = rig.List().at (0).id;

            rig.Step ({ BreakpointActions::GetEnableBreakpoint (id, false, CommandMode::AppleWin) });
            rig.Do   (BreakpointStep::Kind::Undo);
            Assert::IsTrue (rig.List().at (0).enabled);

            rig.Do   (BreakpointStep::Kind::Undo);
            Assert::AreEqual ((size_t) 1, rig.List().size(), L"undoing the delete's undo is not possible: it is the oldest step");
        }


        //  The console's changes are not the pane's to undo, and an undo
        //  whose breakpoint the console removed leaves the others alone.
        TEST_METHOD (AnUndoWhoseBreakpointTheConsoleRemovedDoesNothing)
        {
            HistoryRig  rig;
            int         id = 0;



            rig.Step ({ BreakpointActions::GetDefineBreakpoint (BreakpointDefinition::MakeExecute ("0300"), CommandMode::AppleWin) });
            id = rig.List().at (0).id;
            rig.Run (std::format ("BPC {}", id));
            rig.Run ("BP 0302");

            rig.Do (BreakpointStep::Kind::Undo);

            Assert::AreEqual ((size_t) 1,      rig.List().size());
            Assert::AreEqual ((Word) 0x0302,   rig.List().at (0).address);
        }


        //  A breakpoint added back takes its old id only while no breakpoint
        //  or watchpoint has it: the two tables share one run of ids.
        TEST_METHOD (ABreakpointAddedBackTakesNoIdAWatchpointHas)
        {
            HistoryRig        rig;
            int               id = 0;
            std::set<int>     ids;



            rig.Step ({ BreakpointActions::GetDefineBreakpoint (BreakpointDefinition::MakeExecute ("0300"), CommandMode::AppleWin) });
            id = rig.List().at (0).id;
            rig.Step ({ BreakpointActions::GetClearBreakpoint (id, CommandMode::AppleWin) });

            rig.Run ("BPC *");
            rig.Run ("BPM 0400");
            Assert::AreEqual (id, rig.List().at (0).id, L"the watchpoint has the breakpoint's old id");

            rig.Do (BreakpointStep::Kind::Undo);

            for (const BreakpointInfo & each : rig.List())
            {
                ids.insert (each.id);
            }

            Assert::AreEqual ((size_t) 2, rig.List().size());
            Assert::AreEqual ((size_t) 2, ids.size(), L"no two share an id");
        }


        //  A redo whose breakpoint the console set again adds no second one.
        TEST_METHOD (ARedoOfABreakpointSetAgainAddsNoDuplicate)
        {
            HistoryRig  rig;
            int         id = 0;



            rig.Step ({ BreakpointActions::GetDefineBreakpoint (BreakpointDefinition::MakeExecute ("0300"), CommandMode::AppleWin) });
            id = rig.List().at (0).id;
            rig.Run (std::format ("BPC {}", id));
            rig.Run ("BP 0300");

            rig.Do (BreakpointStep::Kind::Undo);
            rig.Do (BreakpointStep::Kind::Redo);

            Assert::AreEqual ((size_t) 1, rig.List().size(), L"one BP 0300");
        }


        TEST_METHOD (TheStepEchoesEachLineItRuns)
        {
            HistoryRig                rig;
            std::vector<std::string>  lines;



            lines = rig.Step ({ BreakpointActions::GetDefineBreakpoint (BreakpointDefinition::MakeExecute ("0300"), CommandMode::AppleWin) });
            Assert::IsTrue (std::ranges::find (lines, DebugSession::GetPrompt (CommandMode::AppleWin) + std::string ("BP 0300")) != lines.end());
        }
    };





    ////////////////////////////////////////////////////////////////////////////////
    //
    //  ImportTests
    //
    ////////////////////////////////////////////////////////////////////////////////

    TEST_CLASS (ImportTests)
    {
    public:

        TEST_METHOD (AnExportImportsBackBesideTheBreakpointsAlreadySet)
        {
            HistoryRig                   rig;
            std::vector<BreakpointInfo>  saved;
            std::vector<BreakpointInfo>  now;



            rig.Run ("BP 0300");
            rig.Run ("BPMW 0400:04FF");
            rig.Run (std::format ("BPCHANGE {} eTs", rig.List().at (1).id));
            saved = rig.List();
            rig.Run ("BPSAVE C:\\Work\\bp.txt");

            rig.Run ("BPC *");
            rig.Run ("BP 0302");
            rig.Do  (BreakpointStep::Kind::Import, "C:\\Work\\bp.txt");
            now = rig.List();

            Assert::AreEqual ((size_t) 3, now.size(), L"the import adds; its BPC * is skipped");
            Assert::AreEqual ((Word) 0x0302, now[0].address);

            for (size_t i = 0; i < saved.size(); i++)
            {
                Assert::AreEqual (BreakpointHandlers::MakeDefinition (saved[i]), BreakpointHandlers::MakeDefinition (now[i + 1]));
                Assert::AreEqual (saved[i].enabled,   now[i + 1].enabled);
                Assert::AreEqual (saved[i].temporary, now[i + 1].temporary);
                Assert::AreEqual (saved[i].stops,     now[i + 1].stops);
            }

            rig.Do (BreakpointStep::Kind::Undo);
            Assert::AreEqual ((size_t) 1, rig.List().size(), L"the import is one step");
        }


        TEST_METHOD (UndoingAnImportRestoresTheStopSettings)
        {
            HistoryRig                rig;
            DebugSession            & session = rig.controller.GetSession();
            std::vector<std::string>  lines;



            rig.files.WriteAllText (L"C:\\Work\\stops.txt", "BP 0300\nBRKUNINIT ON\nBRKUNSTABLE ON\n");
            rig.Run ("BRKUNSTABLE ON");

            rig.Do (BreakpointStep::Kind::Import, "C:\\Work\\stops.txt");
            Assert::IsTrue (session.GetStops().HasUnwrittenBreak());

            lines = rig.Do (BreakpointStep::Kind::Undo);
            Assert::IsFalse  (session.GetStops().HasUnwrittenBreak(), L"off, the setting before the import");
            Assert::IsTrue   (session.GetStops().HasUnstableBreak(),  L"on before the import");
            Assert::IsTrue   (rig.List().empty());
            Assert::AreEqual (std::string ("Break on read before written: off"), lines.back());

            rig.Do (BreakpointStep::Kind::Redo);
            Assert::IsTrue   (session.GetStops().HasUnwrittenBreak());
            Assert::AreEqual ((size_t) 1, rig.List().size());
        }


        //  A file with only the settings is a step too, and the history reads
        //  back from its text with them.
        TEST_METHOD (AnImportOfOnlyStopSettingsIsAStep)
        {
            HistoryRig      first;
            HistoryRig      second;
            DebugSession  & session = second.controller.GetSession();
            std::string     text;



            first.files.WriteAllText (L"C:\\Work\\stops.txt", "BRKUNINIT ON\nBRKUNSTABLE ON\n");
            first.Do (BreakpointStep::Kind::Import, "C:\\Work\\stops.txt");
            text = first.view.GetCommands().GetBreakpointUndoText();

            Assert::IsTrue (first.view.Build (first.controller.GetSession()).undoBreakpointsText == L"change stop settings");

            second.Run ("BRKUNINIT ON");
            second.Run ("BRKUNSTABLE ON");
            second.view.GetCommands().SetBreakpointUndoText (session, text);
            Assert::AreEqual (text, second.view.GetCommands().GetBreakpointUndoText());

            second.Do (BreakpointStep::Kind::Undo);
            Assert::IsFalse (session.GetStops().HasUnwrittenBreak());
            Assert::IsFalse (session.GetStops().HasUnstableBreak());
        }


        TEST_METHOD (LinesThatAreNotBreakpointsAreSkippedAndCounted)
        {
            HistoryRig                rig;
            std::vector<std::string>  lines;
            Byte                      a = 0;



            rig.files.WriteAllText (L"C:\\Work\\mixed.txt", "BPC *\nR A 55\n\nBP 0300\n");
            rig.Run ("BP 0302");
            a = rig.controller.GetSession().GetTarget().GetRegisters().a;

            lines = rig.Do (BreakpointStep::Kind::Import, "C:\\Work\\mixed.txt");

            Assert::AreEqual ((size_t) 2, rig.List().size(), L"BPC * is passed over, not run");
            Assert::AreEqual (a, rig.controller.GetSession().GetTarget().GetRegisters().a, L"the register line is not run");
            Assert::IsTrue   (lines.back().find ("skipped 1 line ") != std::string::npos, TextEncoding::NarrowToWide (lines.back()).c_str());
        }
    };





    ////////////////////////////////////////////////////////////////////////////////
    //
    //  ProjectTextTests
    //
    //  The history as a debug project saves it, read into a second session
    //  whose breakpoints the project restored under the same ids.
    //
    ////////////////////////////////////////////////////////////////////////////////

    TEST_CLASS (ProjectTextTests)
    {
    public:

        TEST_METHOD (TheHistoryComesBackFromItsText)
        {
            HistoryRig      first;
            HistoryRig      second;
            std::string     text;
            BreakpointInfo  restored;



            first.Run ("BPMW 0400:04FF IF A=41");
            first.Run ("BPCHANGE 0 eTs");
            first.Run ("BPNAME 0 \"screen\"");
            first.Run ("BP 0300");
            first.Step ({ BreakpointActions::GetClearBreakpoint (0, CommandMode::AppleWin) });
            first.Step ({ BreakpointActions::GetEnableBreakpoint (1, false, CommandMode::AppleWin) });
            text = first.view.GetCommands().GetBreakpointUndoText();

            second.Run ("BPMW 0400:04FF IF A=41");
            second.Run ("BP 0300");
            second.Run ("BPC 0");
            second.Run ("BPD 1");
            second.view.GetCommands().SetBreakpointUndoText (second.controller.GetSession(), text);

            Assert::AreEqual (text, second.view.GetCommands().GetBreakpointUndoText());
            Assert::AreEqual (2, second.controller.GetSession().GetNextId(), L"reading the text adds no id");
            Assert::AreEqual ((size_t) 1, second.List().size(), L"reading the text adds no breakpoint");

            second.Do (BreakpointStep::Kind::Undo);
            Assert::IsTrue   (second.List().at (0).enabled, L"the disable is undone");

            second.Do (BreakpointStep::Kind::Undo);
            Assert::AreEqual ((size_t) 2, second.List().size(), L"the delete is undone");
            restored = second.List().at (0);
            Assert::AreEqual (0, restored.id, L"under the id it had");
            Assert::AreEqual (std::string ("BPMW 0400:04FF IF A=41"), BreakpointHandlers::MakeDefinition (restored));
            Assert::IsFalse  (restored.enabled);
            Assert::IsTrue   (restored.temporary);
            Assert::IsFalse  (restored.stops);
            Assert::AreEqual (std::string ("screen"), restored.name);

            second.Do (BreakpointStep::Kind::Redo);
            Assert::AreEqual ((size_t) 1, second.List().size(), L"redo deletes it again");
        }


        //  A BRK, BRKINT, BRKBASIC or BRKOP definition adds to the entry of
        //  its kind already set; reading the history rebuilds its steps
        //  without touching that entry or losing the history.
        TEST_METHOD (ReadingTheHistoryLeavesTheBreakpointsAsTheyAre)
        {
            HistoryRig   first;
            HistoryRig   second;
            std::string  text;



            first.Run ("BRK ON");
            first.Step ({ BreakpointActions::GetEnableBreakpoint (0, false, CommandMode::AppleWin) });
            text = first.view.GetCommands().GetBreakpointUndoText();

            second.Run ("BRK ON IF X == 2");
            second.view.GetCommands().SetBreakpointUndoText (second.controller.GetSession(), text);

            Assert::AreEqual ((size_t) 1, second.List().size());
            Assert::AreEqual (std::string ("BRK ON IF X == 2"), BreakpointHandlers::MakeDefinition (second.List().at (0)), L"the condition set");
            Assert::IsTrue   (second.CanUndo(), L"and the history read");
        }


        TEST_METHOD (TextThatDoesNotParseGivesNoHistory)
        {
            HistoryRig  rig;



            rig.Run ("BP 0300");
            rig.Step ({ BreakpointActions::GetClearBreakpoint (0, CommandMode::AppleWin) });

            for (const char * text : { "", "nonsense", "2|1:0|1.4250.|", "2|1:0|1.ZZ:111:.|" })
            {
                rig.view.GetCommands().SetBreakpointUndoText (rig.controller.GetSession(), text);
                Assert::IsFalse (rig.CanUndo(), TextEncoding::NarrowToWide (text).c_str());
            }
        }
    };
}
