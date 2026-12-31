#include "Pch.h"

#include "Ui/Debugger/FloatingPanes.h"
#include "Dxui/MockDxuiControl.h"
#include "Ui/Chrome/CassoTheme.h"

#include "CppUnitTest.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





namespace FloatingPanesRoutingTests
{
    ////////////////////////////////////////////////////////////////////////////////
    //
    //  RoutingHost
    //
    //  A host with no windows that keeps the routing pane each routed event
    //  and command ran under.
    //
    ////////////////////////////////////////////////////////////////////////////////

    class RoutingHost : public IFloatingPanesHost
    {
    public:
        HWND                           GetFloatOwner     () const override { return nullptr; }
        HINSTANCE                      GetFloatInstance  () const override { return nullptr; }
        DxuiDockSite *                 GetFloatDockSite  () const override { return nullptr; }
        const DxuiTheme *              GetTheme          () const override { return nullptr; }
        const DxuiKeyMap *             GetFloatKeyMap    () const override { return nullptr; }
        const DxuiDpiScaler &          GetFloatScaler    () const override { return m_scaler; }

        std::vector<IDxuiControl *>    GetPaneControls   (const std::wstring &) const override { return {}; }
        IDxuiControl *                 GetPaneContent    (const std::wstring &) const override { return nullptr; }
        std::wstring                   GetPaneTitle      (const std::wstring &) const override { return {}; }
        bool                           IsPaneShown       (const std::wstring &) const override { return false; }
        bool                           CanClosePane      (const std::wstring &) const override { return false; }
        void                           ClosePane         (const std::wstring &) override {}
        void                           ShowDockToMenu    (const std::wstring &, POINT) override {}
        void                           SaveLayout        () override {}
        void                           Repaint           () override {}
        void                           RequestFloatSync  () override { syncRequests++; }

        std::unique_ptr<IDxuiControl>  DetachFloatControl (IDxuiControl *) override { return nullptr; }
        void                           AttachFloatControl (std::unique_ptr<IDxuiControl>) override {}

        bool  RouteFloatedMouse   (const DxuiMouseEvent &) override               { routed.push_back (floats->GetRoutingPane()); return true; }
        bool  RouteFloatedKey     (const DxuiKeyEvent &) override                 { routed.push_back (floats->GetRoutingPane()); return true; }
        bool  RunFloatedCommand   (int) override                                  { routed.push_back (floats->GetRoutingPane()); return true; }
        bool  DropFloatedFiles    (const std::vector<std::wstring> &) override    { return false; }

        void  OnFloatFocusChanged (const std::wstring &, bool) override {}
        void  OnFloatDocked       (const std::wstring &, DxuiDockedWindow *) override {}
        void  OnFloatsSynced      () override {}
        void  OnFloatTipErased    (const DxuiTooltip *) override {}
        void  PumpFloatFrame      () override { framePumps++; }

        //  A window with none of the system's behind it, in the host's work
        //  area, or none when isCreateFailing.
        HRESULT  CreateFloatWindow (DxuiDockedWindow & window, const DxuiWindow::CreateParams & params) override
        {
            HRESULT  hr = isCreateFailing ? E_FAIL : window.CreateHeadless (params);



            if (SUCCEEDED (hr))
            {
                window.GetPopupHost()->SetWorkAreaReader ([this] (const RECT &) { return workArea; });
            }

            return hr;
        }

        std::wstring  GetMonitorKey (const RECT &) const override { return L"test"; }

        FloatingPanes              * floats          = nullptr;
        std::vector<std::wstring>    routed;
        int                          syncRequests    = 0;
        int                          framePumps      = 0;
        bool                         isCreateFailing = false;
        RECT                         workArea        = { 0, 0, 1920, 1040 };

    private:
        DxuiDpiScaler  m_scaler;
    };





    ////////////////////////////////////////////////////////////////////////////////
    //
    //  DockingHost
    //
    //  A host whose dock site has "code" docked and "regs" floating alone,
    //  regs's only control a mock that tracks its focus.
    //
    ////////////////////////////////////////////////////////////////////////////////

