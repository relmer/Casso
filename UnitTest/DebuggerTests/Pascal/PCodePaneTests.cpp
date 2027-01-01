#include "Pch.h"

#include "Config/GlobalUserPrefs.h"
#include "DebuggerTests/Pascal/PascalPaneRig.h"
#include "Ui/Debugger/PCodeOptions.h"
#include "Ui/Debugger/Panes/PCodeGroup.h"
#include "DebuggerTests/Pascal/PascalVariableRig.h"
#include "Ui/Debugger/Panes/AutosPane.h"


using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  PCodePaneTests
//
//  The P-code pane's columns and options, over procedure INNER of the listing's
//  program.
//
////////////////////////////////////////////////////////////////////////////////

namespace DebuggerTests
{
    TEST_CLASS (PCodePaneTests)
    {
    public:

        static constexpr int  kStore    = 6;     // the store into DEPTH
        static constexpr int  kStoreRow = 4;

        static std::unique_ptr<PascalPaneWindow> MakeWindow (PascalVariableRig & rig, const std::string & options = "-source")
        {
            std::unique_ptr<PascalPaneWindow>  window = std::make_unique<PascalPaneWindow>();



            window->host.pcodeOptions = options;
            window->OnCreate();
            window->Show (window->MakeSnapshot (rig.session));
            return window;
        }

        TEST_METHOD (Each_instruction_has_a_comment_with_the_programs_identifiers)
        {
            static constexpr const wchar_t   * kComments[] = { L"Push the address of TAG", L"Push the address of TAG", nullptr, L"Push N", L"Pop into DEPTH", L"Return" };
            PascalVariableRig                  rig (kStore);
            std::unique_ptr<PascalPaneWindow>  window;



            rig.builder.Push (11);
            window = MakeWindow (rig);
            Assert::AreEqual (kStoreRow, window->GetPCode()->GetMarkedRow());

            for (int row = 0; row < (int) std::size (kComments); row++)
            {
                if (kComments[row] != nullptr)
                {
                    Assert::AreEqual (std::wstring (kComments[row]), window->GetPCodeText (row, PCodePane::kCommentColumn));
                }
            }
        }

        TEST_METHOD (The_next_instruction_has_its_inputs_and_its_result)
        {
            PascalVariableRig                  rig (kStore);
            std::unique_ptr<PascalPaneWindow>  window;



            rig.builder.Push (11);
            window = MakeWindow (rig);

            for (int row = 0; row < (int) window->GetPCode()->GetLines().size(); row++)
            {
                Assert::AreEqual (std::wstring ((row == kStoreRow) ? L"stack 0=11  Result: DEPTH=11" : L""), window->GetPCodeText (row, PCodePane::kValuesColumn));
            }

            //  A frame that made a call has no instruction that is about to run.
            window->view.SetCFrame (1);
            window->Show (window->MakeSnapshot (rig.session));
            Assert::AreEqual (std::wstring(), window->GetPCodeText (window->GetPCode()->GetMarkedRow(), PCodePane::kValuesColumn));
        }

        TEST_METHOD (The_button_turns_the_comments_off_and_the_host_keeps_it)
        {
            PascalVariableRig                  rig (kStore);
            std::unique_ptr<PascalPaneWindow>  window = MakeWindow (rig);
            PCodePane                        * pane   = window->GetPCode();



            Assert::IsTrue  (pane->GetList()->IsColumnVisible (PCodePane::kCommentColumn));
            window->GetPCodeGroup().ToggleOption (PCodeOptions::Option::Comments);
            Assert::IsFalse (pane->GetList()->IsColumnVisible (PCodePane::kCommentColumn));
            Assert::IsFalse (PCodeOptions::FromText (window->host.pcodeOptions).IsOn (PCodeOptions::Option::Comments));

            window = MakeWindow (rig, window->host.pcodeOptions);
            Assert::IsFalse (window->GetPCode()->GetList()->IsColumnVisible (PCodePane::kCommentColumn), L"in the next window");
        }

        TEST_METHOD (The_options_are_kept_in_the_settings)
        {
            GlobalUserPrefs  saved;
            GlobalUserPrefs  loaded;
            PCodeOptions     options;



            options.Toggle (PCodeOptions::Option::Comments);
            saved.debugger.pcodeOptions = options.ToText();
            Assert::AreEqual (S_OK, loaded.FromJson (saved.ToJson()));
            Assert::IsFalse  (PCodeOptions::FromText (loaded.debugger.pcodeOptions).IsOn (PCodeOptions::Option::Comments));
            Assert::IsTrue   (PCodeOptions::FromText ("").IsOn (PCodeOptions::Option::Comments));
        }

        //  The panes with a program's variables and its code have the fixed-width
        //  font.
        TEST_METHOD (Symbols_are_in_the_fixed_width_font)
        {
            PascalVariableRig                  rig (kStore);
            std::unique_ptr<PascalPaneWindow>  window = MakeWindow (rig);



            for (const wchar_t * id : { DebuggerLayout::kAutos, DebuggerLayout::kLocals, DebuggerLayout::kWatches, DebuggerLayout::kPCode, DebuggerLayout::kSymbols,
                                        DebuggerLayout::kMachineSymbols, DebuggerLayout::kCallStack, DebuggerLayout::kBreakpoints, DebuggerLayout::kBookmarks,
                                        DebuggerLayout::kBasicVariables, DebuggerLayout::kDataBlocks, DebuggerLayout::kPascalStack })
            {
                for (const DxuiListView * list : window->FindPaneForTest (id)->GetLists())
                {
                    Assert::IsTrue (list->IsMonospace(), id);
                }
            }
        }
    };
}
