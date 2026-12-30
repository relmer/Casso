#include "Pch.h"

#include "CaptureTests/FakeHostDialogs.h"
#include "Ui/Chrome/CassoTheme.h"
#include "Ui/Debugger/BreakpointBarCommands.h"
#include "Ui/Debugger/DebuggerWindow.h"

#include "CppUnitTest.h"
#include "Ui/Debugger/Panes/BreakpointsPane.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





namespace DebuggerBreakpointBarTests
{
    ////////////////////////////////////////////////////////////////////////////////
    //
    //  BarHost
    //
    //  A host that keeps the actions and AppleWin lines the window sends.
    //
    ////////////////////////////////////////////////////////////////////////////////

    class BarHost : public IDebuggerWindowHost
    {
    public:
        void  RunDebuggerCommand      (const std::string &)                      override {}
        void  PauseDebugger           ()                                         override {}
        void  SetDebuggerCodeLines    (int, int)                                 override {}
        void  SetDebuggerCodeAddress  (std::optional<Word>, int)                 override {}
        void  SetDebuggerCodeTop      (Word, int)                                override {}
        void  SetDebuggerFollowView   (int)                                      override {}
        void  CloseDebuggerCodeView   (int)                                      override {}
        void  SetDebuggerMemoryWindow (int, std::optional<Word>)                 override {}
        void  SetDebuggerTraceTop     (std::optional<uint64_t>)                  override {}
        void  GoToDebuggerMemory      (int, const std::string &)                 override {}
        void  ScrollDebuggerCode      (int, int)                                 override {}
        void  OnDebuggerWindowClosed  ()                                         override {}
        void  SetDebuggerKeyScheme    (const std::string &)                      override {}
        void  SetDebuggerLayout       (const std::string &)                      override {}
        void  SetDebuggerOpenViews    (const std::string &)                      override {}
        void  SetDebuggerPlacement    (const RECT &)                             override {}

        void  RunDebuggerCommandInMode (const std::string & line, CommandMode mode) override { lines.push_back ({ line, mode }); }
        void  RunDebuggerAction        (const DebuggerAction & action)            override { actions.push_back (action); }

        bool  TakeDebuggerUpdate (std::shared_ptr<const DebuggerViewSnapshot> &, std::vector<std::string> &) override { return false; }
        bool  TryGetDebuggerPlacement (RECT &)                                   override { return false; }

        IHostDialogs &  GetHostDialogs()         noexcept override { return dialogs; }
        std::string     GetDebuggerKeyScheme()            override { return {}; }
        std::string     GetDebuggerLayout()               override { return {}; }
        std::string     GetDebuggerOpenViews()            override { return {}; }

        SourceLookup  FindDebuggerSource         (const DebugSourceFile &, const std::wstring &, const std::string &)                     override { return {}; }
        SourceLookup  MatchDroppedDebuggerSource (const std::vector<DebugSourceFile> &, const std::wstring &, const std::string &, int &) override { return {}; }

        std::vector<DebuggerAction>                       actions;
        std::vector<std::pair<std::string, CommandMode>>  lines;
        FakeHostDialogs                                   dialogs;
    };





    ////////////////////////////////////////////////////////////////////////////////
    //
    //  BarWindow
    //
    //  The debugger window with its controls built and no HWND.
    //
    ////////////////////////////////////////////////////////////////////////////////

    class BarWindow : public DebuggerWindow
    {
    public:
        BarWindow (const CassoTheme & theme, IDebuggerWindowHost & host)
        {
            m_look.SetTheme (&theme);
            m_host  = &host;
        }

        using DebuggerWindow::OnCreate;
        using DebuggerWindow::ApplyBreakpoints;

        //  Each question's text is added to questions, and `answer` is returned in place of a box.
        int  ShowMessageBox (HWND, const std::wstring & text, const wchar_t *, UINT, const std::vector<DxuiMessageBoxButton> &, int) override
        {
            questions.push_back (text);
            return answer;
        }

        int                        answer = IDCANCEL;
        std::vector<std::wstring>  questions;
        using DebuggerWindow::GetBreakpointsPane;
        using DebuggerWindow::SetSnapshotForTest;

        //  Three breakpoints at $0300 to $0302, the last disabled.
        void  Build (bool canUndo = false)
        {
            std::shared_ptr<DebuggerViewSnapshot>  snapshot = std::make_shared<DebuggerViewSnapshot>();



            OnCreate();

            for (int i = 0; i < 3; i++)
            {
                DebuggerViewSnapshot::BreakpointLine  bp;

                bp.id           = i + 1;
                bp.address      = (Word) (0x0300 + i);
                bp.enabled      = i != 2;
                bp.info.id      = bp.id;
                bp.info.address = bp.address;
                bp.info.last    = bp.address;
                bp.info.enabled = bp.enabled;
                snapshot->breakpoints.push_back (bp);
            }

            snapshot->canUndoBreakpoints = canUndo;
            SetSnapshotForTest (snapshot);
            ApplyBreakpoints();
        }