    class DockingHost : public RoutingHost
    {
    public:
        DockingHost()
        {
            DxuiPaneLayout  layout = DxuiPaneLayout::MakeSingle (L"code");



            layout.Add (L"regs", L"");
            (void) layout.Float (L"regs", L"", RECT { 0, 0, 300, 200 });

            site.AddPane       (L"code", L"Disassembly", &code);
            site.AddPane       (L"regs", L"Registers",   regs);
            site.SetPaneLayout (layout);
        }

        DxuiDockSite *               GetFloatDockSite() const override { return &site; }
        const DxuiTheme *            GetTheme() const override         { return isThemed ? &theme : nullptr; }
        void                         SaveLayout() override             { saves++; savedRect = (floats != nullptr && floats->Find (L"regs") != nullptr) ? floats->Find (L"regs")->GetScreenRect() : RECT {}; }

        std::vector<IDxuiControl *>  GetPaneControls (const std::wstring & pane) const override { return (pane == L"regs") ? std::vector<IDxuiControl *> { regs } : std::vector<IDxuiControl *> {}; }
        IDxuiControl *               GetPaneContent  (const std::wstring & pane) const override { return (pane == L"regs") ? regs : nullptr; }

        std::unique_ptr<IDxuiControl>  DetachFloatControl (IDxuiControl * control) override { return (control == regs) ? std::move (owned) : nullptr; }
        void                           AttachFloatControl (std::unique_ptr<IDxuiControl> control) override { owned = std::move (control); }

        mutable DxuiDockSite             site;
        CassoTheme                       theme     = CassoTheme::MakeSkeuomorphic();
        bool                             isThemed  = true;   // off during a drag, so no drop marks are drawn in an overlay
        MockDxuiControl                  code;
        std::unique_ptr<IDxuiControl>    owned     = std::make_unique<MockDxuiControl>();
        MockDxuiControl                * regs      = static_cast<MockDxuiControl *> (owned.get());
        int                              saves     = 0;
        RECT                             savedRect = {};   // the floating window's rect at the last save
    };





    ////////////////////////////////////////////////////////////////////////////////
    //
    //  GroupHost
    //
    //  A host whose dock site has "code" docked and "regs" and "stack"
    //  floating together in one window, each with a mock control.
    //
    ////////////////////////////////////////////////////////////////////////////////

    class GroupHost : public RoutingHost
    {
    public:
        GroupHost()
        {
            DxuiPaneLayout  layout = DxuiPaneLayout::MakeSingle (L"code");



            layout.Add (L"regs",  L"");
            layout.Add (L"stack", L"");
            (void) layout.FloatGroup ({ L"regs", L"stack" }, L"stack", L"", RECT { 0, 0, 300, 200 });

            owned[L"regs"]  = std::make_unique<MockDxuiControl>();
            owned[L"stack"] = std::make_unique<MockDxuiControl>();
            controls        = { { L"regs", owned[L"regs"].get() }, { L"stack", owned[L"stack"].get() } };

            site.AddPane       (L"code",  L"Disassembly", &code);
            site.AddPane       (L"regs",  L"Registers",   controls[L"regs"]);
            site.AddPane       (L"stack", L"Stack",       controls[L"stack"]);
            site.SetPaneLayout (layout);
        }

        DxuiDockSite *               GetFloatDockSite() const override { return &site; }
        const DxuiTheme *            GetTheme() const override         { return &theme; }

        std::vector<IDxuiControl *>  GetPaneControls (const std::wstring & pane) const override { return controls.contains (pane) ? std::vector<IDxuiControl *> { controls.at (pane) } : std::vector<IDxuiControl *> {}; }
        IDxuiControl *               GetPaneContent  (const std::wstring & pane) const override { return controls.contains (pane) ? controls.at (pane) : nullptr; }

        std::unique_ptr<IDxuiControl>  DetachFloatControl (IDxuiControl * control) override
        {
            for (auto & [pane, each] : owned)
            {
                if (each.get() == control)
                {
                    return std::move (each);
                }
            }

            return nullptr;
        }

        void  AttachFloatControl (std::unique_ptr<IDxuiControl> control) override
        {
            for (auto & [pane, each] : controls)
            {
                if (each == control.get())
                {
                    owned[pane] = std::move (control);
                    return;
                }
            }
        }

