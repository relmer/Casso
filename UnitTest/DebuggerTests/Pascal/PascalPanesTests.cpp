#include "Pch.h"

#include "DebuggerTests/Pascal/PascalPaneRig.h"
#include "Ui/Debugger/DebuggerStatusText.h"
#include "Ui/Debugger/PascalHistory.h"
#include "Ui/Debugger/RunActions.h"
#include "Ui/Debugger/SessionActions.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  PascalPanesTests
//
//  The P-code, Pascal registers and Pascal stack panes, and the rows of a Pascal
//  program in the Call stack and Locals panes.
//
////////////////////////////////////////////////////////////////////////////////

namespace DebuggerTests
{
    TEST_CLASS (PascalPanesTests)
    {
    public:
        static bool IsOpened (const IDebuggerPane & pane)
        {
            bool  isOpened = false;



            Assert::IsTrue (pane.TryGetOpened (isOpened));
            return isOpened;
        }

        TEST_METHOD (The_panes_are_open_only_with_a_program_in_memory)
        {
            PascalSessionRig                   rig;
            std::unique_ptr<PascalPaneWindow>  window   = std::make_unique<PascalPaneWindow>();
            auto                               snapshot = window->MakeSnapshot (rig.session);
            auto                               without  = std::make_shared<DebuggerViewSnapshot>();



            window->OnCreate();
            Assert::IsTrue (snapshot->hasPascal);
            Assert::IsTrue (snapshot->pascalView != nullptr);

            for (const wchar_t * id : { DebuggerLayout::kPCode, DebuggerLayout::kPascalRegisters, DebuggerLayout::kPascalStack, DebuggerLayout::kLocals })
            {
                IDebuggerPane  * pane = window->FindPaneForTest (id);



                Assert::IsNotNull (pane, id);
                Assert::IsFalse   (IsOpened (*pane), id);
                Assert::IsFalse   (pane->GetViewMenuRank (without.get()).has_value(), id);
                Assert::IsTrue    (pane->GetViewMenuRank (snapshot.get()).has_value(), id);

                pane->Apply (*snapshot);
                Assert::IsTrue (IsOpened (*pane), id);
                Assert::IsTrue (pane->RequestClose());
                Assert::IsFalse (IsOpened (*pane), id);

                pane->Apply (*snapshot);
                Assert::IsFalse (IsOpened (*pane), id);

                pane->Apply (*without);
                pane->Apply (*snapshot);
                Assert::IsTrue (IsOpened (*pane), id);
            }
        }

        TEST_METHOD (The_p_code_pane_has_the_procedure_and_marks_the_next_instruction)
        {
            PascalSessionRig                     rig;
            std::unique_ptr<PascalPaneWindow>    window   = std::make_unique<PascalPaneWindow>();
            std::vector<PCodeLine>               expected;
            auto                                 snapshot = window->MakeSnapshot (rig.session);
            const PascalFrameView              & frame    = snapshot->pascalView->frames.front();



            window->OnCreate();
            window->Show (snapshot);
            snapshot->pascalView->FindSegment (frame.position.segment)->code->GetInstructions (frame.position.procedure, expected);

            Assert::IsTrue   (!expected.empty());
            Assert::AreEqual (expected.size(), window->GetPCode()->GetLines().size());
            Assert::IsTrue   (window->GetPCode()->GetMarkedRow() >= 0);
            Assert::AreEqual ((size_t) 3, window->GetPCode()->GetLines()[(size_t) window->GetPCode()->GetMarkedRow()].offset);
            Assert::AreEqual (window->GetPCode()->GetMarkedRow(), window->GetPCode()->GetList()->GetSelectedRow());
            Assert::IsTrue   (window->GetPCode()->GetHeading()->GetText().find (L"procedure 2") != std::wstring::npos);
        }

        TEST_METHOD (A_breakpoint_is_set_and_cleared_on_the_selected_instruction)
        {
            PascalSessionRig                   rig;
            std::unique_ptr<PascalPaneWindow>  window   = std::make_unique<PascalPaneWindow>();
            auto                               snapshot = window->MakeSnapshot (rig.session);



            window->OnCreate();
            window->Show (snapshot);
            window->GetPCode()->ToggleBreakpoint (window->GetPCode()->GetMarkedRow());
            Assert::AreEqual ((size_t) 1, window->host.actions.size());
            (void) window->RunActions (rig.session);
            snapshot = window->MakeSnapshot (rig.session);

            Assert::AreEqual ((size_t) 1, snapshot->breakpoints.size());
            Assert::IsTrue   (snapshot->breakpoints[0].info.kind == BreakpointKind::PascalCode);
            Assert::AreEqual (3, snapshot->breakpoints[0].info.pascalSpec->position.offset);

            window->Show (snapshot);
            window->GetPCode()->ToggleBreakpoint (window->GetPCode()->GetMarkedRow());
            (void) window->RunActions (rig.session);
            Assert::IsTrue (window->MakeSnapshot (rig.session)->breakpoints.empty(), L"the second one clears it");
        }

        TEST_METHOD (A_breakpoint_on_a_variable_is_not_on_an_instruction)
        {
            PascalSessionRig                   rig;
            std::unique_ptr<PascalPaneWindow>  window   = std::make_unique<PascalPaneWindow>();
            auto                               snapshot = window->MakeSnapshot (rig.session);



            window->OnCreate();
            window->Show (snapshot);
            window->GetPCode()->ToggleBreakpoint (window->GetPCode()->GetMarkedRow());
            (void) window->RunActions (rig.session);
            snapshot = window->MakeSnapshot (rig.session);

            snapshot->breakpoints[0].info.kind             = BreakpointKind::PascalChange;
            snapshot->breakpoints[0].info.pascalSpec->kind = PascalBreakSpec::Kind::Change;
            window->Show (snapshot);
            window->GetPCode()->ToggleBreakpoint (window->GetPCode()->GetMarkedRow());

            (void) window->RunActions (rig.session);
            Assert::IsFalse (window->MakeSnapshot (rig.session)->breakpoints.empty(), L"the instruction has no breakpoint to clear");
        }

        TEST_METHOD (The_registers_and_the_stack_have_the_views_values)
        {
            PascalSessionRig                   rig;
            std::vector<PascalValuePane::Row>  registers;
            std::vector<PascalValuePane::Row>  stack;
            std::shared_ptr<const PascalView>  view;



            rig.builder.Push (0x1111);
            rig.builder.Push (0x2222);
            view      = rig.session.GetPascalView();
            registers = PascalRegistersPane::GetViewRows (*view);
            stack     = PascalStackPane::GetViewRows     (*view);

            Assert::IsTrue (registers.size() >= (size_t) PascalRegister::Count_);

            for (int i = 0; i < (int) PascalRegister::Count_; i++)
            {
                std::string  name  = PascalMachine::GetName ((PascalRegister) i);
                auto         found = std::ranges::find (registers, "SET " + name, &PascalValuePane::Row::target);



                Assert::IsTrue   (found != registers.end(), TextEncoding::NarrowToWide (name).c_str());
                Assert::AreEqual ((int) view->registers.Get ((PascalRegister) i), (int) found->value.value());
            }

            Assert::IsTrue   (stack.size() >= 2);
            Assert::AreEqual (0x2222, (int) stack[0].value.value(), L"the top is first");
            Assert::AreEqual (0x1111, (int) stack[1].value.value());
            Assert::AreEqual (std::string ("STACK 0"), stack[0].target);
        }

        TEST_METHOD (An_edited_register_and_stack_word_are_written_to_memory)
        {
            PascalSessionRig                   rig;
            std::unique_ptr<PascalPaneWindow>  window = std::make_unique<PascalPaneWindow>();



            rig.builder.Push (0x1111);
            window->view.GetCommands().ExecuteAction (rig.session, SessionActions::GetPascalWrite ("SET NP",  0x2345, CommandMode::AppleWin));
            window->view.GetCommands().ExecuteAction (rig.session, SessionActions::GetPascalWrite ("STACK 0", 0x4321, CommandMode::AppleWin));

            Assert::AreEqual (0x2345, (int) rig.session.GetPascalView()->registers.Get (PascalRegister::Np));
            Assert::AreEqual (0x4321, (int) rig.session.GetPascalView()->stack.front().value);
        }

        TEST_METHOD (The_locals_pane_lists_the_words_of_the_procedure)
        {
            PascalSessionRig                   rig;
            std::unique_ptr<PascalPaneWindow>  window   = std::make_unique<PascalPaneWindow>();
            auto                               snapshot = window->MakeSnapshot (rig.session);
            size_t                             words    = snapshot->pascalView->frames.front().words.size();



            window->OnCreate();
            window->Show (snapshot);
            Assert::IsTrue   (words > 0);
            Assert::AreEqual (words, (size_t) window->GetLocals()->GetLists().front()->GetRowCount());
        }

        TEST_METHOD (A_pascal_row_of_the_call_stack_selects_its_frame)
        {
            PascalSessionRig       rig;
            DxuiListView           list;
            DxuiButton             button;
            std::optional<size_t>  selected;
            CallStackPane          pane (&list, &button, [] (const DebuggerActionBuilder &) {}, [] (const DebugAddress &, DebugProcessor) {}, [] (Word) {});
            auto                   view = rig.session.GetPascalView();



            pane.SetPascalFrameAction ([&selected] (size_t frame) { selected = frame; });
            pane.Configure();
            pane.Apply ({}, {}, {}, true, view->frames);

            Assert::IsTrue   (!view->frames.empty());
            Assert::AreEqual (view->frames.size(), pane.GetShownRows().size());
            Assert::AreEqual (std::wstring (L"Pascal"), pane.GetShownRows()[0].foundBy);
            Assert::AreEqual (std::wstring (L"1.2+3"),  pane.GetShownRows()[0].site);
            pane.ActivateRow (0);
            Assert::IsTrue   (selected == (size_t) 0);
        }

        TEST_METHOD (The_call_stack_has_no_procedures_while_the_Z80_is_current)
        {
            PascalSessionRig  rig;



            rig.target.hasZ80 = true;
            rig.session.GetFiles().SetStepUnit (StepUnit::PCode);

            Assert::IsTrue  (rig.session.IsPascalStep());
            Assert::IsTrue  (rig.session.GetCallStack().pascalView != nullptr);

            rig.RunOk ("CPU Z80");

            Assert::IsFalse (rig.session.IsPascalStep());
            Assert::IsTrue  (rig.session.GetCallStack().pascalView == nullptr);

            rig.RunOk ("CPU 6502");

            Assert::IsTrue  (rig.session.IsPascalStep());
            Assert::IsTrue  (rig.session.GetCallStack().pascalView != nullptr);
        }

        TEST_METHOD (The_call_stack_command_lists_the_procedures)
        {
            PascalSessionRig  rig;
            CallStackData     data = rig.session.GetCallStack();
            Reply             reply;



            reply.data = data;
            rig.session.FormatReply (reply);
            Assert::IsTrue (data.pascalView != nullptr);
            Assert::IsTrue (!reply.text.empty());
            Assert::IsTrue (reply.text[0].starts_with ("1.2+3"));
        }

        TEST_METHOD (The_step_units_follow_what_is_in_memory)
        {
            PascalSessionRig                   rig;
            std::unique_ptr<PascalPaneWindow>  window   = std::make_unique<PascalPaneWindow>();
            DebuggerViewSnapshot               none;
            auto                               snapshot = window->MakeSnapshot (rig.session);



            for (StepUnit unit : { StepUnit::Instruction, StepUnit::PCode, StepUnit::SourceLine })
            {
                Assert::IsFalse (RunActions::CanStepBy (&none, unit));
                Assert::IsTrue  (RunActions::CanStepBy (snapshot.get(), unit));
                Assert::IsFalse (RunActions::GetSteppingToFollow (&none, unit).has_value());

                snapshot->stepUnit = unit;
                Assert::IsFalse (RunActions::GetSteppingToFollow (snapshot.get(), unit).has_value(), L"it is set already");
            }

            Assert::IsFalse (RunActions::GetStepByNext (&none).has_value());
            snapshot->stepUnit = StepUnit::Instruction;

            for (StepUnit unit : { StepUnit::PCode, StepUnit::SourceLine, StepUnit::Instruction })
            {
                std::optional<DebuggerAction>  action = RunActions::GetStepByNext (snapshot.get());



                Assert::IsTrue   (action.has_value());
                Assert::AreEqual ((int) CommandStatus::Ok, (int) rig.session.Execute (action->command).status);
                Assert::IsTrue   (rig.session.GetFiles().GetStepUnit() == unit, DebuggerStatusText::GetStepUnitName (unit));
                snapshot->stepUnit = unit;
            }
        }

        TEST_METHOD (With_a_debug_file_only_the_status_bar_goes_between_two_units)
        {
            DebuggerViewSnapshot  snapshot;



            snapshot.source.emplace();
            Assert::IsFalse (RunActions::CanStepBy (&snapshot, StepUnit::PCode));
            Assert::IsTrue  (RunActions::GetStepByNext (&snapshot)->echo.find ("ON") != std::string::npos);
            snapshot.source->stepBySource = true;
            Assert::IsTrue  (RunActions::GetStepByNext (&snapshot)->echo.find ("OFF") != std::string::npos);
        }

        TEST_METHOD (An_edit_is_undone_and_done_again_until_the_machine_runs)
        {
            PascalHistory                  history;
            std::optional<DebuggerAction>  action;



            Assert::IsFalse (history.TryUndo (CommandMode::AppleWin).has_value());
            history.OnSnapshot (true, 10);
            history.Record     ("SET MP", L"MP", 0x1000, 0x2000, 10);
            Assert::IsTrue  (history.CanUndo());
            Assert::IsFalse (history.CanRedo());

            action = history.TryUndo (CommandMode::AppleWin);
            Assert::IsTrue (action.has_value() && action->echo.find ("1000") != std::string::npos);
            action = history.TryRedo (CommandMode::AppleWin);
            Assert::IsTrue (action.has_value() && action->echo.find ("2000") != std::string::npos);

            history.OnSnapshot (true, 11);
            Assert::IsFalse (history.CanUndo(), L"another stop");
        }
    };
}