        //  One breakpoint, disabled, and a BPV stop, which is listed as
        //  enabled and is no table entry.
        void  BuildWithASessionStop()
        {
            std::shared_ptr<DebuggerViewSnapshot>  snapshot = std::make_shared<DebuggerViewSnapshot>();
            DebuggerViewSnapshot::BreakpointLine   bp;
            DebuggerViewSnapshot::BreakpointLine   stop;



            OnCreate();

            bp.id           = 1;
            bp.address      = 0x0300;
            bp.enabled      = false;
            bp.info.id      = 1;
            bp.info.address = 0x0300;
            bp.info.last    = 0x0300;
            bp.info.enabled = false;

            stop.id           = -1;
            stop.enabled      = true;
            stop.info.id      = -1;
            stop.info.enabled = true;

            snapshot->breakpoints = { bp, stop };
            SetSnapshotForTest (snapshot);
            ApplyBreakpoints();
        }
    };





    ////////////////////////////////////////////////////////////////////////////////
    //
    //  DebuggerWindowBreakpointBarTests
    //
    //  The breakpoints pane's toolbar (FR-119): every button with a tip, each
    //  disabled while it cannot act, and each change sent as one step of the
    //  pane's undo list (FR-120).
    //
    ////////////////////////////////////////////////////////////////////////////////

