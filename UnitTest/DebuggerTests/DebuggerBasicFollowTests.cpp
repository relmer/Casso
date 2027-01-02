#include "Pch.h"

#include "CaptureTests/FakeHostDialogs.h"
#include "Ui/Chrome/CassoTheme.h"
#include "Ui/Debugger/DebuggerLayout.h"
#include "Ui/Debugger/DebuggerWindow.h"

#include "CppUnitTest.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





namespace DebuggerBasicFollowTests
{
    ////////////////////////////////////////////////////////////////////////////////
    //
    //  QuietDebuggerHost
    //
    //  A host that adds the echo of every action the window runs to commands.
    //
    ////////////////////////////////////////////////////////////////////////////////

    class QuietDebuggerHost : public IDebuggerWindowHost
    {
    public:
        void  RunDebuggerCommand      (const std::string & line)                 override { commands.push_back (line); }
        void  PauseDebugger           ()                                         override {}
        void  SetDebuggerCodeLines    (int, int)                                 override {}
        void  SetDebuggerCodeAddress  (std::optional<Word>, int)                 override {}
        void  SetDebuggerCodeTop      (Word, int)                                override {}
        void  SetDebuggerFollowView   (int)                                      override {}
        void  CloseDebuggerCodeView   (int)                                      override {}
        void  SetDebuggerMemoryWindow (int, std::optional<Word>)                 override {}
        void  SetDebuggerTraceTop     (std::optional<uint64_t>)                  override {}
        void  GoToDebuggerMemory      (int, const std::string & text)            override { goTos.push_back (text); }
        void  ScrollDebuggerCode      (int, int)                                 override {}
        void  OnDebuggerWindowClosed  ()                                         override {}
        void  SetDebuggerKeyScheme    (const std::string &)                      override {}
        void  SetDebuggerLayout       (const std::string &)                      override {}
        void  SetDebuggerOpenViews    (const std::string &)                      override {}
        void  SetDebuggerPlacement    (const RECT &)                             override {}

        void  RunDebuggerCommandInMode (const std::string &, CommandMode) override {}
        void  RunDebuggerAction       (const DebuggerAction & action)   override { commands.push_back (action.echo); }

        bool  TakeDebuggerUpdate (std::shared_ptr<const DebuggerViewSnapshot> &, std::vector<std::string> &) override { return false; }
        bool  TryGetDebuggerPlacement (RECT &)                                   override { return false; }

        IHostDialogs &  GetHostDialogs()         noexcept override { return m_dialogs; }
        std::string     GetDebuggerKeyScheme()            override { return {}; }
        std::string     GetDebuggerLayout()               override { return {}; }
        std::string     GetDebuggerOpenViews()            override { return {}; }

        SourceLookup  FindDebuggerSource         (const DebugSourceFile &, const std::wstring &, const std::string &)                     override { return {}; }
        SourceLookup  MatchDroppedDebuggerSource (const std::vector<DebugSourceFile> &, const std::wstring &, const std::string &, int &) override { return {}; }

        std::vector<std::string>  goTos;
        std::vector<std::string>  commands;

    private:
        FakeHostDialogs  m_dialogs;
    };







    ////////////////////////////////////////////////////////////////////////////////
    //
    //  FollowWindow
    //
    //  The debugger window with its controls built and no HWND.
    //
    ////////////////////////////////////////////////////////////////////////////////

    class FollowWindow : public DebuggerWindow
    {
    public:
        FollowWindow (const CassoTheme & theme, IDebuggerWindowHost & host)
        {
            m_look.SetTheme (&theme);
            m_host  = &host;
        }

        using DebuggerWindow::OnCreate;
        using DebuggerWindow::Layout;
        using DebuggerWindow::TakeSnapshot;
        using DebuggerWindow::IsPaneShown;
        using DebuggerWindow::FocusControl;
        using DebuggerWindow::GetConsolePane;
        using DebuggerWindow::GetPaneOfFocus;
        using DebuggerWindow::ShowPane;
        using DebuggerWindow::ClosePane;
        using DebuggerWindow::FindPaneForTest;
    };





    ////////////////////////////////////////////////////////////////////////////////
    //
    //  BasicFollowTests
    //
    //  The BASIC program pane comes forward when the machine stops in the
    //  interpreter while a program runs, and when a BASIC line breakpoint is
    //  set.
    //
    ////////////////////////////////////////////////////////////////////////////////

