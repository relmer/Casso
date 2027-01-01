#include "Pch.h"

#include "DebuggerTests/ClassicDebuggerLayout.h"

#include "CaptureTests/FakeHostDialogs.h"
#include "Core/TextEncoding.h"
#include "Ui/Chrome/CassoTheme.h"
#include "Ui/Debugger/DebuggerLayout.h"
#include "Ui/Debugger/DebuggerWindow.h"
#include "Ui/Debugger/Panes/BreakpointsPane.h"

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
        std::string     GetDebuggerLayout()               override { return ClassicDebuggerLayout::MakeText(); }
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
        using DebuggerWindow::GetColorKeys;
        using DebuggerWindow::GetPaneOfFocus;
        using DebuggerWindow::GetBreakpointsPane;
        using DebuggerWindow::OnKey;

        using DebuggerWindow::GetFocused;
        using DebuggerWindow::GetTooltip;
        using DebuggerWindow::GetMenuBar;
        using DebuggerWindow::OnKeyUp;

        void  Press (WPARAM vk, bool ctrl = false, bool shift = false)
        {
            DxuiKeyEvent  ev = {};

            ev.kind  = DxuiKeyEventKind::Down;
            ev.vk    = vk;
            ev.ctrl  = ctrl;
            ev.shift = shift;
            (void) OnKey (ev);
        }

        void  TapAlt()
        {
            DxuiKeyEvent  ev = {};

            ev.kind = DxuiKeyEventKind::Down;
            ev.vk   = VK_MENU;
            ev.alt  = true;
            (void) OnKey (ev);
            (void) OnKeyUp (VK_MENU, 0);
        }

        void  PressTab (bool shift)
        {
            DxuiKeyEvent  ev = {};

            ev.kind  = DxuiKeyEventKind::Down;
            ev.vk    = VK_TAB;
            ev.shift = shift;

            SetFocusCueVisible (true);   // as the key router does for a key that moves the focus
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


        //  A tap of Alt puts the focus on the first menu title. Escape closes an
        //  open menu, and its title has the focus. Ctrl+Tab steps from the
        //  menu bar through the toolbars and back.
        //  Ctrl+V with the focus on the console's output pastes into the
        //  command line, which takes the focus.
        TEST_METHOD (PasteInTheConsoleOutputGoesToTheCommandLine)
        {
            CassoTheme       theme  = CassoTheme::MakeSkeuomorphic();
            TabFocusHost     host;
            TabFocusWindow   window (theme, host);
            DxuiDpiScaler    scaler;



            scaler.SetDpi (96);
            window.OnCreate();
            window.Layout (RECT { 0, 0, 1400, 900 }, scaler);

            window.FocusControl (window.GetConsolePane().GetOutput().GetView());
            Assert::IsTrue (window.GetFocused() == window.GetConsolePane().GetOutput().GetView(), L"the output has the focus");

            window.Press ('V', true);

            Assert::IsTrue (window.GetFocused() == window.GetConsolePane().GetCommandLine().GetBox(), L"the command line");
        }


        TEST_METHOD (AltFocusesTheMenuBarAndCtrlTabStepsThroughTheToolbars)
        {
            CassoTheme       theme  = CassoTheme::MakeSkeuomorphic();
            TabFocusHost     host;
            TabFocusWindow   window (theme, host);
            DxuiDpiScaler    scaler;
            DxuiMenuBar    * bar    = nullptr;
            DxuiToolbar    * first  = nullptr;
            DxuiToolbar    * second = nullptr;



            scaler.SetDpi (96);
            window.OnCreate();
            window.Layout (RECT { 0, 0, 1400, 900 }, scaler);
            window.FocusControl (window.GetConsolePane().GetCommandLine().GetBox());
            bar = window.GetMenuBar();

            window.TapAlt();
            Assert::IsTrue   (bar->HasFocus(), L"a tap of Alt focuses the menu bar");
            Assert::AreEqual (0, bar->GetFocusedMenu(), L"on its first title");

            window.Press (VK_RIGHT);
            Assert::AreEqual (1, bar->GetFocusedMenu(), L"Right moves to the next title");

            window.Press (VK_DOWN);
            Assert::AreEqual (1, bar->OpenIndex(), L"Down opens the focused title's menu");

            window.Press (VK_ESCAPE);
            Assert::IsFalse  (bar->IsOpen(), L"Escape closes the menu");
            Assert::IsTrue   (bar->HasFocus(), L"and its title has the focus");
            Assert::AreEqual (1, bar->GetFocusedMenu());

            window.Press (VK_TAB, true);
            first = dynamic_cast<DxuiToolbar *> (window.GetFocused());
            Assert::IsFalse  (bar->HasFocus(), L"Ctrl+Tab moves the focus off the menu bar");
            Assert::IsNotNull (first, L"to a toolbar");
            Assert::IsTrue   (first->GetFocusIndex() >= 0, L"with a button marked");

            window.Press (VK_TAB, true);
            second = dynamic_cast<DxuiToolbar *> (window.GetFocused());
            Assert::IsNotNull (second, L"Ctrl+Tab again moves to the next toolbar");
            Assert::IsTrue   (second != first);
            Assert::IsTrue   (second->GetBounds().top >= first->GetBounds().top, L"top to bottom");

            window.Press (VK_TAB, true, true);
            Assert::IsTrue   (window.GetFocused() == first, L"Ctrl+Shift+Tab moves back");

            window.Press (VK_TAB, true, true);
            Assert::IsTrue   (bar->HasFocus(), L"and back to the menu bar before the first toolbar");

            window.Press (VK_ESCAPE);
            Assert::IsFalse  (bar->HasFocus(), L"Escape on a title moves the focus back to the window");

            window.TapAlt();
            window.TapAlt();
            Assert::IsFalse  (bar->HasFocus(), L"a second tap of Alt moves the focus back to the window");
        }


        //  A text box a toolbar places, as the memory bar's Address box, is
        //  one stop ahead of the toolbar's buttons, and the toolbar has no
        //  stop on the box.
        TEST_METHOD (AToolbarsBoxComesAheadOfItsButtons)
        {
            CassoTheme                    theme  = CassoTheme::MakeSkeuomorphic();
            TabFocusHost                  host;
            TabFocusWindow                window (theme, host);
            DxuiDpiScaler                 scaler;
            std::vector<IDxuiControl *>   walk;
            DxuiToolbar                 * bar    = nullptr;
            size_t                        box    = SIZE_MAX;



            scaler.SetDpi (96);
            window.OnCreate();
            window.Layout (RECT { 0, 0, 1400, 900 }, scaler);
            window.FocusControl (window.GetConsolePane().GetCommandLine().GetBox());

            for (int i = 0; i < 200; i++)
            {
                window.PressTab (false);
                walk.push_back (window.GetFocused());
            }

            for (size_t i = 0; i < walk.size() && bar == nullptr; i++)
            {
                for (size_t j = 0; j < walk.size() && bar == nullptr; j++)
                {
                    DxuiToolbar  * each = dynamic_cast<DxuiToolbar *> (walk[j]);

                    if (each != nullptr && each->HostsControl (walk[i]))
                    {
                        bar = each;
                        box = i;
                    }
                }
            }

            Assert::IsNotNull (bar, L"Tab moves to a box a toolbar places");
            Assert::IsTrue    (box > 0 && walk[box - 1] != bar, L"no stop of the toolbar's comes ahead of the box");
            Assert::IsTrue    (box + 1 < walk.size() && walk[box + 1] == bar, L"the toolbar's buttons come right after the box");
        }


        //  A toolbar button focused with Tab opens its tip after the hover
        //  delay, as the pointer over it does.
        TEST_METHOD (AButtonFocusedByTabShowsItsTipAfterTheDelay)
        {
            constexpr int64_t   kPastDwellMs = 60000;
            CassoTheme          theme        = CassoTheme::MakeSkeuomorphic();
            TabFocusHost        host;
            TabFocusWindow      window (theme, host);
            DxuiDpiScaler       scaler;
            DxuiTooltip       & tooltip      = const_cast<DxuiTooltip &> (window.GetTooltip());   // the window has only a const accessor
            DxuiToolbar       * bar          = nullptr;
            RECT                part         = {};



            scaler.SetDpi (96);
            window.OnCreate();
            window.Layout (RECT { 0, 0, 1400, 900 }, scaler);
            window.FocusControl (window.GetConsolePane().GetCommandLine().GetBox());

            for (int i = 0; i < 200 && bar == nullptr; i++)
            {
                window.PressTab (false);
                bar = dynamic_cast<DxuiToolbar *> (window.GetFocused());
            }

            Assert::IsNotNull (bar, L"Tab moves to a toolbar");
            Assert::IsFalse   (window.GetTooltip().IsVisible(), L"the open delay first");

            tooltip.Tick ((int64_t) GetTickCount64() + kPastDwellMs);
            Assert::IsTrue    (window.GetTooltip().IsVisible(), L"up once the delay passes");
            Assert::IsFalse   (window.GetTooltip().GetText().empty());
            part = bar->GetKeyboardPartRect();
            Assert::IsTrue    (EqualRect (&window.GetTooltip().GetAnchor(), &part) != FALSE, L"against the button, not the pointer");
        }


        //  Tab after a press in a pane's list moves on from the list, which
        //  comes after the toolbar.
        TEST_METHOD (TabAfterAClickMovesOnFromTheClickedStop)
        {
            CassoTheme          theme  = CassoTheme::MakeSkeuomorphic();
            TabFocusHost        host;
            TabFocusWindow      window (theme, host);
            DxuiDpiScaler       scaler;
            DxuiMouseEvent      ev;
            RECT                list   = {};



            scaler.SetDpi (96);
            window.OnCreate();
            window.Layout (RECT { 0, 0, 1400, 900 }, scaler);

            list           = window.GetBreakpointsPane().GetList()->GetBounds();
            ev.button      = DxuiMouseButton::Left;
            ev.positionDip = POINT { (list.left + list.right) / 2, list.bottom - 4 };

            for (DxuiMouseEventKind kind : { DxuiMouseEventKind::Down, DxuiMouseEventKind::Up })
            {
                ev.kind = kind;
                (void) window.OnMouse (ev);
            }

            Assert::IsTrue    (window.GetPaneOfFocus() == DebuggerLayout::kBreakpoints, L"the press focuses the pane");

            window.PressTab (false);
            Assert::IsNull    (dynamic_cast<DxuiToolbar *> (window.GetFocused()), L"Tab moves on from the list, not back to the toolbar");
            Assert::IsTrue    (window.GetPaneOfFocus() == DebuggerLayout::kBreakpoints, L"of the same pane");
        }


        //  In a title bar, Tab goes from the pane's tab, if it has a tab strip,
        //  to its info button, then the menu, pin and close buttons, left to
        //  right on screen.
        TEST_METHOD (ATitleBarsStopsRunLeftToRight)
        {
            CassoTheme          theme  = CassoTheme::MakeSkeuomorphic();
            TabFocusHost        host;
            TabFocusWindow      window (theme, host);
            DxuiDpiScaler       scaler;
            std::vector<int>    stops;
            DxuiTabGroup      * group  = nullptr;



            scaler.SetDpi (96);
            window.OnCreate();
            window.Layout (RECT { 0, 0, 1400, 900 }, scaler);
            window.FocusControl (window.GetConsolePane().GetCommandLine().GetBox());

            for (int i = 0; i < 200; i++)
            {
                window.PressTab (false);
                group = dynamic_cast<DxuiTabGroup *> (window.GetFocused());

                if (group != nullptr && group->GetKeyboardStop() == 4)
                {
                    break;
                }
            }

            Assert::IsNotNull (group, L"Tab moves to a title bar with an info button");
            Assert::AreEqual  (4, group->GetKeyboardStop());

            window.PressTab (false);
            Assert::AreEqual  (1, group->GetKeyboardStop(), L"the menu comes after it");

            window.PressTab (true);
            window.Press      (VK_RETURN);
            Assert::IsTrue    (window.GetColorKeys().IsShown(), L"Enter on the info button opens the key");
        }


        //  Tab moves to each pane's color key button, and Enter on it opens
        //  the key.
        TEST_METHOD (EnterOnAColorKeyButtonOpensTheKey)
        {
            CassoTheme        theme  = CassoTheme::MakeSkeuomorphic();
            TabFocusHost      host;
            TabFocusWindow    window (theme, host);
            DxuiDpiScaler     scaler;
            ColorKeyButton  * button = nullptr;



            scaler.SetDpi (96);
            window.OnCreate();
            window.Layout (RECT { 0, 0, 1400, 900 }, scaler);
            window.FocusControl (window.GetConsolePane().GetCommandLine().GetBox());

            for (int i = 0; i < 100 && button == nullptr; i++)
            {
                window.PressTab (false);
                button = dynamic_cast<ColorKeyButton *> (window.GetFocused());
            }

            Assert::IsNotNull (button, L"Tab moves to a color key button");
            Assert::IsFalse   (window.GetColorKeys().IsShown());

            window.Press (VK_RETURN);
            Assert::IsTrue    (window.GetColorKeys().IsShown(), L"Enter opens the key");

            window.Press (VK_RETURN);
            Assert::IsFalse   (window.GetColorKeys().IsShown(), L"and Enter again closes it");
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
            DxuiDockSite                * site   = nullptr;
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
            while ((window.GetFocused() != start || forward.size() < 2) && forward.size() < 1000);

            Assert::IsTrue (window.GetFocused() == start, L"the walk comes back to the command line");

            //  The walk starts at the command line, inside the console, so the
            //  console's other stops close the cycle.
            if (panes.size() > 1 && panes.front() == panes.back())
            {
                panes.pop_back();
            }

            //  The window's toolbars, above and below the panes, are in no pane.
            std::erase (panes, std::wstring());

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