        mutable DxuiDockSite                                    site;
        CassoTheme                                              theme = CassoTheme::MakeSkeuomorphic();
        MockDxuiControl                                         code;
        std::map<std::wstring, std::unique_ptr<IDxuiControl>>   owned;
        std::map<std::wstring, IDxuiControl *>                  controls;
    };





    ////////////////////////////////////////////////////////////////////////////////
    //
    //  TwoWindowHost
    //
    //  A host whose dock site has "code" docked and "regs" and "stack"
    //  floating in two separate windows, each with a mock control.
    //
    ////////////////////////////////////////////////////////////////////////////////

    class TwoWindowHost : public GroupHost
    {
    public:
        TwoWindowHost()
        {
            DxuiPaneLayout  layout = DxuiPaneLayout::MakeSingle (L"code");



            layout.Add (L"regs",  L"");
            layout.Add (L"stack", L"");
            (void) layout.Float (L"regs",  L"", RECT { 0, 0, 300, 200 });
            (void) layout.Float (L"stack", L"", RECT { 0, 0, 300, 200 });

            site.SetPaneLayout (layout);
        }

        const DxuiTheme *  GetTheme() const override { return isThemed ? &theme : nullptr; }

        bool  isThemed = true;   // off during a drag, so no drop marks are drawn in an overlay
    };





    ////////////////////////////////////////////////////////////////////////////////
    //
    //  FloatingPanesRoutingTests
    //
    //  A command from a floating window's key map runs under that window's
    //  pane, as its mouse and keys do, so the focus and the find target
    //  inside it are the floating pane's.
    //
    ////////////////////////////////////////////////////////////////////////////////

