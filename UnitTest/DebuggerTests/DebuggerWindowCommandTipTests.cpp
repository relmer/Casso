#include "Pch.h"

#include "DebuggerTests/ClassicDebuggerLayout.h"

#include "CaptureTests/FakeHostDialogs.h"
#include "Ui/Chrome/CassoTheme.h"
#include "Ui/Debugger/DebuggerWindow.h"

#include "CppUnitTest.h"
#include "Ui/Debugger/DebuggerCommands.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





namespace DebuggerCommandTipTests
{
    ////////////////////////////////////////////////////////////////////////////////
    //
    //  TipHost
    //
    //  A host that does nothing; the tests read only the window's own state.
    //
    ////////////////////////////////////////////////////////////////////////////////

    class TipHost : public IDebuggerWindowHost
    {
    public:
        void  RunDebuggerCommand       (const std::string &)                      override {}
        void  RunDebuggerCommandInMode (const std::string &, CommandMode)         override {}
        void  RunDebuggerAction        (const DebuggerAction &)                   override {}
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

        bool  TakeDebuggerUpdate (std::shared_ptr<const DebuggerViewSnapshot> &, std::vector<std::string> &) override { return false; }
        bool  TryGetDebuggerPlacement (RECT &)                                   override { return false; }

        IHostDialogs &  GetHostDialogs()         noexcept override { return dialogs; }
        std::string     GetDebuggerKeyScheme()            override { return {}; }
        std::string     GetDebuggerLayout()               override { return ClassicDebuggerLayout::MakeText(); }
        std::string     GetDebuggerOpenViews()            override { return {}; }

        SourceLookup  FindDebuggerSource         (const DebugSourceFile &, const std::wstring &, const std::string &)                     override { return {}; }
        SourceLookup  MatchDroppedDebuggerSource (const std::vector<DebugSourceFile> &, const std::wstring &, const std::string &, int &) override { return {}; }

        FakeHostDialogs  dialogs;
    };





    ////////////////////////////////////////////////////////////////////////////////
    //
    //  TipWindow
    //
    //  The debugger window with its controls built and no HWND.
    //
    ////////////////////////////////////////////////////////////////////////////////

    class TipWindow : public DebuggerWindow
    {
    public:
        TipWindow (const CassoTheme & theme, IDebuggerWindowHost & host)
        {
            m_look.SetTheme (&theme);
            m_host  = &host;
        }

        using DebuggerWindow::OnCreate;
        using DebuggerWindow::Layout;
        using DebuggerWindow::OnMouse;
        using DebuggerWindow::GetCommandBar;
        using DebuggerWindow::GetMenuBar;
        using DebuggerWindow::GetTooltip;
        using DebuggerWindow::TickTooltip;
        using DebuggerWindow::GetMouseRouter;
        using DebuggerWindow::GetCodeList;
        using DebuggerWindow::GetFloatingPanes;
    };





    ////////////////////////////////////////////////////////////////////////////////
    //
    //  DebuggerWindowCommandTipTests
    //
    //  A command bar button shows its tip when the pointer rests on it, and
    //  no tip is left over a menu that opens.
    //
    ////////////////////////////////////////////////////////////////////////////////

