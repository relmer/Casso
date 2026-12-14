#include "Pch.h"

#include "CaptureTests/FakeHostDialogs.h"
#include "Core/TextEncoding.h"
#include "Ui/Chrome/CassoTheme.h"
#include "Ui/Debugger/DebuggerLayout.h"
#include "Ui/Debugger/DebuggerWindow.h"

#include "CppUnitTest.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





namespace DebuggerTabFocusTests
{
    ////////////////////////////////////////////////////////////////////////////////
    //
    //  TabFocusHost
    //
    //  A host that keeps nothing and answers every question with nothing.
    //
    ////////////////////////////////////////////////////////////////////////////////

    class TabFocusHost : public IDebuggerWindowHost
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

        void  RunDebuggerCommandInMode (const std::string &, CommandMode) override {}

        bool  TakeDebuggerUpdate (std::shared_ptr<const DebuggerViewSnapshot> &, std::vector<std::string> &) override { return false; }
        bool  TryGetDebuggerPlacement (RECT &)                                   override { return false; }

        IHostDialogs &  GetHostDialogs()         noexcept override { return m_dialogs; }
        std::string     GetDebuggerKeyScheme()            override { return {}; }
        std::string     GetDebuggerLayout()               override { return {}; }
        std::string     GetDebuggerOpenViews()            override { return {}; }

        SourceLookup  FindDebuggerSource         (const DebugSourceFile &, const std::wstring &, const std::string &)                     override { return {}; }
        SourceLookup  MatchDroppedDebuggerSource (const std::vector<DebugSourceFile> &, const std::wstring &, const std::string &, int &) override { return {}; }

