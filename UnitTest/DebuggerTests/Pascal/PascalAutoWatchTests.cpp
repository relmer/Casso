#include "Pch.h"

#include "DebuggerTests/Pascal/PascalPaneRig.h"
#include "DebuggerTests/Pascal/PascalVariableRig.h"
#include "Ui/Debugger/Panes/AutosPane.h"


using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  PascalAutoWatchTests
//
//  The Autos pane in a Pascal program: the rows of a source line and of a p-code
//  instruction, and which of them are listed for the code on screen.
//
////////////////////////////////////////////////////////////////////////////////

namespace DebuggerTests
{
    TEST_CLASS (PascalAutoWatchTests)
    {
    public:

        static constexpr int   kInner      = 3;     // procedure INNER
        static constexpr int   kStore      = 6;     // the instruction after the load of N
        static constexpr int   kEndLine    = 8;     // the line after DEPTH := N
        static constexpr Byte  kEmptyStack = 0xF0;

        //  Each row's path and value, with `*` ahead of one the line or the
        //  instruction before this one assigned.
        static std::string GetText (const std::vector<DebuggerViewSnapshot::CAutoWatch> & autos)
        {
            std::string  text;



            for (const DebuggerViewSnapshot::CAutoWatch & watch : autos)
            {
                text += std::format ("{}{}{}={}", text.empty() ? "" : "; ", watch.isPrevious ? "*" : "", watch.key, watch.rows.front().value);
            }

            return text;
        }

        //  A stop later in INNER.
        static void Stop (PascalVariableRig & rig, int offset, const std::vector<Word> & pushed = {})
        {
            rig.builder.Run (rig.seg, kInner, offset, PascalVariableRig::kInner);
            rig.target.registers.sp = kEmptyStack;
            rig.target.cycleCount  += 100;

            for (Word value : pushed)
            {
                rig.builder.Push (value);
            }
        }

        //  The kinds of code on screen, and then the Autos pane's rows.
        static std::wstring GetListed (const PascalPaneWindow & window)
        {
            DxuiListView        * list = static_cast<AutosPane *> (window.FindPaneForTest (DebuggerLayout::kAutos))->GetLists().front();
            const CodeOnScreen  & code = window.GetCodeOnScreenForTest();
            std::wstring          text;



            text += code.isSource      ? L"source "      : L"";
            text += code.isPCode       ? L"p-code "      : L"";
            text += code.isDisassembly ? L"disassembly " : L"";
            text += L"|";

            for (int row = 0; row < list->GetRowCount(); row++)
            {
                text += L" " + list->GetCellsOfRow (row)[1].text + L",";
            }

            return text;
        }

        TEST_METHOD (A_line_has_its_variables_and_what_the_line_before_assigned)
        {
            PascalVariableRig                  rig;
            std::unique_ptr<PascalPaneWindow>  window   = std::make_unique<PascalPaneWindow>();
            auto                               snapshot = window->MakeSnapshot (rig.session);



            Assert::IsTrue   (snapshot->isAtSourceLine);
            Assert::AreEqual (std::string ("DEPTH=1; N=11"), GetText (snapshot->cAutoWatches));

            Stop (rig, kStore, { 11 });
            snapshot = window->MakeSnapshot (rig.session);
            Assert::AreEqual (std::string ("DEPTH=1; N=11"), GetText (snapshot->cAutoWatches), L"the same line");

            rig.builder.PokeData (PascalVariableRig::kInner + 20, 11);
            Stop (rig, kEndLine);
            snapshot = window->MakeSnapshot (rig.session);
            Assert::AreEqual (std::string ("*DEPTH=11"), GetText (snapshot->cAutoWatches));
            Assert::IsTrue   (snapshot->cAutoWatches.front().assignedPaths.contains ("DEPTH"));

            snapshot = window->MakeSnapshot (rig.session);
            Assert::AreEqual (std::string ("*DEPTH=11"), GetText (snapshot->cAutoWatches), L"built again at the same stop");
        }

        //  The program's X is not the one that INNER's statements have, and a VAR
        //  parameter is the variable it refers to.
        TEST_METHOD (The_rows_are_of_the_selected_frame)
        {
            PascalVariableRig                  rig;
            std::unique_ptr<PascalPaneWindow>  window = std::make_unique<PascalPaneWindow>();



            window->view.SetCFrame (2);
            Assert::AreEqual (std::string ("TOTAL=7"), GetText (window->MakeSnapshot (rig.session)->cAutoWatches));

            window->view.SetCFrame (3);
            Assert::AreEqual (std::string ("COUNT=7"), GetText (window->MakeSnapshot (rig.session)->cAutoWatches));
        }

        TEST_METHOD (An_instruction_has_what_it_touches_and_what_the_one_before_wrote)
        {
            PascalVariableRig                  rig;
            std::unique_ptr<PascalPaneWindow>  window   = std::make_unique<PascalPaneWindow>();
            auto                               snapshot = window->MakeSnapshot (rig.session);



            Assert::IsTrue   (snapshot->isAtPCode);
            Assert::AreEqual (std::string ("N=11"), GetText (snapshot->pcodeAutoWatches));

            Stop (rig, kStore, { 11 });
            Assert::AreEqual (std::string ("DEPTH=1; *stack 0=11 ($000B)"), GetText (window->MakeSnapshot (rig.session)->pcodeAutoWatches));

            rig.builder.PokeData (PascalVariableRig::kInner + 20, 11);
            Stop (rig, kEndLine);
            Assert::AreEqual (std::string ("*DEPTH=11"), GetText (window->MakeSnapshot (rig.session)->pcodeAutoWatches));
        }

        //  A run that stops at the next instruction with another stack is not a step.
        TEST_METHOD (After_a_run_no_instruction_is_the_one_before)
        {
            PascalVariableRig                  rig;
            std::unique_ptr<PascalPaneWindow>  window = std::make_unique<PascalPaneWindow>();



            (void) window->MakeSnapshot (rig.session);
            Stop (rig, kStore, { 5, 11 });
            Assert::AreEqual (std::string ("DEPTH=1; stack 0=11 ($000B)"), GetText (window->MakeSnapshot (rig.session)->pcodeAutoWatches));
        }

        TEST_METHOD (With_no_variables_declared_a_word_has_its_number)
        {
            for (const PascalInterpreterTable::Row * row : PascalVariableRig::GetLayouts())
            {
                PascalVariableRig                  rig (kStore, *row, false);
                std::unique_ptr<PascalPaneWindow>  window = std::make_unique<PascalPaneWindow>();



                rig.builder.Push (11);
                Assert::AreEqual (std::string ("word 5=1 ($0001); stack 0=11 ($000B)"), GetText (window->MakeSnapshot (rig.session)->pcodeAutoWatches));
            }
        }

        //  The rows are of the code in front: the source, the p-code, or the
        //  interpreter's instructions.
        TEST_METHOD (The_pane_lists_the_code_on_screen)
        {
            static constexpr RECT              kBounds = { 0, 0, 1400, 900 };
            PascalVariableRig                  rig (kStore);
            std::unique_ptr<PascalPaneWindow>  window  = std::make_unique<PascalPaneWindow>();
            DxuiDpiScaler                      scaler;
            auto                               show    = [&] (const std::wstring & pane)
            {
                window->FocusPaneForTest (pane);
                window->Layout           (kBounds, scaler);
                window->SyncCodeOnScreen();
                return GetListed (*window);
            };



            rig.builder.Push (11);
            window->OnCreate();
            window->Show (window->MakeSnapshot (rig.session));

            //  The source is in another tab group, beside the other two. The
            //  interpreter's instructions have no Pascal lines among them.
            Assert::AreEqual (std::wstring (L"source p-code | DEPTH, N, stack 0,"),                              show (DebuggerLayout::kPCode));
            Assert::AreEqual (std::wstring (L"source disassembly | DEPTH, N, $0058, $0059, $802A, A, Y, Z, N,"), show (DebuggerLayout::GetCodePaneId (0)));

            window->ClosePane (DebuggerLayout::GetSourcePaneId (0));
            Assert::AreEqual (std::wstring (L"disassembly | $0058, $0059, $802A, A, Y, Z, N,"), show (DebuggerLayout::GetCodePaneId (0)));
            Assert::AreEqual (std::wstring (L"p-code | DEPTH, stack 0,"),                       show (DebuggerLayout::kPCode));

            window->ClosePane (DebuggerLayout::kPCode);
            window->ClosePane (DebuggerLayout::GetCodePaneId (0));
            Assert::AreEqual (std::wstring (L"p-code | DEPTH, stack 0,"), show (DebuggerLayout::kAutos), L"the code last on screen");
        }
    };
}
