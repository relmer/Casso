#include "Pch.h"

#include "DebuggerTests/ClassicDebuggerLayout.h"

#include "CaptureTests/FakeHostDialogs.h"
#include "ControllerRig.h"
#include "Debugger/Source/SourcePathList.h"
#include "Ui/Chrome/CassoTheme.h"
#include "Ui/Debugger/DebuggerLayout.h"
#include "Ui/Debugger/DebuggerWindow.h"
#include "resource.h"

#include "CppUnitTest.h"
#include "Ui/Debugger/Panes/MemoryWindows.h"
#include "Ui/Debugger/Panes/UndoListPanes.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





namespace DebuggerStartupStateTests
{
    ////////////////////////////////////////////////////////////////////////////////
    //
    //  StartupHost
    //
    //  A host that offers a saved layout and saved open views, and keeps the
    //  actions the window sent it.
    //
    ////////////////////////////////////////////////////////////////////////////////

    class StartupHost : public IDebuggerWindowHost
    {
    public:
        void  RunDebuggerCommand       (const std::string &)                      override {}
        void  RunDebuggerCommandInMode (const std::string &, CommandMode)         override {}
        void  RunEmulatorCommand       (int)                                      override {}
        void  PauseDebugger            ()                                         override {}
        void  SetDebuggerCodeLines     (int, int)                                 override {}
        void  SetDebuggerCodeAddress   (std::optional<Word>, int)                 override {}
        void  SetDebuggerCodeTop       (Word, int)                                override {}
        void  SetDebuggerFollowView    (int)                                      override {}
        void  CloseDebuggerCodeView    (int)                                      override {}
        void  SetDebuggerTraceTop      (std::optional<uint64_t>)                  override {}
        void  GoToDebuggerMemory       (int, const std::string &)                 override {}
        void  ScrollDebuggerCode       (int, int)                                 override {}
        void  OnDebuggerWindowClosed   ()                                         override {}
        void  SetDebuggerKeyScheme     (const std::string &)                      override {}
        void  SetDebuggerLayout        (const std::string &)                      override {}
        void  SetDebuggerOpenViews     (const std::string &)                      override {}
        void  SetDebuggerPlacement     (const RECT &)                             override {}
        void  SetDebuggerMemoryWindow  (int, std::optional<Word>)                 override {}

        void  RunDebuggerAction (const DebuggerAction & action) override { actions.push_back (action); }

        bool  TakeDebuggerUpdate (std::shared_ptr<const DebuggerViewSnapshot> &, std::vector<std::string> &) override { return false; }
        bool  TryGetDebuggerPlacement (RECT &)                                   override { return false; }

        IHostDialogs &  GetHostDialogs()         noexcept override { return dialogs; }
        std::string     GetDebuggerKeyScheme()            override { return {}; }
        std::string     GetDebuggerLayout()               override { return layout; }
        std::string     GetDebuggerOpenViews()            override { return openViews; }
        std::string     GetDebuggerFocusedPane()          override { return focusedPane; }

        void  SetDebuggerFocusedPane (const std::string & pane) override { focusedPane = pane; }

        SourceLookup  FindDebuggerSource         (const DebugSourceFile &, const std::wstring &, const std::string &)                     override { return {}; }
        SourceLookup  MatchDroppedDebuggerSource (const std::vector<DebugSourceFile> &, const std::wstring &, const std::string &, int &) override { return {}; }

        std::vector<DebuggerAction>  actions;
        std::string                  layout;
        std::string                  openViews;
        std::string                  focusedPane;
        FakeHostDialogs              dialogs;
    };





    ////////////////////////////////////////////////////////////////////////////////
    //
    //  StartupWindow
    //
    //  The debugger window with its controls built and no HWND.
    //
    ////////////////////////////////////////////////////////////////////////////////

    class StartupWindow : public DebuggerWindow
    {
    public:
        StartupWindow (const CassoTheme & theme, IDebuggerWindowHost & host)
        {
            m_look.SetTheme (&theme);
            m_host  = &host;
        }