    TEST_CLASS (BasicFollowTests)
    {
    public:

        static std::shared_ptr<DebuggerViewSnapshot> MakeSnapshot (bool isPaused, Word pc, std::optional<Word> line)
        {
            auto                              snapshot = std::make_shared<DebuggerViewSnapshot>();
            DebuggerViewSnapshot::BasicState  basic;



            basic.isApplesoft  = true;
            basic.hasProgram   = true;
            basic.line         = line;
            snapshot->isPaused = isPaused;
            snapshot->pc       = pc;
            snapshot->basic    = basic;
            return snapshot;
        }



        static DebuggerViewSnapshot::BreakpointLine MakeBasicBreakpoint (int id, Word line)
        {
            DebuggerViewSnapshot::BreakpointLine  bp;



            bp.id           = id;
            bp.address      = line;
            bp.info.kind    = BreakpointKind::BasicLine;
            bp.info.address = line;
            return bp;
        }



        TEST_METHOD (AStopInTheInterpreterBringsTheProgramForward)
        {
            CassoTheme         theme  = CassoTheme::MakeSkeuomorphic();
            QuietDebuggerHost  host;
            FollowWindow       window (theme, host);
            DxuiDpiScaler      scaler;



            scaler.SetDpi (96);
            window.OnCreate();
            window.Layout (RECT { 0, 0, 1100, 840 }, scaler);
            window.TakeSnapshot (MakeSnapshot (false, 0xD81D, 10));

            Assert::IsFalse (window.IsPaneShown (DebuggerLayout::kBasicProgram), L"closed while the program runs");

            window.TakeSnapshot (MakeSnapshot (true, 0xD81D, 10));

            Assert::IsTrue (window.IsPaneShown (DebuggerLayout::kBasicProgram), L"the stop opens it");
        }



        //  The BASIC variables open with the program, behind the tab in front,
        //  and stay closed at a later stop once the user closes them.
        TEST_METHOD (AStopInTheInterpreterOpensTheBasicVariablesBehind)
        {
            CassoTheme         theme   = CassoTheme::MakeSkeuomorphic();
            QuietDebuggerHost  host;
            FollowWindow       window  (theme, host);
            DxuiDpiScaler      scaler;
            auto               stopped = MakeSnapshot (true, 0xD81D, 10);



            stopped->basic->hasValues = true;
            stopped->basic->variables = { { "A", BasicType::Real, 0, "1.5" }, { "N$", BasicType::String, 0, "KIM" } };

            scaler.SetDpi (96);
            window.OnCreate();
            window.Layout (RECT { 0, 0, 1100, 840 }, scaler);
            window.TakeSnapshot (MakeSnapshot (false, 0xD81D, 10));

            Assert::IsFalse (window.IsPaneShown (DebuggerLayout::kBasicVariables), L"closed until a stop");

            window.TakeSnapshot (stopped);

            Assert::IsTrue   (window.IsPaneShown (DebuggerLayout::kBasicVariables), L"the stop opens them");
            Assert::IsFalse  (window.FindPaneForTest (DebuggerLayout::kBasicVariables)->GetContent()->IsVisible(), L"behind the tab in front");
            Assert::AreEqual (2, window.FindPaneForTest (DebuggerLayout::kBasicVariables)->GetLists()[0]->GetRowCount());
            Assert::AreEqual (std::wstring (L"N$"), window.FindPaneForTest (DebuggerLayout::kBasicVariables)->GetLists()[0]->GetCellsOfRow (1)[1].text);

            window.ClosePane    (DebuggerLayout::kBasicVariables);
            window.TakeSnapshot (MakeSnapshot (false, 0xD81D, 10));
            window.TakeSnapshot (MakeSnapshot (true, 0xD81D, 10));

            Assert::IsFalse (window.IsPaneShown (DebuggerLayout::kBasicVariables), L"the user closed them");
        }



        //  An instruction step and a breakpoint on an address are machine-level
        //  stops, so they don't open the program, though the PC is in the
        //  interpreter. A BASIC line's breakpoint does.
        TEST_METHOD (OnlyABasicStopInTheInterpreterBringsTheProgramForward)
        {
            CassoTheme         theme  = CassoTheme::MakeSkeuomorphic();
            QuietDebuggerHost  host;
            FollowWindow       window (theme, host);
            DxuiDpiScaler      scaler;
            auto               step   = MakeSnapshot (true, 0xE911, 10);
            auto               at     = MakeSnapshot (true, 0xE911, 10);
            auto               basic  = MakeSnapshot (true, 0xD81D, 10);



            step->stopReason     = StopReason::Step;
            at->stopReason       = StopReason::Breakpoint;
            at->stopBreakpoint   = 7;
            basic->stopReason    = StopReason::Breakpoint;
            basic->stopBreakpoint = 8;
            basic->breakpoints   = { MakeBasicBreakpoint (8, 10) };

            scaler.SetDpi (96);
            window.OnCreate();
            window.Layout (RECT { 0, 0, 1100, 840 }, scaler);

            window.TakeSnapshot (MakeSnapshot (false, 0xD81D, 10));
            window.TakeSnapshot (step);
            Assert::IsFalse (window.IsPaneShown (DebuggerLayout::kBasicProgram), L"an instruction step");

            window.TakeSnapshot (MakeSnapshot (false, 0xD81D, 10));
            window.TakeSnapshot (at);
            Assert::IsFalse (window.IsPaneShown (DebuggerLayout::kBasicProgram), L"a breakpoint on an address");

            window.TakeSnapshot (MakeSnapshot (false, 0xD81D, 10));
            window.TakeSnapshot (basic);
            Assert::IsTrue (window.IsPaneShown (DebuggerLayout::kBasicProgram), L"a BASIC line's breakpoint");
        }



        //  At a stop in the interpreter, the focus the console had moves to
        //  the program pane, where the steps are BASIC's, not the disassembly.
        TEST_METHOD (AStopInTheInterpreterFocusesTheProgram)
        {
            CassoTheme         theme  = CassoTheme::MakeSkeuomorphic();
            QuietDebuggerHost  host;
            FollowWindow       window (theme, host);
            DxuiDpiScaler      scaler;



            scaler.SetDpi (96);
            window.OnCreate();
            window.Layout (RECT { 0, 0, 1100, 840 }, scaler);
            window.TakeSnapshot (MakeSnapshot (false, 0xD81D, 10));
            window.FocusControl (window.GetConsolePane().GetCommandLine().GetBox());
            window.TakeSnapshot (MakeSnapshot (true, 0xD81D, 10));

            Assert::AreEqual (std::wstring (DebuggerLayout::kBasicProgram), window.GetPaneOfFocus());
        }



        //  A pause or a step in the interpreter brings the program forward, but
        //  the focus stays in the Trace pane. A BASIC line's breakpoint moves it.
        TEST_METHOD (OnlyABreakpointMovesTheFocusFromTheTrace)
        {
            CassoTheme         theme  = CassoTheme::MakeSkeuomorphic();
            QuietDebuggerHost  host;
            FollowWindow       window (theme, host);
            DxuiDpiScaler      scaler;
            auto               basic  = MakeSnapshot (true, 0xD81D, 10);



            basic->stopReason     = StopReason::Breakpoint;
            basic->stopBreakpoint = 8;
            basic->breakpoints    = { MakeBasicBreakpoint (8, 10) };

            scaler.SetDpi (96);
            window.OnCreate();
            window.Layout (RECT { 0, 0, 1100, 840 }, scaler);
            window.TakeSnapshot (MakeSnapshot (false, 0xD81D, 10));
            window.ShowPane     (DebuggerLayout::kTrace);
            window.TakeSnapshot (MakeSnapshot (true, 0xD81D, 10));

            Assert::IsTrue   (window.IsPaneShown (DebuggerLayout::kBasicProgram), L"the pause opens the program");
            Assert::AreEqual (std::wstring (DebuggerLayout::kTrace), window.GetPaneOfFocus(), L"the pause");

            window.TakeSnapshot (MakeSnapshot (false, 0xD81D, 10));
            window.TakeSnapshot (basic);

            Assert::AreEqual (std::wstring (DebuggerLayout::kBasicProgram), window.GetPaneOfFocus(), L"the breakpoint");
        }



        TEST_METHOD (AStopInMachineCodeLeavesTheProgramClosed)
        {
            CassoTheme         theme  = CassoTheme::MakeSkeuomorphic();
            QuietDebuggerHost  host;
            FollowWindow       window (theme, host);
            DxuiDpiScaler      scaler;



            scaler.SetDpi (96);
            window.OnCreate();
            window.Layout (RECT { 0, 0, 1100, 840 }, scaler);
            window.TakeSnapshot (MakeSnapshot (false, 0x0300, 10));
            window.TakeSnapshot (MakeSnapshot (true,  0x0300, 10));

            Assert::IsFalse (window.IsPaneShown (DebuggerLayout::kBasicProgram), L"a CALLed routine's stop leaves the code view in front");
        }



        TEST_METHOD (ANewBasicLineBreakpointBringsTheProgramForward)
        {
            CassoTheme         theme  = CassoTheme::MakeSkeuomorphic();
            QuietDebuggerHost  host;
            FollowWindow       window (theme, host);
            DxuiDpiScaler      scaler;
            auto               set    = MakeSnapshot (false, 0x0300, std::nullopt);



            set->breakpoints = { MakeBasicBreakpoint (0, 100) };

            scaler.SetDpi (96);
            window.OnCreate();
            window.Layout (RECT { 0, 0, 1100, 840 }, scaler);
            window.TakeSnapshot (MakeSnapshot (false, 0x0300, std::nullopt));

            Assert::IsFalse (window.IsPaneShown (DebuggerLayout::kBasicProgram));

            window.TakeSnapshot (set);

            Assert::IsTrue (window.IsPaneShown (DebuggerLayout::kBasicProgram), L"the new breakpoint opens it");
        }



        TEST_METHOD (ABreakpointInTheFirstSnapshotLeavesTheProgramClosed)
        {
            CassoTheme         theme  = CassoTheme::MakeSkeuomorphic();
            QuietDebuggerHost  host;
            FollowWindow       window (theme, host);
            DxuiDpiScaler      scaler;
            auto               first  = MakeSnapshot (false, 0x0300, std::nullopt);



            first->breakpoints = { MakeBasicBreakpoint (0, 100) };

            scaler.SetDpi (96);
            window.OnCreate();
            window.Layout (RECT { 0, 0, 1100, 840 }, scaler);
            window.TakeSnapshot (first);

            Assert::IsFalse (window.IsPaneShown (DebuggerLayout::kBasicProgram), L"a project's breakpoints are not new");
        }
    };
}