    private:
        FakeHostDialogs  m_dialogs;
    };





    ////////////////////////////////////////////////////////////////////////////////
    //
    //  TabFocusWindow
    //
    //  The debugger window with its controls built and no HWND.
    //
    ////////////////////////////////////////////////////////////////////////////////

    class TabFocusWindow : public DebuggerWindow
    {
    public:
        TabFocusWindow (const CassoTheme & theme, IDebuggerWindowHost & host)
        {
            m_look.SetTheme (&theme);
            m_host  = &host;
        }

        using DebuggerWindow::OnCreate;
        using DebuggerWindow::Layout;
        using DebuggerWindow::OnMouse;
        using DebuggerWindow::FocusControl;
        using DebuggerWindow::GetConsolePane;
        using DebuggerWindow::GetPaneOfFocus;
        using DebuggerWindow::OnKey;

        using DebuggerWindow::GetFocused;

        void  PressTab (bool shift)
        {
            DxuiKeyEvent  ev = {};

            ev.kind  = DxuiKeyEventKind::Down;
            ev.vk    = VK_TAB;
            ev.shift = shift;
            (void) OnKey (ev);
        }

        DxuiDockSite * FindDockSite()
        {
            for (size_t i = 0; i < GetChildCount(); i++)
            {
                if (auto * site = dynamic_cast<DxuiDockSite *> (GetChild (i)))
                {
                    return site;
                }
            }

            return nullptr;
        }

        void  Click (POINT pointDip)
        {
            DxuiMouseEvent  ev = {};

            ev.positionDip = pointDip;
            ev.button      = DxuiMouseButton::Left;
            ev.kind        = DxuiMouseEventKind::Down;
            (void) OnMouse (ev);

            ev.kind = DxuiMouseEventKind::Up;
            (void) OnMouse (ev);
        }
    };





    ////////////////////////////////////////////////////////////////////////////////
    //
    //  DebuggerWindowTabFocusTests
    //
    //  A press on a pane's tab gives that pane the focus, as a press inside it
    //  does, so its group draws the focus outline.
    //
    ////////////////////////////////////////////////////////////////////////////////

    TEST_CLASS (DebuggerWindowTabFocusTests)
    {
    public:

        TEST_METHOD (APressOnAnotherPanesTabFocusesThatPane)
        {
            CassoTheme       theme  = CassoTheme::MakeSkeuomorphic();
            TabFocusHost     host;
            TabFocusWindow   window (theme, host);
            DxuiDpiScaler    scaler;
            DxuiDockSite   * site   = nullptr;
            int              tried  = 0;



            scaler.SetDpi (96);
            window.OnCreate();
            window.Layout (RECT { 0, 0, 1400, 900 }, scaler);
            window.FocusControl (window.GetConsolePane().GetCommandLine().GetBox());

            site = window.FindDockSite();
            Assert::IsNotNull (site, L"the dock site is one of the window's controls");
            Assert::AreEqual (std::wstring (DebuggerLayout::kConsole), window.GetPaneOfFocus(), L"the console starts with the focus");

            for (int y = 0; y < 900 && tried < 3; y += 3)
            {
                for (int x = 0; x < 1400 && tried < 3; x += 6)
                {
                    RECT          tab  = {};
                    std::wstring  tip;
                    std::wstring  pane = site->GetTabAt (POINT { x, y }, tab, tip);

                    if (pane.empty() || pane == window.GetPaneOfFocus())
                    {
                        continue;
                    }

                    window.Click (POINT { (tab.left + tab.right) / 2, (tab.top + tab.bottom) / 2 });
                    window.Layout (RECT { 0, 0, 1400, 900 }, scaler);

                    Assert::AreEqual (pane, window.GetPaneOfFocus(), std::format (L"a press on the {} tab", pane).c_str());
                    tried++;
                }
            }

            Assert::IsTrue (tried > 0, L"the layout shows at least one other pane's tab");
        }


        //  Tab runs through each pane's controls before the next pane's, the
        //  left column of panes before the right, and Shift+Tab walks the same
        //  stops in reverse.
        TEST_METHOD (TabRunsPaneByPaneAndShiftTabReversesIt)
        {
            CassoTheme                    theme  = CassoTheme::MakeSkeuomorphic();
            TabFocusHost                  host;
            TabFocusWindow                window (theme, host);
            DxuiDpiScaler                 scaler;
            std::vector<IDxuiControl *>   forward;
            std::vector<IDxuiControl *>   backward;
            std::vector<std::wstring>     panes;
            IDxuiControl                * start  = nullptr;
            DxuiDockSite                  * site   = nullptr;
            std::vector<POINT>            placed;
            auto                          IsAhead = [] (POINT lhs, POINT rhs) { return (lhs.y != rhs.y) ? lhs.y < rhs.y : lhs.x < rhs.x; };



            scaler.SetDpi (96);
            window.OnCreate();
            window.Layout (RECT { 0, 0, 1400, 900 }, scaler);
            window.FocusControl (window.GetConsolePane().GetCommandLine().GetBox());
            start = window.GetFocused();

            //  A control with stops inside it is in the walk once a stop.
            do
            {
                forward.push_back (window.GetFocused());

                if (panes.empty() || panes.back() != window.GetPaneOfFocus())
                {
                    panes.push_back (window.GetPaneOfFocus());
                }

                window.PressTab (false);
                window.Layout (RECT { 0, 0, 1400, 900 }, scaler);
            }
            while ((window.GetFocused() != start || forward.size() < 2) && forward.size() < 200);

            Assert::IsTrue (window.GetFocused() == start, L"the walk comes back to the command line");

            //  The walk starts at the command line, inside the console, so the
            //  console's other stops close the cycle.
            if (panes.size() > 1 && panes.front() == panes.back())
            {
                panes.pop_back();
            }

            for (const std::wstring & pane : panes)
            {
                Assert::AreEqual ((ptrdiff_t) 1, std::ranges::count (panes, pane), std::format (L"{} is reached once a walk", pane).c_str());
            }
            //  Reading order: by each pane's top, then its left edge, from the
            //  pane at the top left around to the walk's start.
            site = window.FindDockSite();
            Assert::IsNotNull (site, L"the dock site is one of the window's controls");

            for (const std::wstring & pane : panes)
            {
                RECT  rect = {};

                Assert::IsTrue (site->TryGetPaneGroupRect (pane, rect), std::format (L"{} is docked", pane).c_str());
                placed.push_back (POINT { rect.left, rect.top });
            }

            std::ranges::rotate (placed, std::ranges::min_element (placed, IsAhead));

            for (size_t i = 1; i < placed.size(); i++)
            {
                Assert::IsFalse (IsAhead (placed[i], placed[i - 1]), L"the panes go in reading order");
            }

            Assert::IsTrue (std::ranges::any_of (forward, [] (IDxuiControl * ctl) { return dynamic_cast<DxuiTabGroup *> (ctl) != nullptr; }),
                            L"a pane's tabs and title bar buttons are stops");
            Assert::IsTrue (std::ranges::any_of (forward, [] (IDxuiControl * ctl) { DxuiToolbar * bar = dynamic_cast<DxuiToolbar *> (ctl); return bar != nullptr && bar->HasKeyboardStops(); }),
                            L"a pane's toolbar is a stop");

            for (size_t i = 0; i < forward.size(); i++)
            {
                window.PressTab (true);
                window.Layout (RECT { 0, 0, 1400, 900 }, scaler);
                backward.push_back (window.GetFocused());
            }

            std::ranges::reverse (backward);
            Assert::IsTrue (backward == forward, L"Shift+Tab walks the same stops in reverse");
        }
    };
}