    TEST_CLASS (FloatingPanesRoutingTests)
    {
    public:

        TEST_METHOD (ACommandRunsUnderThePaneItCameFrom)
        {
            RoutingHost    host;
            FloatingPanes  floats (host);



            host.floats = &floats;

            Assert::IsTrue (floats.RouteCommand (L"basicprogram", 1));
            Assert::IsTrue (floats.RouteKey (L"source1", DxuiKeyEvent()));

            Assert::IsTrue   (host.routed == std::vector<std::wstring> { L"basicprogram", L"source1" });
            Assert::IsTrue   (floats.GetRoutingPane().empty(), L"no pane once the command has run");
        }


        //  A pane whose parts change size while it floats is laid out again.
        TEST_METHOD (AFloatingPaneIsLaidOutAgain)
        {
            DockingHost    host;
            FloatingPanes  floats (host);
            int            before = 0;



            host.floats = &floats;

            floats.MarkSyncNeeded();
            floats.Sync();
            before = host.regs->layoutCount;

            floats.RelayoutWindows();
            Assert::IsTrue (host.regs->layoutCount > before);
        }


        //  Docking a floating window calls OnFocusChanged (false) on its
        //  pane's focused control, so the control does not draw as focused
        //  in the debugger window.
        TEST_METHOD (DockingAWindowTakesTheFocusFromItsControl)
        {
            DockingHost    host;
            FloatingPanes  floats (host);



            host.floats = &floats;

            floats.MarkSyncNeeded();
            floats.Sync();
            Assert::IsNotNull (floats.Find (L"regs"), L"regs floats in a window");

            {
                FloatingPanes::RouteScope  scope (floats, L"regs");



                floats.SetRoutedFocus (host.regs);
            }

            Assert::IsTrue (host.regs->lastFocused, L"the floating window's control has the focus");

            floats.DockBack (L"regs");
            floats.Sync();

            Assert::IsNull  (floats.Find (L"regs"), L"the window is gone");
            Assert::IsFalse (host.regs->lastFocused, L"its control lost the focus");
            Assert::IsTrue  (host.owned != nullptr, L"and is back with the host");
        }


        //  A docked pane's window is destroyed by ReleaseDocked, after the
        //  frame places the pane's bars in the host window again, and not by
        //  the Sync that docks it: destroying a window can paint the host
        //  window at once, with bars set to the closed window's text renderer.
        TEST_METHOD (ADockedPanesWindowIsDestroyedAfterTheFramePlacesItsBars)
        {
            DockingHost    host;
            FloatingPanes  floats (host);



            host.floats = &floats;

            floats.MarkSyncNeeded();
            floats.Sync();
            floats.DockBack (L"regs");
            floats.Sync();

            Assert::IsNull   (floats.Find (L"regs"), L"the pane is docked");
            Assert::AreEqual ((size_t) 1, floats.GetDockedCount(), L"its window waits for the frame's placement");

            floats.ReleaseDocked();

            Assert::AreEqual ((size_t) 0, floats.GetDockedCount(), L"and is destroyed after it");
        }


        //  A window floating a group has a tab for each of its panes, the
        //  group's active pane in front.
        TEST_METHOD (AFloatingGroupHasATabForEachPane)
        {
            GroupHost                   host;
            FloatingPanes               floats (host);
            DxuiDockedWindow          * window = nullptr;
            std::vector<std::wstring>   tabs;



            host.floats = &floats;

            floats.MarkSyncNeeded();
            floats.Sync();
            window = floats.Find (L"regs");
            Assert::IsNotNull (window, L"the group floats in a window");

            tabs = window->GetSite().GetPaneLayout().GetGroup (L"regs");

            Assert::IsTrue   (tabs == std::vector<std::wstring> { L"regs", L"stack" }, L"each pane in the window's layout, in the group's order");
            Assert::AreEqual ((size_t) 1, window->GetSite().GetGroupCount(), L"in one group");
            Assert::AreEqual ((size_t) 2, window->GetSite().GetGroup (0)->GetTabCount(), L"a tab for each pane");
            Assert::IsTrue   (window->GetSite().GetGroup (0)->GetActiveContent() == host.controls[L"stack"], L"the active pane in front");
        }


        //  When a group's floating window cannot be created, every pane in
        //  the group goes back to the dock site, so none is left floating
        //  in no window.
        TEST_METHOD (AGroupWhoseWindowFailsGoesBackToTheDockSite)
        {
            GroupHost       host;
            FloatingPanes   floats (host);



            host.floats          = &floats;
            host.isCreateFailing = true;

            floats.MarkSyncNeeded();
            floats.Sync();

            Assert::IsNull  (floats.Find (L"regs"), L"no window was made");
            Assert::IsFalse (host.site.GetPaneLayout().IsFloating (L"regs"),  L"regs is docked");
            Assert::IsFalse (host.site.GetPaneLayout().IsFloating (L"stack"), L"stack is docked");
        }


        //  A change to the floating places calls the host's RequestFloatSync
        //  rather than waiting for a frame, which stops while a modal dialog
        //  runs.
        TEST_METHOD (DockingBackRequestsASync)
        {
            DockingHost    host;
            FloatingPanes  floats (host);



            host.floats = &floats;

            floats.MarkSyncNeeded();
            floats.Sync();

            host.syncRequests = 0;
            floats.DockBack (L"regs");

            Assert::AreEqual (1, host.syncRequests, L"docking back requests a Sync");
        }


        //  A window restored from a rect off the screen, saved on a larger
        //  one, opens inside the work area, not only no larger than it.
        TEST_METHOD (ARestoredWindowOpensInsideTheWorkArea)
        {
            DockingHost             host;
            FloatingPanes           floats (host);
            DxuiPaneLayout          layout = host.site.GetPaneLayout();
            DxuiDockedWindow      * window = nullptr;
            RECT                    rect   = {};



            host.floats = &floats;

            (void) layout.Float (L"regs", L"", RECT { 0, 20000, 300, 20200 });
            host.site.SetPaneLayout (layout);

            floats.MarkSyncNeeded();
            floats.Sync();
            window = floats.Find (L"regs");
            Assert::IsNotNull (window, L"regs floats in a window");

            rect = window->GetScreenRect();

            Assert::IsTrue (rect.top    >= host.workArea.top,    L"not above the work area");
            Assert::IsTrue (rect.bottom <= host.workArea.bottom, L"not below the work area");
            Assert::AreEqual (300L, rect.right - rect.left, L"at the width it was saved with");
        }


        //  A caption drag that ends over the dock site saves the layout, as
        //  one that ends outside it does, and a resize saves it with the
        //  window's final size, not its size after the first step.
        //  A floating window dragged over another floating window: the drag
        //  targets the other window's tabs, not the docked pane it covers, so
        //  a drop on the middle of that window makes the dragged pane a tab
        //  there. With the other window moved off, a drop at the same point
        //  docks it.
        TEST_METHOD (ADropOnAnotherFloatingWindowJoinsItsTabs)
        {
            TwoWindowHost       host;
            FloatingPanes       floats (host);
            DxuiDpiScaler       scaler;
            DxuiDockedWindow  * dragged = nullptr;
            DxuiDockedWindow  * cover   = nullptr;
            POINT               middle  = { 500, 300 };



            host.floats = &floats;
            scaler.SetDpi (96);
            host.site.Layout (RECT { 0, 0, 1000, 600 }, scaler);

            floats.MarkSyncNeeded();
            floats.Sync();
            dragged = floats.Find (L"regs");
            cover   = floats.Find (L"stack");
            Assert::IsNotNull (dragged, L"regs floats in a window");
            Assert::IsNotNull (cover,   L"stack floats in another");

            host.isThemed = false;
            cover->SetScreenRect (RECT { 300, 150, 700, 450 });

            Drop (*dragged, middle);
            Assert::IsTrue   (host.site.GetPaneLayout().IsFloating (L"regs"), L"a drop over the other window docks nothing");
            Assert::AreEqual (host.site.GetPaneLayout().GetFloatingWindow (L"stack"), host.site.GetPaneLayout().GetFloatingWindow (L"regs"), L"it joins that window's tabs");

            Assert::IsTrue (host.site.EditPaneLayout().Float (L"regs", L"", RECT { 0, 0, 200, 200 }), L"back to a window of its own");
            floats.MarkSyncNeeded();
            floats.Sync();
            dragged = floats.Find (L"regs");
            cover   = floats.Find (L"stack");
            Assert::IsNotNull (dragged);
            cover->SetScreenRect (RECT { 2000, 2000, 2400, 2300 });

            Drop (*dragged, middle);
            Assert::IsFalse (host.site.GetPaneLayout().IsFloating (L"regs"), L"with the window moved off, the same drop docks it");
        }


        //  While a floating pane's event is routed, its window is the one a
        //  dialog the pane opens goes over; outside a route there is none, and
        //  the debugger window is used.
        TEST_METHOD (TheRoutedWindowIsTheFloatingPanesWhileItsEventRuns)
        {
            DockingHost         host;
            FloatingPanes       floats (host);
            DxuiDockedWindow  * window = nullptr;



            host.floats = &floats;

            floats.MarkSyncNeeded();
            floats.Sync();
            window = floats.Find (L"regs");
            Assert::IsNotNull (window, L"regs floats in a window");

            {
                FloatingPanes::RouteScope  scope (floats, L"regs");

                Assert::IsTrue (floats.GetRoutedWindow() == window, L"the floating window, during the route");
            }

            Assert::IsNull (floats.GetRoutedWindow(), L"none outside it");
        }


        TEST_METHOD (EveryCaptionDragSavesTheLayout)
        {
            DockingHost          host;
            FloatingPanes        floats  (host);
            DxuiDpiScaler       scaler;
            DxuiDockedWindow  * window    = nullptr;
            POINT               cursor    = { 500, 300 };
            bool                isDown    = false;
            RECT                rect      = {};
            RECT                firstStep = {};



            host.floats = &floats;
            scaler.SetDpi (96);
            host.site.Layout (RECT { 0, 0, 1000, 600 }, scaler);

            floats.MarkSyncNeeded();
            floats.Sync();
            window = floats.Find (L"regs");
            Assert::IsNotNull (window, L"regs floats in a window");

            host.isThemed = false;
            window->SetPointerReader ([&] (POINT & cursorPx) { cursorPx = cursor; return isDown; });

            //  Moved by its title bar, and let go over the site. The move
            //  loop's messages are delivered as the system sends them.
            window->Deliver (WM_ENTERSIZEMOVE, 0, 0);
            isDown = true;
            window->RunModalLoopTick();
            isDown = false;
            host.saves = 0;
            window->Deliver (WM_EXITSIZEMOVE, 0, 0);

            Assert::AreEqual (1, host.saves, L"a drop over the site saves the layout");

            //  Pressed on its border instead: the second tick finds another
            //  size, which cancels the drag.
            window->Deliver (WM_ENTERSIZEMOVE, 0, 0);
            isDown = true;
            window->RunModalLoopTick();

            rect = window->GetScreenRect();
            rect.right += 40;
            window->SetScreenRect (rect);
            window->RunModalLoopTick();

            firstStep   = window->GetScreenRect();
            rect.right -= 80;
            window->SetScreenRect (rect);
            window->RunModalLoopTick();

            rect = window->GetScreenRect();
            Assert::IsFalse (EqualRect (&rect, &firstStep) != FALSE, L"the second step changes the size");

            host.saves = 0;
            isDown     = false;
            window->Deliver (WM_EXITSIZEMOVE, 0, 0);

            Assert::IsTrue (host.saves > 0, L"the end of a resize saves the layout");
            Assert::IsTrue (EqualRect (&host.savedRect, &rect) != FALSE, L"with the window's final rect");
        }


        //  While the title bar is pressed the system's move loop runs on the
        //  thread, so each of its ticks runs a frame for the debugger's
        //  windows, or every pane stops updating until the button is let go.
        TEST_METHOD (APressedTitleBarRunsAFrameEachTick)
        {
            DockingHost          host;
            FloatingPanes        floats  (host);
            DxuiDpiScaler        scaler;
            DxuiDockedWindow   * window  = nullptr;
            POINT                cursor  = { 500, 300 };
            bool                 isDown  = true;



            host.floats = &floats;
            scaler.SetDpi (96);
            host.site.Layout (RECT { 0, 0, 1000, 600 }, scaler);

            floats.MarkSyncNeeded();
            floats.Sync();
            window = floats.Find (L"regs");
            Assert::IsNotNull (window, L"regs floats in a window");

            host.isThemed = false;
            window->SetPointerReader ([&] (POINT & cursorPx) { cursorPx = cursor; return isDown; });

            window->Deliver (WM_ENTERSIZEMOVE, 0, 0);
            host.framePumps = 0;
            window->RunModalLoopTick();
            window->RunModalLoopTick();

            Assert::AreEqual (2, host.framePumps, L"a frame on each tick of the move loop");

            isDown = false;
            window->Deliver (WM_EXITSIZEMOVE, 0, 0);
        }


        //  A press on the title bar moves the window with the pointer in a
        //  loop of the window's, with the message pump running, drops it
        //  where the button is let go, and puts it back on Escape.
        TEST_METHOD (ATitleBarPressMovesTheWindowWithThePointer)
        {
            DockingHost          host;
            FloatingPanes        floats  (host);
            DxuiDpiScaler        scaler;
            DxuiDockedWindow   * window  = nullptr;
            POINT                cursor  = { 500, 300 };
            bool                 isDown  = true;
            RECT                 start   = {};
            RECT                 rect    = {};



            host.floats = &floats;
            scaler.SetDpi (96);
            host.site.Layout (RECT { 0, 0, 1000, 600 }, scaler);

            floats.MarkSyncNeeded();
            floats.Sync();
            window = floats.Find (L"regs");
            Assert::IsNotNull (window, L"regs floats in a window");

            host.isThemed = false;
            window->SetPointerReader ([&] (POINT & cursorPx) { cursorPx = cursor; return isDown; });
            start = window->GetScreenRect();

            window->Deliver (WM_NCLBUTTONDOWN, HTCAPTION, MAKELPARAM (cursor.x, cursor.y));
            Assert::IsTrue (window->IsMoving(), L"the press starts the window's move");

            cursor = POINT { 530, 320 };
            window->Deliver (WM_MOUSEMOVE, MK_LBUTTON, 0);

            rect = window->GetScreenRect();
            Assert::AreEqual (start.left + 30, rect.left, L"the window follows the pointer");
            Assert::AreEqual (start.top  + 20, rect.top);

            host.saves = 0;
            isDown     = false;
            window->Deliver (WM_LBUTTONUP, 0, 0);

            Assert::IsFalse  (window->IsMoving());
            Assert::AreEqual (1, host.saves, L"the drop saves the layout");

            start  = window->GetScreenRect();
            isDown = true;
            window->Deliver (WM_NCLBUTTONDOWN, HTCAPTION, MAKELPARAM (cursor.x, cursor.y));
            cursor = POINT { 600, 400 };
            window->Deliver (WM_MOUSEMOVE, MK_LBUTTON, 0);
            window->Deliver (WM_KEYDOWN, VK_ESCAPE, 0);

            rect = window->GetScreenRect();
            Assert::IsFalse (window->IsMoving(), L"Escape ends the move");
            Assert::IsTrue  (EqualRect (&rect, &start) != FALSE, L"where it began");
        }


        //  A floating window moved along a docked group's tabs opens the gap
        //  where it would land at each step, ahead of the tab whose left half
        //  the pointer is over.
        TEST_METHOD (MovingAlongATabStripMovesTheGap)
        {
            DockingHost          host;
            FloatingPanes        floats  (host);
            DxuiDpiScaler        scaler;
            DxuiDockedWindow   * window  = nullptr;
            DxuiTabGroup       * group   = nullptr;
            MockDxuiControl      mem;
            MockDxuiControl      watch;
            DxuiPaneLayout       layout  = DxuiPaneLayout::MakeSingle (L"code");
            POINT                cursor  = { 500, 300 };
            bool                 isDown  = true;
            RECT                 tab     = {};



            layout.Add (L"mem",   L"code");
            layout.Add (L"watch", L"code");
            layout.Add (L"regs",  L"");
            (void) layout.Float (L"regs", L"", RECT { 0, 0, 300, 200 });
            host.site.AddPane       (L"mem",   L"Memory",  &mem);
            host.site.AddPane       (L"watch", L"Watches", &watch);
            host.site.SetPaneLayout (layout);

            host.floats = &floats;
            scaler.SetDpi (96);
            host.site.Layout (RECT { 0, 0, 1000, 600 }, scaler);

            floats.MarkSyncNeeded();
            floats.Sync();
            window = floats.Find (L"regs");
            Assert::IsNotNull (window, L"regs floats in a window");

            for (size_t g = 0; g < host.site.GetGroupCount() && group == nullptr; g++)
            {
                group = (host.site.GetGroup (g)->GetTabCount() == 3) ? host.site.GetGroup (g) : nullptr;
            }

            Assert::IsNotNull (group, L"code, mem and watch are tabs of one group");

            host.isThemed = false;
            window->SetPointerReader ([&] (POINT & cursorPx) { cursorPx = cursor; return isDown; });
            window->SetScreenRect (RECT { 2000, 2000, 2300, 2200 });
            cursor = POINT { 2010, 2010 };
            window->Deliver (WM_NCLBUTTONDOWN, HTCAPTION, MAKELPARAM (cursor.x, cursor.y));

            for (int t = 2; t >= 0; t--)
            {
                tab    = group->GetTabRect (t);
                cursor = POINT { tab.left + 2, (tab.top + tab.bottom) / 2 };
                window->Deliver (WM_MOUSEMOVE, MK_LBUTTON, 0);
                Assert::AreEqual (t, host.site.GetStripTargetIndex(), L"moving left, ahead of the tab under the pointer");
                Assert::AreEqual (cursor.x - 10, window->GetScreenRect().left, L"the faded window follows the pointer");
                Assert::IsTrue   (window->IsHeaderFaded());
            }

            for (int t = 0; t < 3; t++)
            {
                tab    = group->GetTabRect (t);
                cursor = POINT { tab.right - 2, (tab.top + tab.bottom) / 2 };
                window->Deliver (WM_MOUSEMOVE, MK_LBUTTON, 0);
                Assert::AreEqual (t + 1, host.site.GetStripTargetIndex(), L"moving right, after the tab under the pointer");
            }

            window->Deliver (WM_KEYDOWN, VK_ESCAPE, 0);
            Assert::IsFalse (window->IsMoving(), L"Escape over the strip ends the move");
        }


    private:

        //  The window moved by its title bar and let go with the pointer at
        //  a point, its move loop's messages delivered as the system sends
        //  them.
        static void Drop (DxuiDockedWindow & window, POINT cursor)
        {
            bool  isDown = false;



            window.SetPointerReader ([&] (POINT & cursorPx) { cursorPx = cursor; return isDown; });

            window.Deliver (WM_ENTERSIZEMOVE, 0, 0);
            isDown = true;
            window.RunModalLoopTick();
            isDown = false;
            window.Deliver (WM_EXITSIZEMOVE, 0, 0);
        }
    };
}
