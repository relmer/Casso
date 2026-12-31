#include "Pch.h"

#include "Debugger/Pascal/PascalTips.h"
#include "Debugger/Pascal/PascalTokenizer.h"
#include "DebuggerTests/Pascal/PascalPaneRig.h"
#include "DebuggerTests/Pascal/PascalVariableRig.h"
#include "Ui/Debugger/WatchEdits.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  PascalVariablePaneTests
//
//  A listing's variables in the Locals pane, the watches, the source view's tips,
//  and the PASCAL commands.
//
////////////////////////////////////////////////////////////////////////////////

namespace DebuggerTests
{
    TEST_CLASS (PascalVariablePaneTests)
    {
    public:

        static std::map<std::string, std::string> GetValues (const std::vector<CWatchRow> & rows)
        {
            std::map<std::string, std::string>  values;



            for (const CWatchRow & row : rows)
            {
                values[row.path] = row.value;
            }

            return values;
        }

        TEST_METHOD (Locals_has_the_variables_of_the_selected_frame)
        {
            PascalVariableRig                      rig;
            std::unique_ptr<PascalPaneWindow>      window   = std::make_unique<PascalPaneWindow>();
            std::shared_ptr<DebuggerViewSnapshot>  snapshot;



            window->OnCreate();
            snapshot = window->MakeSnapshot (rig.session);
            window->Show (snapshot);
            Assert::AreEqual (3,                      window->GetLocals()->GetLists().front()->GetRowCount());
            Assert::AreEqual (std::wstring (L"TAG"),  window->GetLocals()->GetLists().front()->GetCellsOfRow (0)[1].text);
            Assert::AreEqual (std::wstring (L"'IN'"), window->GetLocals()->GetLists().front()->GetCellsOfRow (0)[2].text);

            window->view.SetCFrame (2);
            snapshot = window->MakeSnapshot (rig.session);
            Assert::AreEqual (std::string ("7"),       GetValues (snapshot->cLocals)["TOTAL"]);
            Assert::AreEqual (std::string ("1.50000"), GetValues (snapshot->cLocals)["X"]);
            Assert::AreEqual (PascalVariableRig::kOuterLine, snapshot->source->line);
        }

        //  A watch is read in the selected frame, and has its reason in one
        //  that doesn't have the variable.
        TEST_METHOD (A_watch_follows_the_selected_frame)
        {
            PascalVariableRig                      rig;
            std::unique_ptr<PascalPaneWindow>      window   = std::make_unique<PascalPaneWindow>();
            std::shared_ptr<DebuggerViewSnapshot>  snapshot;



            for (const char * command : { "W EXPR n", "W EXPR X", "W EXPR HEAD^.VALUE", "W EXPR LIST[3]" })
            {
                rig.RunOk (command);
            }

            snapshot = window->MakeSnapshot (rig.session);
            Assert::AreEqual ((size_t) 4, snapshot->watches.size());
            Assert::AreEqual (std::string ("11"),      snapshot->watches[0].value);
            Assert::AreEqual (std::string ("1.50000"), snapshot->watches[1].value);
            Assert::AreEqual (std::string ("-5"),      snapshot->watches[2].value);
            Assert::AreEqual (std::string ("30"),      snapshot->watches[3].value);
            Assert::IsTrue   (snapshot->watches[0].isValueEditable);

            window->view.SetCFrame (1);
            snapshot = window->MakeSnapshot (rig.session);
            Assert::AreEqual (std::string ("12"), snapshot->watches[0].value);

            window->view.SetCFrame (3);
            snapshot = window->MakeSnapshot (rig.session);
            Assert::IsFalse  (snapshot->watches[0].error.empty());
            Assert::AreEqual (std::string ("0"), snapshot->watches[1].value);
        }

        //  The memory a pane's edit writes on a 128K system is main memory, and on the
        //  Apple /// it is a bank.
        TEST_METHOD (An_edit_in_a_pane_writes_the_variable)
        {
            for (const PascalInterpreterTable::Row * row : PascalVariableRig::GetLayouts())
            {
                PascalVariableRig                      rig (5, *row);
                std::unique_ptr<PascalPaneWindow>      window   = std::make_unique<PascalPaneWindow>();
                std::shared_ptr<DebuggerViewSnapshot>  snapshot = window->MakeSnapshot (rig.session);
                std::vector<DebuggerAction>            actions;
                std::string                            error;



                Assert::AreEqual (std::string ("DEPTH"), snapshot->cLocals.back().path);
                actions = WatchEdits::GetCEditActions (snapshot->cLocals.back(), "-2", CommandMode::AppleWin, error);
                Assert::AreEqual ((size_t) 2, actions.size(), TextEncoding::NarrowToWide (error).c_str());

                for (const DebuggerAction & action : actions)
                {
                    window->view.GetCommands().ExecuteAction (rig.session, action);
                }

                Assert::AreEqual ((Word) -2, rig.PeekWord (PascalVariableRig::kInner + 20));
                Assert::IsTrue   (WatchEdits::GetCEditActions (snapshot->cLocals.back(), "40000", CommandMode::AppleWin, error).empty());
                Assert::IsFalse  (error.empty());
            }
        }

        //  The X of a line in INNER is OUTER's, and in the program's
        //  statements it is the program's.
        TEST_METHOD (A_tip_is_of_the_variable_the_line_has_in_scope)
        {
            PascalVariableRig                      rig;
            std::unique_ptr<PascalPaneWindow>      window   = std::make_unique<PascalPaneWindow>();
            std::shared_ptr<DebuggerViewSnapshot>  snapshot = window->MakeSnapshot (rig.session);
            int                                    source   = rig.session.GetPascalSources()->front()->id;
            auto                                   getTip   = [&] (int line, const char * text, size_t column) { return snapshot->pascalTips->Get (source, line, text, column); };



            Assert::IsTrue   (snapshot->pascalTips != nullptr);
            Assert::AreEqual (std::string ("INTEGER N = 11"),           getTip (22, "    DEPTH := N + COUNT;", 13));
            Assert::AreEqual (std::string ("INTEGER COUNT = 7"),        getTip (22, "    DEPTH := N + COUNT;", 19));
            Assert::AreEqual (std::string ("REAL X = 1.50000"),         getTip (26, "  X := X + TOTAL;", 2));
            Assert::AreEqual (std::string ("INTEGER X = 0"),            getTip (30, "  X := HEAD^.VALUE;", 2));
            Assert::AreEqual (std::string ("INTEGER HEAD^.VALUE = -5"), getTip (30, "  X := HEAD^.VALUE;", 15));
            Assert::AreEqual (std::string(),                           getTip (30, "  X := HEAD^.VALUE;", 4));
            Assert::AreEqual (std::string(),                           getTip (30, "  DEPTH := 1;", 3));
        }

        TEST_METHOD (A_variable_is_found_in_a_line)
        {
            Assert::AreEqual (std::string ("A"),           PascalTokenizer::GetVariableAt ("A := 1", 0));
            Assert::AreEqual (std::string ("A"),           PascalTokenizer::GetVariableAt ("A := 1", 1));
            Assert::AreEqual (std::string(),              PascalTokenizer::GetVariableAt ("A := 1", 3));
            Assert::AreEqual (std::string ("A[1][2].B^.C"), PascalTokenizer::GetVariableAt ("X(A[1, 2].B^ . C)", 15));
            Assert::AreEqual (std::string ("A[1][2].B"),   PascalTokenizer::GetVariableAt ("X(A[1, 2].B^.C)", 10));
            Assert::AreEqual (std::string(),              PascalTokenizer::GetVariableAt ("'A' {A}", 1));
            Assert::AreEqual (std::string(),              PascalTokenizer::GetVariableAt (").A", 2));
            Assert::AreEqual (std::string(),              PascalTokenizer::GetVariableAt ("].A", 2));
            Assert::AreEqual (std::string(),              PascalTokenizer::GetVariableAt ("", 0));
        }

        TEST_METHOD (The_variables_are_listed_and_changed_by_command)
        {
            PascalVariableRig  rig;
            std::string        text = rig.GetText (rig.RunOk ("PASCAL VARIABLES"));



            Assert::IsTrue (text.contains ("Variables of INNER"));
            Assert::IsTrue (text.contains ("  N : INTEGER = 11"));
            Assert::IsTrue (rig.GetText (rig.RunOk ("PASCAL VARIABLES 3")).contains ("    A : 0..7 = 6"));

            rig.RunOk ("PASCAL SET N 5");
            rig.RunOk ("PASCAL SET tag := 'O''K'");
            rig.RunOk ("PASCAL SET LIST[2] := -7");
            rig.RunOk ("PASCAL SET TINTS [GREEN, BLUE]");
            rig.RunOk ("PASCAL SET HEAD^.VALUE 9");
            Assert::AreEqual ((Word) 5,      rig.PeekWord (PascalVariableRig::kInner + 12));
            Assert::AreEqual ((Word) 0x4F03, rig.PeekWord (PascalVariableRig::kInner + 16));
            Assert::AreEqual ((Word) 0x4B27, rig.PeekWord (PascalVariableRig::kInner + 18));
            Assert::AreEqual ((Word) -7,     rig.PeekWord (PascalVariableRig::kBase + 10 + 2 * 13));
            Assert::AreEqual ((Word) 6,      rig.PeekWord (PascalVariableRig::kBase + 10 + 2 * 6));
            Assert::AreEqual ((Word) 9,      rig.PeekWord (PascalVariableRig::kNode));

            rig.RunFails ("PASCAL SET N 70000",       "not a value");
            rig.RunFails ("PASCAL SET NOWHERE 1",     "not a variable");
            rig.RunFails ("PASCAL SET LIST[900] 1",   "not a variable");
            rig.RunFails ("PASCAL SET N",             "invalid arguments");
            rig.RunFails ("PASCAL VARIABLES 9",       "invalid arguments");
            rig.RunFails ("PASCAL VARIABLES X",       "invalid arguments");
        }

        TEST_METHOD (With_no_listing_the_words_are_listed)
        {
            PascalVariableRig  rig (5, PascalImageBuilder::GetRow (PascalVersion::Apple2_13), false);



            Assert::IsTrue (rig.GetText (rig.RunOk ("PASCAL VARIABLES")).contains ("word 1 = 11 ($000B)"));
        }

        //  The panes are built from a copy that has only the memory the CPU has
        //  mapped, which on a 128K system can be the other bank.
        TEST_METHOD (A_128K_systems_variables_are_in_the_view)
        {
            PascalVariableRig                  rig (5, PascalImageBuilder::GetRow (PascalVersion::Apple2_13, true));
            std::shared_ptr<const PascalView>  view    = rig.session.GetPascalView();
            MockDebugTarget                    empty;
            PascalWatchContext                 context (*view, 0, *rig.session.GetPascalSources(), empty);



            Assert::IsTrue   (view->data != nullptr);
            Assert::AreEqual (std::string ("11"), PascalWatchRows (context).GetVariableRows ("N")[0].value);
        }
    };
}