    TEST_CLASS (DebuggerWindowBreakpointBarTests)
    {
    public:
        //  New lists Execution's types at its top level and Memory, BASIC
        //  and Hardware as submenus; BRK is a check, on while a BRK
        //  breakpoint is set, and opens no dialog.
        TEST_METHOD (NewHasExecutionAtTheTopAndSubmenus)
        {
            CassoTheme                              theme    = CassoTheme::MakeSkeuomorphic();
            BarHost                                 host;
            BarWindow                               window (theme, host);
            std::vector<DxuiPopupMenuItem>          items;
            std::vector<std::wstring>               labels;
            std::shared_ptr<DebuggerViewSnapshot>   snapshot = std::make_shared<DebuggerViewSnapshot>();
            DebuggerViewSnapshot::BreakpointLine    brk;



            window.Build();
            items = window.GetBreakpointsPane().GetNewMenuItems();

            for (const DxuiPopupMenuItem & item : items)
            {
                labels.push_back (item.command != nullptr ? item.command->label : std::wstring());
            }

            Assert::IsTrue (labels == std::vector<std::wstring> { L"Address...", L"Source line...", L"Condition...", L"Opcode...", L"BRK", L"BRK on interrupt", L"Unstable opcodes", L"Memory", L"BASIC", L"Pascal", L"Hardware" });
            Assert::IsTrue (items[7].kind == DxuiPopupMenuItem::Kind::Submenu && items[7].children.size() == 3);
            Assert::IsFalse (items[4].command->isChecked && items[4].command->isChecked(), L"BRK is off");
            Assert::IsFalse (items[1].command->IsEnabled(), L"no debug file, so no source line");
            Assert::AreEqual (std::wstring (BreakpointDialog::s_kNoSourceTip), items[1].command->GetTipText());
            Assert::IsFalse (items[6].command->IsEnabled(), L"a CPU with no unstable opcodes");
            Assert::AreEqual (std::wstring (BreakpointDialog::s_kNoUnstableTip), items[6].command->GetTipText());

            brk.id        = 9;
            brk.info.id   = 9;
            brk.info.kind = BreakpointKind::Brk;
            snapshot->breakpoints.push_back (brk);
            snapshot->hasUnstableOpcodes = true;
            window.SetSnapshotForTest (snapshot);

            items = window.GetBreakpointsPane().GetNewMenuItems();
            Assert::IsTrue (items[6].command->IsEnabled(), L"an NMOS 6502 has them");
            Assert::IsTrue (items[4].command->isChecked && items[4].command->isChecked(), L"BRK is on");

            items[4].command->dispatch();
            Assert::AreEqual ((size_t) 1, host.actions.size());
            Assert::IsTrue   (host.actions[0].breakpointStep.has_value() && host.actions[0].breakpointStep->actions.at (0).echo == "BRK OFF" && host.actions[0].breakpointStep->actions.at (0).breakpoint->isOff);
        }



        TEST_METHOD (TheBarHoldsEveryButtonEachWithATip)
        {
            CassoTheme        theme  = CassoTheme::MakeSkeuomorphic();
            BarHost           host;
            BarWindow         window (theme, host);
            std::vector<int>       ids;
            BreakpointBarCommands  commands ({});



            window.OnCreate();

            for (int i = 0; i < window.GetBreakpointsPane().GetBar()->GetEntryCount(); i++)
            {
                if (window.GetBreakpointsPane().GetBar()->GetEntryCommandId (i) != DxuiToolbar::kSeeMoreId)
                {
                    ids.push_back (window.GetBreakpointsPane().GetBar()->GetEntryCommandId (i));
                }
            }

            Assert::IsTrue (ids == BreakpointBarCommands::GetIds(), L"New, Delete, Delete all, Disable all, Undo, Redo, the two Go to, Export, Import");

            for (int id : ids)
            {
                std::shared_ptr<DxuiCommand>  command = commands.Find (id);

                Assert::IsTrue (!command->tip.empty(), std::format (L"entry {} has a tip", id).c_str());
            }
        }


        TEST_METHOD (WithNothingSetOnlyNewAndImportCanAct)
        {
            CassoTheme  theme  = CassoTheme::MakeSkeuomorphic();
            BarHost     host;
            BarWindow   window (theme, host);



            window.OnCreate();
            window.SetSnapshotForTest (std::make_shared<DebuggerViewSnapshot>());

            for (int id : BreakpointBarCommands::GetIds())
            {
                bool  expected = id == BreakpointBarCommands::kNew || id == BreakpointBarCommands::kImport;

                Assert::AreEqual (expected, window.GetBreakpointsPane().IsBarEntryEnabled (id), std::format (L"entry {}", id).c_str());
            }
        }


        TEST_METHOD (EachButtonIsEnabledOnlyWhileItCanAct)
        {
            CassoTheme  theme  = CassoTheme::MakeSkeuomorphic();
            BarHost     host;
            BarWindow   window (theme, host);



            window.Build (true);

            Assert::IsFalse (window.GetBreakpointsPane().IsBarEntryEnabled (BreakpointBarCommands::kDelete),     L"nothing selected");
            Assert::IsFalse (window.GetBreakpointsPane().IsBarEntryEnabled (BreakpointBarCommands::kGoToCode),   L"nothing selected");
            Assert::IsTrue  (window.GetBreakpointsPane().IsBarEntryEnabled (BreakpointBarCommands::kDeleteAll));
            Assert::IsTrue  (window.GetBreakpointsPane().IsBarEntryEnabled (BreakpointBarCommands::kDisableAll), L"two are enabled");
            Assert::IsTrue  (window.GetBreakpointsPane().IsBarEntryEnabled (BreakpointBarCommands::kUndo));
            Assert::IsFalse (window.GetBreakpointsPane().IsBarEntryEnabled (BreakpointBarCommands::kRedo));

            window.GetBreakpointsPane().GetList()->SetSelectedRow (0);

            Assert::IsTrue  (window.GetBreakpointsPane().IsBarEntryEnabled (BreakpointBarCommands::kDelete));
            Assert::IsTrue  (window.GetBreakpointsPane().IsBarEntryEnabled (BreakpointBarCommands::kGoToCode));
            Assert::IsFalse (window.GetBreakpointsPane().IsBarEntryEnabled (BreakpointBarCommands::kGoToSource), L"no debug file, so no source line");
        }


        TEST_METHOD (DeleteIsOneStepForEverySelectedRow)
        {
            CassoTheme  theme  = CassoTheme::MakeSkeuomorphic();
            BarHost     host;
            BarWindow   window (theme, host);



            window.Build();
            window.GetBreakpointsPane().GetList()->SetSelectedRows ({ 0, 2 }, 0);
            window.GetBreakpointsPane().RunBarEntry (BreakpointBarCommands::kDelete);

            Assert::AreEqual ((size_t) 1, host.actions.size());
            Assert::IsTrue   (host.actions[0].breakpointStep.has_value());
            Assert::AreEqual ((size_t) 2, host.actions[0].breakpointStep->actions.size());
            Assert::AreEqual (std::string ("BPC 1"), host.actions[0].breakpointStep->actions[0].echo);
            Assert::AreEqual (std::string ("BPC 3"), host.actions[0].breakpointStep->actions[1].echo);
            Assert::AreEqual (3u, host.actions[0].breakpointStep->actions[1].command.count, L"by id, with no line to parse");
        }


        //  BPD * changes no session stop, so with every table breakpoint off
        //  Disable all enables them, whatever the stops are.
        TEST_METHOD (DisableAllEnablesWhenOnlySessionStopsAreOn)
        {
            CassoTheme  theme  = CassoTheme::MakeSkeuomorphic();
            BarHost     host;
            BarWindow   window (theme, host);



            window.BuildWithASessionStop();
            window.GetBreakpointsPane().RunBarEntry (BreakpointBarCommands::kDisableAll);

            Assert::AreEqual ((size_t) 1, host.actions.size());
            Assert::AreEqual (std::string ("BPE *"), host.actions[0].breakpointStep->actions.at (0).echo);
        }


        TEST_METHOD (DeleteAllAndDisableAllAreOneLineEach)
        {
            CassoTheme  theme  = CassoTheme::MakeSkeuomorphic();
            BarHost     host;
            BarWindow   window (theme, host);



            window.Build();
            window.GetBreakpointsPane().RunBarEntry (BreakpointBarCommands::kDisableAll);

            //  Delete all puts a question first, and Cancel deletes nothing.
            window.GetBreakpointsPane().RunBarEntry (BreakpointBarCommands::kDeleteAll);
            Assert::AreEqual ((size_t) 1, window.questions.size());
            Assert::AreEqual (std::wstring (L"Delete all breakpoints?"), window.questions[0]);
            Assert::AreEqual ((size_t) 1, host.actions.size(), L"Cancel");

            window.answer = IDYES;
            window.GetBreakpointsPane().RunBarEntry (BreakpointBarCommands::kDeleteAll);

            Assert::AreEqual ((size_t) 2, host.actions.size());
            Assert::AreEqual (std::string ("BPD *"), host.actions[0].breakpointStep->actions.at (0).echo);
            Assert::AreEqual (std::string ("*"),     host.actions[0].breakpointStep->actions.at (0).command.text);
            Assert::AreEqual (std::string ("BPC *"), host.actions[1].breakpointStep->actions.at (0).echo);
            Assert::AreEqual (std::string ("*"),     host.actions[1].breakpointStep->actions.at (0).command.text);
        }


        TEST_METHOD (UndoAndRedoSendTheirStepsOnlyWhenTheyCanAct)
        {
            CassoTheme  theme  = CassoTheme::MakeSkeuomorphic();
            BarHost     host;
            BarWindow   window (theme, host);



            window.Build (true);
            window.GetBreakpointsPane().RunBarEntry (BreakpointBarCommands::kRedo);
            window.GetBreakpointsPane().RunBarEntry (BreakpointBarCommands::kUndo);

            Assert::AreEqual ((size_t) 1, host.actions.size(), L"Redo has nothing to redo");
            Assert::IsTrue   (host.actions[0].breakpointStep->kind == BreakpointStep::Kind::Undo);
        }


        TEST_METHOD (ExportWritesBpsaveInAppleWinsWordsToTheFileChosen)
        {
            CassoTheme  theme  = CassoTheme::MakeSkeuomorphic();
            BarHost     host;
            BarWindow   window (theme, host);



            window.Build();
            host.dialogs.path = L"C:\\Work\\my bps.txt";
            window.GetBreakpointsPane().RunBarEntry (BreakpointBarCommands::kExport);

            Assert::AreEqual ((size_t) 1, host.actions.size());
            Assert::AreEqual (std::string ("BPSAVE C:\\Work\\my bps.txt"), host.actions[0].echo);
            Assert::IsTrue   (host.actions[0].command.verb == DebugVerb::SaveBreakpoints);
            Assert::AreEqual (std::string ("C:\\Work\\my bps.txt"), host.actions[0].command.text);
        }


        TEST_METHOD (ImportSendsTheFileChosenAsOneStep)
        {
            CassoTheme  theme  = CassoTheme::MakeSkeuomorphic();
            BarHost     host;
            BarWindow   window (theme, host);



            window.Build();
            host.dialogs.path = L"C:\\Work\\bp.txt";
            window.GetBreakpointsPane().RunBarEntry (BreakpointBarCommands::kImport);

            host.dialogs.picks = false;
            window.GetBreakpointsPane().RunBarEntry (BreakpointBarCommands::kImport);

            Assert::AreEqual ((size_t) 1, host.actions.size(), L"backing out of the picker imports nothing");
            Assert::IsTrue   (host.actions[0].breakpointStep->kind == BreakpointStep::Kind::Import);
            Assert::AreEqual (std::string ("C:\\Work\\bp.txt"), host.actions[0].breakpointStep->path);
        }
    };
}