    TEST_CLASS (DebuggerWindowCommandTipTests)
    {
    public:

        static constexpr int  kWidth  = 1400;
        static constexpr int  kHeight = 900;


        static void  Move (TipWindow & window, POINT at)
        {
            DxuiMouseEvent  ev;



            ev.kind        = DxuiMouseEventKind::Move;
            ev.positionDip = at;

            (void) window.OnMouse (ev);
        }


        static POINT  GetCenter (const RECT & rect)
        {
            return POINT { (rect.left + rect.right) / 2, (rect.top + rect.bottom) / 2 };
        }


        TEST_METHOD (RestingOnBreakAsksForItsTip)
        {
            CassoTheme     theme = CassoTheme::MakeSkeuomorphic();
            TipHost        host;
            TipWindow      window (theme, host);
            DxuiDpiScaler  scaler;
            RECT           brk   = {};



            scaler.SetDpi (96);
            window.OnCreate();
            window.Layout (RECT { 0, 0, kWidth, kHeight }, scaler);

            Assert::IsTrue (window.GetCommandBar()->TryGetEntryRect (DebuggerCommands::kRunOrPause, brk));

            Move (window, GetCenter (brk));

            Assert::IsTrue  (window.GetTooltip().WantsTick(), L"no tip pending over Break");
        }


        TEST_METHOD (OpeningAMenuDropsThePendingTip)
        {
            CassoTheme       theme = CassoTheme::MakeSkeuomorphic();
            TipHost          host;
            TipWindow        window (theme, host);
            DxuiDpiScaler    scaler;
            RECT             brk   = {};
            RECT             file  = {};
            DxuiMouseEvent   press;



            scaler.SetDpi (96);
            window.OnCreate();
            window.Layout (RECT { 0, 0, kWidth, kHeight }, scaler);

            Assert::IsTrue (window.GetCommandBar()->TryGetEntryRect (DebuggerCommands::kRunOrPause, brk));

            Move (window, GetCenter (brk));
            Assert::IsTrue (window.GetTooltip().WantsTick(), L"no tip pending over Break");

            file              = window.GetMenuBar()->GetMenuRect (0);
            press.kind        = DxuiMouseEventKind::Down;
            press.button      = DxuiMouseButton::Left;
            press.positionDip = GetCenter (file);

            (void) window.OnMouse (press);

            Assert::IsTrue  (window.GetMenuBar()->IsOpen(), L"File did not open");
            Assert::IsFalse (window.GetTooltip().WantsTick(), L"a tip is still on its way over the open menu");
            Assert::IsFalse (window.GetTooltip().IsVisible());

            Move (window, GetCenter (brk));

            Assert::IsFalse (window.GetTooltip().WantsTick(), L"a tip started while the menu is open");
        }


        //  A press on a button hides its tip at once, since the button may
        //  open a dialog the tip would stay over.
        TEST_METHOD (APressOnAButtonHidesItsTip)
        {
            CassoTheme       theme = CassoTheme::MakeSkeuomorphic();
            TipHost          host;
            TipWindow        window (theme, host);
            DxuiDpiScaler    scaler;
            RECT             brk   = {};
            DxuiMouseEvent   press;



            scaler.SetDpi (96);
            window.OnCreate();
            window.Layout (RECT { 0, 0, kWidth, kHeight }, scaler);

            Assert::IsTrue (window.GetCommandBar()->TryGetEntryRect (DebuggerCommands::kRunOrPause, brk));

            Move (window, GetCenter (brk));
            (void) window.TickTooltip ((int64_t) GetTickCount64() + 10000);
            Assert::IsTrue (window.GetTooltip().IsVisible(), L"no tip over Break");

            press.kind        = DxuiMouseEventKind::Down;
            press.button      = DxuiMouseButton::Left;
            press.positionDip = GetCenter (brk);
            (void) window.OnMouse (press);

            Assert::IsFalse (window.GetTooltip().IsVisible(), L"the tip outlasted the press");
        }


        //  The pointer leaving the window, for another of the app's windows,
        //  closes the tip, since the window then gets no more moves.
        TEST_METHOD (LeavingTheWindowClosesItsTip)
        {
            CassoTheme       theme  = CassoTheme::MakeSkeuomorphic();
            TipHost          host;
            TipWindow        window (theme, host);
            DxuiDpiScaler    scaler;
            RECT             brk    = {};



            scaler.SetDpi (96);
            window.OnCreate();
            window.Layout (RECT { 0, 0, kWidth, kHeight }, scaler);

            Assert::IsTrue (window.GetCommandBar()->TryGetEntryRect (DebuggerCommands::kRunOrPause, brk));

            Move (window, GetCenter (brk));
            (void) window.TickTooltip ((int64_t) GetTickCount64() + 10000);
            Assert::IsTrue (window.GetTooltip().IsVisible(), L"no tip over Break");

            window.GetMouseRouter().SendMouseLeave();
            (void) window.TickTooltip ((int64_t) GetTickCount64() + 20000);

            Assert::IsFalse (window.GetTooltip().IsVisible(), L"the tip outlasted the pointer leaving the window");
        }



        //  A point in a floating window is tested only against the controls
        //  of the panes in that window. The debugger window's controls lie at
        //  the same pixels of the debugger window, and a tip of theirs, even
        //  one that would answer anywhere, never opens over the floating
        //  window.
        //  The source pane's heat tip did, over a floating Mockingboard panel.
        TEST_METHOD (AFloatingWindowsPointFindsNoneOfTheDebuggerWindowsControls)
        {
            CassoTheme       theme  = CassoTheme::MakeSkeuomorphic();
            TipHost          host;
            TipWindow        window (theme, host);
            DxuiDpiScaler    scaler;
            DxuiListView   * list   = nullptr;
            POINT            at     = {};



            scaler.SetDpi (96);
            window.OnCreate();
            window.Layout (RECT { 0, 0, kWidth, kHeight }, scaler);

            list = window.GetCodeList (0);
            at   = GetCenter (list->GetBounds());

            list->SetTipFn ([] (POINT clientPx, DxuiTip & tip)
            {
                tip.text      = L"Disassembly";
                tip.anchor    = RECT { clientPx.x, clientPx.y, clientPx.x + 1, clientPx.y + 1 };
                tip.placement = DxuiTip::Placement::FollowPointer;
                return true;
            });

            Move (window, at);
            Assert::IsTrue   (window.GetTooltip().IsVisible(), L"no tip over the disassembly in the debugger window");
            Assert::AreEqual (std::wstring (L"Disassembly"), window.GetTooltip().GetText());

            window.GetMouseRouter().SendMouseLeave();
            (void) window.TickTooltip ((int64_t) GetTickCount64() + 20000);
            Assert::IsFalse (window.GetTooltip().IsVisible());

            {
                FloatingPanes::RouteScope  scope (window.GetFloatingPanes(), DebuggerLayout::kRegisters);

                Move (window, at);
            }

            Assert::IsFalse (window.GetTooltip().IsVisible(), L"the docked disassembly's tip over another window");
        }


        //  A menu opened by a press the window did not route, as a pane bar's
        //  drop-down is, has no tip over it once the tip's delay runs out.
        TEST_METHOD (ATipDueWhileAMenuIsOpenNeverAppears)
        {
            CassoTheme       theme = CassoTheme::MakeSkeuomorphic();
            TipHost          host;
            TipWindow        window (theme, host);
            DxuiDpiScaler    scaler;
            RECT             brk   = {};



            scaler.SetDpi (96);
            window.OnCreate();
            window.Layout (RECT { 0, 0, kWidth, kHeight }, scaler);

            Assert::IsTrue (window.GetCommandBar()->TryGetEntryRect (DebuggerCommands::kRunOrPause, brk));

            Move (window, GetCenter (brk));
            Assert::IsTrue (window.GetTooltip().WantsTick(), L"no tip pending over Break");

            window.GetMenuBar()->Open (0, false);
            (void) window.TickTooltip ((int64_t) GetTickCount64() + 10000);

            Assert::IsTrue  (window.GetMenuBar()->IsOpen(), L"File did not open");
            Assert::IsFalse (window.GetTooltip().IsVisible(), L"the tip appeared over the open menu");
        }
    };
}