        using DebuggerWindow::OnCreate;
        using DebuggerWindow::GetDockSite;
        using DebuggerWindow::Layout;
        using DebuggerWindow::TakeSnapshot;
        using DebuggerWindow::SetWindowMenus;
        using DebuggerWindow::GetMenuBarItems;
        using DebuggerWindow::ShowPane;
        using DebuggerWindow::ClosePane;
        using DebuggerWindow::GetFocused;
        using DebuggerWindow::GetConsolePane;
        using DebuggerWindow::GetMemoryGroup;
        using DebuggerWindow::GetPaneOfControl;
        using DebuggerWindow::OnWindowClose;
        using DebuggerWindow::FocusControl;
        using DebuggerWindow::GetRegistersPane;
    };





    ////////////////////////////////////////////////////////////////////////////////
    //
    //  DebuggerWindowStartupStateTests
    //
    //  What the window puts back when it opens: each tab group shows the tab
    //  it showed when it closed, the panels it reopens write nothing to the
    //  console, and a pane turned on from the View menu opens docked.
    //
    ////////////////////////////////////////////////////////////////////////////////

    TEST_CLASS (DebuggerWindowStartupStateTests)
    {
    public:

        //  The caption has the label from `--title` ahead of Casso Debugger, as the
        //  emulator's window has it ahead of Casso.
        TEST_METHOD (TheCaptionHasTheTitleLabelFirst)
        {
            Assert::AreEqual (std::wstring (L"Casso Debugger"),                DebuggerWindowText::GetCaption (L""));
            Assert::AreEqual (std::wstring (L"035-debugger - Casso Debugger"), DebuggerWindowText::GetCaption (L"035-debugger"));
            Assert::AreEqual (std::wstring (L"035-debugger - Casso Debugger - symbols-demo.dbg"), DebuggerWindowText::GetCaption (L"035-debugger", L"symbols-demo.dbg"));
            Assert::AreEqual (std::wstring (L"Casso Debugger - Apple //e booting Sixies.po"),     DebuggerWindowText::GetCaption (L"", L"Apple //e booting Sixies.po"));
        }


        //  While history recording is on, the live trace runs only while the trace
        //  pane is on screen: none is requested while the pane is behind
        //  another tab, one quiet trace-on action once it is on screen, and a
        //  trace-off once the trace pane is closed.
        TEST_METHOD (TheLiveTraceRunsOnlyWhileTheTracePaneIsOnScreen)
        {
            CassoTheme     theme    = CassoTheme::MakeSkeuomorphic();
            StartupHost    host;
            StartupWindow  window   (theme, host);
            DxuiDpiScaler  scaler;
            auto           snapshot = std::make_shared<DebuggerViewSnapshot>();
            auto           on       = std::make_shared<DebuggerViewSnapshot>();
            size_t         count    = 0;



            snapshot->history.isRecording = true;
            *on                           = *snapshot;
            on->trace.isOn                = true;

            scaler.SetDpi (96);
            window.OnCreate();
            window.Layout (RECT { 0, 0, 1400, 900 }, scaler);
            window.ClosePane (DebuggerLayout::kTrace);
            window.Layout (RECT { 0, 0, 1400, 900 }, scaler);
            window.TakeSnapshot (snapshot);

            count = std::ranges::count_if (host.actions, [] (const DebuggerAction & action) { return action.command.verb == DebugVerb::SetHistory; });
            Assert::AreEqual ((size_t) 0, count, L"the live trace started with the trace pane closed");

            window.ShowPane (DebuggerLayout::kTrace);
            window.Layout (RECT { 0, 0, 1400, 900 }, scaler);
            window.TakeSnapshot (snapshot);

            Assert::IsFalse (host.actions.empty(), L"no action");
            Assert::IsTrue  (host.actions.back().command.verb == DebugVerb::SetHistory, L"the live trace was not started");
            Assert::IsTrue  (host.actions.back().quiet, L"the change is echoed as if someone asked for it");

            window.TakeSnapshot (on);
            window.ClosePane (DebuggerLayout::kTrace);
            window.Layout (RECT { 0, 0, 1400, 900 }, scaler);
            window.TakeSnapshot (std::make_shared<DebuggerViewSnapshot> (*on));

            count = std::ranges::count_if (host.actions, [] (const DebuggerAction & action) { return action.command.verb == DebugVerb::SetHistory; });
            Assert::AreEqual ((size_t) 2, count, L"the live trace was not stopped with the pane closed");

            //  Closing the window stops it too: no snapshot comes while the
            //  window is closed.
            window.TakeSnapshot (on);
            window.OnWindowClose();

            count = std::ranges::count_if (host.actions, [] (const DebuggerAction & action) { return action.command.verb == DebugVerb::SetHistory; });
            Assert::AreEqual ((size_t) 3, count, L"the live trace was not stopped with the window closed");
            Assert::IsTrue   (host.actions.back().quiet);
        }


        static std::wstring  GetActive (const DxuiPaneLayoutNode * node, const std::wstring & pane)
        {
            std::wstring  found;



            if (node == nullptr)
            {
                return {};
            }

            if (node->kind == DxuiPaneLayoutNode::Kind::Split)
            {
                found = GetActive (node->first.get(), pane);
                return found.empty() ? GetActive (node->second.get(), pane) : found;
            }

            if (std::find (node->panes.begin(), node->panes.end(), pane) == node->panes.end())
            {
                return {};
            }

            return node->panes[(size_t) node->active];
        }


        static std::shared_ptr<DebuggerViewSnapshot>  MakeSnapshotWithPanel (const std::string & id)
        {
            auto                 snapshot = std::make_shared<DebuggerViewSnapshot>();
            DiagnosticsSnapshot  diagnostics;



            diagnostics.id     = id;
            diagnostics.device = id;

            snapshot->diagnostics = { diagnostics };
            snapshot->panels      = { { id, id, true } };
            return snapshot;
        }


        TEST_METHOD (APanelReopenedAtStartupLeavesItsGroupOnTheSavedTab)
        {
            CassoTheme      theme  = CassoTheme::MakeSkeuomorphic();
            StartupHost     host;
            StartupWindow   window (theme, host);
            DxuiDpiScaler   scaler;
            std::wstring    mmu    = DebuggerLayout::GetDiagnosticsPaneId ("mmu");
            std::wstring    before;



            host.openViews = "panel=mmu";

            scaler.SetDpi (96);
            window.OnCreate();
            window.Layout (RECT { 0, 0, 1400, 900 }, scaler);

            before = GetActive (window.GetDockSite()->GetPaneLayout().GetRoot(), mmu);
            Assert::AreNotEqual (mmu, before, L"the saved layout shows another tab of the panel's group");

            window.TakeSnapshot (std::make_shared<DebuggerViewSnapshot>());
            window.TakeSnapshot (MakeSnapshotWithPanel ("mmu"));

            Assert::AreEqual (before, GetActive (window.GetDockSite()->GetPaneLayout().GetRoot(), mmu), L"the reopened panel does not come forward");
        }


        TEST_METHOD (ACodeViewOpenAtStartupLeavesItsGroupOnTheSavedTab)
        {
            CassoTheme      theme    = CassoTheme::MakeSkeuomorphic();
            StartupHost     host;
            StartupWindow   window   (theme, host);
            DxuiDpiScaler   scaler;
            auto            snapshot = std::make_shared<DebuggerViewSnapshot>();



            host.layout = ClassicDebuggerLayout::MakeText();
            scaler.SetDpi (96);
            window.OnCreate();
            window.Layout (RECT { 0, 0, 1400, 900 }, scaler);

            snapshot->codeOpen[1] = true;
            window.TakeSnapshot (snapshot);

            Assert::AreEqual (std::wstring (DebuggerLayout::kCode), GetActive (window.GetDockSite()->GetPaneLayout().GetRoot(), DebuggerLayout::kCode));
        }


        TEST_METHOD (APanelReopenedAtStartupWritesNothingToTheConsole)
        {
            CassoTheme                theme  = CassoTheme::MakeSkeuomorphic();
            StartupHost               host;
            StartupWindow             window (theme, host);
            auto                      rig    = std::make_unique<ControllerRig>();   // heap: the rig and the window overflow the frame (C6262)
            std::vector<std::string>  lines;



            host.openViews = "panel=mmu";

            window.OnCreate();
            window.TakeSnapshot (std::make_shared<DebuggerViewSnapshot>());

            Assert::AreEqual ((size_t) 1, host.actions.size(), L"the panel reopens through the window's own action");

            lines = rig->view.GetCommands().ExecuteAction (rig->controller.GetSession(), host.actions[0]);

            Assert::IsTrue (rig->view.GetPanels().IsPanelOpen ("mmu"));
            Assert::IsTrue (lines.empty(), L"no echo and no reply");
        }


        TEST_METHOD (TheMachineMenuHoldsTheMachineRestarts)
        {
            CassoTheme                              theme   = CassoTheme::MakeSkeuomorphic();
            StartupHost                             host;
            StartupWindow                           window  (theme, host);
            const std::vector<DxuiPopupMenuItem>  * machine = nullptr;
            std::vector<std::wstring>               labels;



            window.OnCreate();
            window.SetWindowMenus();

            for (const DxuiMenuBarItem & item : window.GetMenuBarItems())
            {
                machine = (item.label == L"&Machine") ? &item.submenu : machine;
            }

            Assert::IsNotNull (machine);

            for (const DxuiPopupMenuItem & row : *machine)
            {
                labels.push_back ((row.command != nullptr) ? row.command->label : std::wstring (L"-"));
            }

            Assert::AreEqual ((size_t) 3, labels.size(), L"no Restart under debugger, which with the debugger open is Power cycle");
            Assert::AreEqual (std::wstring (L"Reset"),       labels[0]);
            Assert::AreEqual (std::wstring (L"Power cycle"), labels[1]);
            Assert::AreEqual (std::wstring (L"Reboot"),      labels[2]);
        }


        TEST_METHOD (APaneTurnedOnFromTheViewMenuOpensDocked)
        {
            CassoTheme      theme  = CassoTheme::MakeSkeuomorphic();
            StartupHost     host;
            StartupWindow   window (theme, host);
            DxuiDpiScaler   scaler;



            scaler.SetDpi (96);
            window.OnCreate();
            window.Layout (RECT { 0, 0, 1400, 900 }, scaler);

            Assert::IsTrue (window.GetDockSite()->EditPaneLayout().AutoHide (DebuggerLayout::kRegisters, DxuiDockSide::Right));
            window.ClosePane (DebuggerLayout::kRegisters);

            window.ShowPane (DebuggerLayout::kRegisters);

            Assert::IsTrue  (window.GetDockSite()->GetPaneLayout().IsDocked     (DebuggerLayout::kRegisters));
            Assert::IsFalse (window.GetDockSite()->GetPaneLayout().IsAutoHidden (DebuggerLayout::kRegisters));
        }


        TEST_METHOD (TheConsoleCommandLineHasTheFocusWhenTheWindowOpens)
        {
            CassoTheme      theme  = CassoTheme::MakeSkeuomorphic();
            StartupHost     host;
            StartupWindow   window (theme, host);
            DxuiDpiScaler   scaler;



            scaler.SetDpi (96);
            window.OnCreate();
            window.Layout (RECT { 0, 0, 1400, 900 }, scaler);

            Assert::IsTrue (window.GetFocused() == window.GetConsolePane().GetCommandLine().GetBox(), L"the console's command line has the focus");
        }


        static void  OpenWindow (StartupWindow & window)
        {
            DxuiDpiScaler  scaler;



            scaler.SetDpi (96);
            window.OnCreate();
            window.Layout (RECT { 0, 0, 1400, 900 }, scaler);
        }


        static std::string  MakeLayoutWithTraceInFront()
        {
            DxuiPaneLayout  saved = DebuggerLayout::Restore (std::wstring());



            Assert::IsTrue (saved.Activate (DebuggerLayout::kTrace), L"the trace pane shares the console's group");
            return SourcePathList::WideToUtf8 (saved.ToText());
        }


        static void  AssertPaneHasTheFocus (StartupWindow & window, const std::wstring & pane)
        {
            IDxuiControl  * focused = window.GetFocused();
            bool            isMain  = false;



            Assert::IsNotNull (focused, L"some control has the focus");

            isMain = dynamic_cast<DxuiListView *> (focused) != nullptr || dynamic_cast<DxuiHexView *> (focused) != nullptr || dynamic_cast<DxuiTextView *> (focused) != nullptr;

            Assert::AreEqual (pane, window.GetPaneOfControl (focused),                  L"the saved pane has the focus");
            Assert::AreEqual (pane, GetActive (window.GetDockSite()->GetPaneLayout().GetRoot(), pane), L"its tab is in front");
            Assert::IsTrue   (isMain,                                                   L"the pane's main control");
            Assert::IsTrue   (focused->IsVisible(),                                     L"a control that shows");
        }


        static void  AssertConsoleHasTheFocus (StartupWindow & window)
        {
            Assert::AreEqual (std::wstring (DebuggerLayout::kConsole), GetActive (window.GetDockSite()->GetPaneLayout().GetRoot(), DebuggerLayout::kConsole), L"the console tab is in front");
            Assert::IsTrue   (window.GetFocused() == window.GetConsolePane().GetCommandLine().GetBox(), L"the console's command line has the focus");
            Assert::IsTrue   (window.GetConsolePane().GetCommandLine().GetBox()->IsVisible(),          L"the command line shows");
        }


        TEST_METHOD (TheSavedListPaneHasTheFocusWhenTheWindowOpens)
        {
            CassoTheme      theme  = CassoTheme::MakeSkeuomorphic();
            StartupHost     host;
            StartupWindow   window (theme, host);



            host.focusedPane = "registers";

            OpenWindow (window);

            AssertPaneHasTheFocus (window, DebuggerLayout::kRegisters);
        }


        TEST_METHOD (TheSavedPaneBehindAnotherTabComesForwardWithTheFocus)
        {
            CassoTheme      theme  = CassoTheme::MakeSkeuomorphic();
            StartupHost     host;
            StartupWindow   window (theme, host);



            host.layout      = MakeLayoutWithTraceInFront();
            host.focusedPane = "watches";

            OpenWindow (window);

            AssertPaneHasTheFocus (window, DebuggerLayout::kWatches);
            Assert::AreEqual (std::wstring (DebuggerLayout::kTrace), GetActive (window.GetDockSite()->GetPaneLayout().GetRoot(), DebuggerLayout::kConsole), L"another group keeps its saved tab");
        }


        TEST_METHOD (TheSavedDisassemblyViewHasTheFocusWhenTheWindowOpens)
        {
            CassoTheme      theme  = CassoTheme::MakeSkeuomorphic();
            StartupHost     host;
            StartupWindow   window (theme, host);



            host.focusedPane = "code";

            OpenWindow (window);

            AssertPaneHasTheFocus (window, DebuggerLayout::kCode);
        }


        TEST_METHOD (TheSavedConsoleComesForwardWithItsCommandLineFocused)
        {
            CassoTheme      theme  = CassoTheme::MakeSkeuomorphic();
            StartupHost     host;
            StartupWindow   window (theme, host);



            host.layout      = MakeLayoutWithTraceInFront();
            host.focusedPane = "console";

            OpenWindow (window);

            AssertConsoleHasTheFocus (window);
        }


        TEST_METHOD (WithNothingSavedTheConsoleComesForwardWithItsCommandLineFocused)
        {
            CassoTheme      theme  = CassoTheme::MakeSkeuomorphic();
            StartupHost     host;
            StartupWindow   window (theme, host);



            host.layout = MakeLayoutWithTraceInFront();

            OpenWindow (window);

            AssertConsoleHasTheFocus (window);
        }


        TEST_METHOD (ASavedPaneThatIsGoneFallsBackToTheConsole)
        {
            CassoTheme      theme         = CassoTheme::MakeSkeuomorphic();
            StartupHost     closedHost;
            StartupHost     unknownHost;
            auto            closedWindow  = std::make_unique<StartupWindow> (theme, closedHost);    // heap: two windows overflow the frame (C6262)
            auto            unknownWindow = std::make_unique<StartupWindow> (theme, unknownHost);



            closedHost.layout       = MakeLayoutWithTraceInFront();
            closedHost.focusedPane  = "memory3";
            unknownHost.layout      = MakeLayoutWithTraceInFront();
            unknownHost.focusedPane = "nosuchpane";

            OpenWindow (*closedWindow);
            OpenWindow (*unknownWindow);

            AssertConsoleHasTheFocus (*closedWindow);
            AssertConsoleHasTheFocus (*unknownWindow);
        }


        TEST_METHOD (ClosingTheWindowSavesThePaneWithTheFocus)
        {
            CassoTheme      theme  = CassoTheme::MakeSkeuomorphic();
            StartupHost     host;
            StartupWindow   window (theme, host);



            OpenWindow (window);

            window.FocusControl (window.GetRegistersPane().GetList());
            window.OnWindowClose();

            Assert::AreEqual (std::string ("registers"), host.focusedPane);
        }
    };
}
