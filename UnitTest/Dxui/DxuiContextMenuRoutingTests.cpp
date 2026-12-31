#include "Pch.h"

#include "MockDxuiControl.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiContextMenuRoutingTests
//
//  A control's context menu, by both routes: a right-click through
//  DxuiMouseRouter, and the Menu key or Shift+F10 through DxuiKeyRouter. The
//  routers run over fake windows that record the menu they are given, and
//  Dxui's text and list controls supply their rows.
//
////////////////////////////////////////////////////////////////////////////////

namespace DxuiContextMenuRoutingTestTypes
{
    //  A control with a menu of one row, or none, that counts its requests.
    class MenuControl : public MockDxuiControl
    {
    public:
        bool  TryGetContextMenu (const DxuiContextMenuRequest & request, std::vector<DxuiPopupMenuItem> & outItems, POINT & outAt) override
        {
            requests++;
            wasKeyboard = request.isKeyboard;
            outAt       = request.isKeyboard ? POINT { m_boundsDip.left, m_boundsDip.bottom } : request.pointPx;

            if (!label.empty())
            {
                std::shared_ptr<DxuiCommand>  command = std::make_shared<DxuiCommand>();

                command->label = label;
                outItems.push_back (DxuiPopupMenuItem::ForCommand (command));
            }

            return true;
        }

        std::wstring  label;
        int           requests    = 0;
        bool          wasKeyboard = false;
    };


    //  The menu a fake window was given.
    struct ShownMenu
    {
        int           count = 0;
        std::wstring  label;
        POINT         atPx  = {};

        void  Set (const std::vector<DxuiPopupMenuItem> & items, POINT at)
        {
            count++;
            label = (!items.empty() && items[0].command != nullptr) ? items[0].command->label : std::wstring();
            atPx  = at;
        }
    };


    class FakeMouseHost : public IDxuiMouseRouterHost
    {
    public:
        IDxuiControl &  GetMouseRoot        () override                       { return root; }
        HWND            GetMouseHwnd        () const override                 { return nullptr; }
        bool            RouteOverlayMouse   (const DxuiMouseEvent &) override { return false; }
        void            FocusPressedControl (POINT) override                  { }
        bool            RouteFilteredMouse  (const DxuiMouseEvent &) override { return false; }
        void            HideFocusCue        () override                       { root.SetFocusCueVisible (false); }
        void            BeginMouseBatch     () override                       { }
        void            EndMouseBatch       () override                       { }
        void            InvalidateForMouse  () override                       { }
        void            ShowContextMenu     (std::vector<DxuiPopupMenuItem> items, POINT atPx) override { menu.Set (items, atPx); }

        DxuiPanel  root;
        ShownMenu  menu;
    };


    class FakeKeyHost : public IDxuiKeyRouterHost
    {
    public:
        HWND             GetKeyHwnd         () const override                 { return nullptr; }
        bool             RouteFilteredKey   (WPARAM) override                 { return false; }
        bool             RouteOverlayKey    (WPARAM) override                 { return false; }
        bool             RunMappedCommand   (int)    override                 { return false; }
        bool             RouteOverlayChar   (wchar_t) override                { return false; }
        bool             RouteKeyToControls (const DxuiKeyEvent & ev) override { routed.push_back (ev.vk); return true; }
        void             BeginKeyBatch      () override                       { }
        void             EndKeyBatch        () override                       { }
        void             ShowFocusCue       () override                       { isCueShown = true; }

        DxuiPopupMenu *  GetOpenContextMenu() override { return nullptr; }

        bool  ShowKeyboardContextMenu() override
        {
            DxuiContextMenuRequest          request;
            std::vector<DxuiPopupMenuItem>  items;
            POINT                           at      = {};
            bool                            isShown = false;

            request.isKeyboard = true;
            isShown            = control != nullptr && control->TryGetContextMenu (request, items, at) && !items.empty();

            if (isShown)
            {
                menu.Set (items, at);
            }

            return isShown;
        }

        IDxuiControl         * control    = nullptr;
        ShownMenu              menu;
        std::vector<WPARAM>    routed;
        bool                   isCueShown = false;
    };


    class FakeDialogHost : public IDxuiDialogHost
    {
    public:
        void  EndDialog          (int) override            { }
        void  Invalidate         () override               { }
        bool  OnDialogTabSwitch  (bool) override           { return false; }
        void  OnDialogKeyHandled (IDxuiControl *) override { }

        std::wstring  GetDialogTitle() const override { return std::wstring(); }

        void  CopyDialogText (const std::wstring &) override { }
    };


    //  A key router over the fakes, with no dialog open.
    struct KeyRig
    {
        FakeKeyHost           host;
        FakeDialogHost        dialogHost;
        DxuiFocusManager      focus;
        DxuiPanel             root;
        DxuiDialogController  dialog { dialogHost, focus, root };
        DxuiKeyRouter         router { host, dialog, focus };
    };


    //  Sets one modifier in this thread's key state while in scope.
    class ModifierState
    {
    public:
        explicit ModifierState (int vk)
        {
            BYTE  state[256] = {};
            BOOL  isRead     = GetKeyboardState (m_saved);



            Assert::IsTrue (isRead != FALSE, L"the key state couldn't be read");
            memcpy (state, m_saved, sizeof (state));
            state[VK_SHIFT]   = 0;
            state[VK_CONTROL] = 0;
            state[VK_MENU]    = 0;

            if (vk != 0)
            {
                state[vk] = 0x80;
            }

            SetKeyboardState (state);
        }

        ~ModifierState() { SetKeyboardState (m_saved); }

    private:
        BYTE  m_saved[256] = {};
    };
}

using namespace DxuiContextMenuRoutingTestTypes;





TEST_CLASS (DxuiContextMenuRoutingTests)
{
public:

    static constexpr int  kDpi   = 96;
    static constexpr int  kRowPx = 30;   // a list row at 96 DPI


    static MenuControl &  AddMenuControl (DxuiPanel & root, const std::wstring & label, const RECT & bounds)
    {
        MenuControl  & control = root.Add<MenuControl>();


        control.label = label;
        control.SetBounds (bounds);
        return control;
    }


    static DxuiMessageResult  RightButton (FakeMouseHost & host, DxuiMouseEventKind kind, int x, int y)
    {
        DxuiMouseRouter  router (host);


        return router.OnButton (kind, DxuiMouseButton::Right, MAKELPARAM (x, y));
    }


    static DxuiMouseEvent  MakeRight (DxuiMouseEventKind kind, int x, int y)
    {
        DxuiMouseEvent  ev;


        ev.kind        = kind;
        ev.button      = DxuiMouseButton::Right;
        ev.positionDip = { x, y };
        return ev;
    }


    static DxuiContextMenuRequest  MakeRequest (bool isKeyboard, POINT at = {})
    {
        DxuiContextMenuRequest  request;


        request.isKeyboard = isKeyboard;
        request.pointPx    = at;
        return request;
    }


    TEST_METHOD (RightClick_OpensTheMenuOnTheRelease)
    {
        FakeMouseHost  host;


        AddMenuControl (host.root, L"one", RECT { 0, 0, 100, 50 });

        (void) RightButton (host, DxuiMouseEventKind::Down, 20, 10);
        Assert::AreEqual (0, host.menu.count, L"no menu on the press");

        Assert::IsTrue   (DxuiMessageResult::Handled == RightButton (host, DxuiMouseEventKind::Up, 20, 10));
        Assert::AreEqual (1, host.menu.count);
        Assert::AreEqual (std::wstring (L"one"), host.menu.label);
        Assert::AreEqual (20L, host.menu.atPx.x, L"at the pointer");
        Assert::AreEqual (10L, host.menu.atPx.y);
    }


    //  The second click opens the menu of what is under it.
    TEST_METHOD (RightClick_OnAnotherControl_OpensThatControlsMenu)
    {
        FakeMouseHost  host;


        AddMenuControl (host.root, L"one", RECT {   0, 0, 100, 50 });
        AddMenuControl (host.root, L"two", RECT { 100, 0, 200, 50 });

        (void) RightButton (host, DxuiMouseEventKind::Down,  20, 10);
        (void) RightButton (host, DxuiMouseEventKind::Up,    20, 10);
        (void) RightButton (host, DxuiMouseEventKind::Down, 120, 10);
        (void) RightButton (host, DxuiMouseEventKind::Up,   120, 10);

        Assert::AreEqual (2, host.menu.count);
        Assert::AreEqual (std::wstring (L"two"), host.menu.label);
    }


    TEST_METHOD (RightClick_ControlThatUsesTheRelease_OpensNoMenu)
    {
        FakeMouseHost    host;
        MenuControl    & control = AddMenuControl (host.root, L"one", RECT { 0, 0, 100, 50 });


        control.consumeMouse = true;

        (void) RightButton (host, DxuiMouseEventKind::Up, 20, 10);

        Assert::AreEqual (0, host.menu.count);
    }


    TEST_METHOD (RightClick_WithNoRows_OpensNoMenu)
    {
        FakeMouseHost    host;
        MenuControl    & control = AddMenuControl (host.root, L"", RECT { 0, 0, 100, 50 });


        Assert::IsTrue   (DxuiMessageResult::NotHandled == RightButton (host, DxuiMouseEventKind::Up, 20, 10));
        Assert::AreEqual (1, control.requests);
        Assert::AreEqual (0, host.menu.count);
    }


    TEST_METHOD (RightClick_DisabledOrHiddenControl_OpensNoMenu)
    {
        FakeMouseHost    host;
        MenuControl    & disabled = AddMenuControl (host.root, L"one", RECT {   0, 0, 100, 50 });
        MenuControl    & hidden   = AddMenuControl (host.root, L"two", RECT { 100, 0, 200, 50 });


        disabled.SetEnabled (false);
        hidden.SetVisible   (false);

        (void) RightButton (host, DxuiMouseEventKind::Up,  20, 10);
        (void) RightButton (host, DxuiMouseEventKind::Up, 120, 10);

        Assert::AreEqual (0, disabled.requests);
        Assert::AreEqual (0, hidden.requests);
        Assert::AreEqual (0, host.menu.count);
    }


    //  The last child is painted last, in front of the others.
    TEST_METHOD (RightClick_OverlappingControls_OpensTheFrontOnesMenu)
    {
        FakeMouseHost  host;


        AddMenuControl (host.root, L"back",  RECT { 0, 0, 100, 50 });
        AddMenuControl (host.root, L"front", RECT { 0, 0, 100, 50 });

        (void) RightButton (host, DxuiMouseEventKind::Up, 20, 10);

        Assert::AreEqual (std::wstring (L"front"), host.menu.label);
    }


    TEST_METHOD (Keyboard_MenuKeyAndShiftF10_OpenTheFocusedControlsMenu)
    {
        for (WPARAM vk : { (WPARAM) VK_APPS, (WPARAM) VK_F10 })
        {
            KeyRig         rig;
            MenuControl    control;
            ModifierState  keys ((vk == VK_F10) ? VK_SHIFT : 0);


            control.label = L"one";
            control.SetBounds (RECT { 5, 0, 100, 50 });
            rig.host.control = &control;

            Assert::IsTrue   (DxuiMessageResult::Handled == rig.router.OnKeyDown (vk));
            Assert::AreEqual (1, rig.host.menu.count);
            Assert::IsTrue   (control.wasKeyboard);
            Assert::AreEqual (50L, rig.host.menu.atPx.y, L"where the control puts it");
            Assert::IsTrue   (rig.host.routed.empty(), L"the key isn't passed on");
        }
    }


    TEST_METHOD (Keyboard_PlainF10AndCtrlShiftF10_GoToTheControls)
    {
        KeyRig       rig;
        MenuControl  control;


        control.label    = L"one";
        rig.host.control = &control;

        {
            ModifierState  keys (0);

            (void) rig.router.OnKeyDown (VK_F10);
        }

        {
            ModifierState  keys (VK_CONTROL);

            (void) rig.router.OnKeyDown (VK_F10);
        }

        Assert::AreEqual (0, rig.host.menu.count);
        Assert::AreEqual (size_t (2), rig.host.routed.size());
    }


    TEST_METHOD (Keyboard_ControlWithoutAMenu_PassesTheKeyOn)
    {
        KeyRig         rig;
        MenuControl    control;
        ModifierState  keys (0);


        rig.host.control = &control;

        (void) rig.router.OnKeyDown (VK_APPS);

        Assert::AreEqual (0, rig.host.menu.count);
        Assert::AreEqual (size_t (1), rig.host.routed.size());
    }


    //  A text box has its menu by both routes, and none while it is disabled.
    TEST_METHOD (TextInput_HasItsMenuByBothRoutes)
    {
        DxuiTextInput                   input;
        IDxuiControl                  & control = input;
        std::vector<DxuiPopupMenuItem>  items;
        POINT                           at      = {};
        DxuiDpiScaler                   scaler;


        scaler.SetDpi (kDpi);
        control.Layout (RECT { 10, 10, 210, 34 }, scaler);
        input.SetText (L"abc");

        Assert::IsTrue  (control.OnMouse (MakeRight (DxuiMouseEventKind::Down, 20, 20)), L"the press is used");
        Assert::IsFalse (control.OnMouse (MakeRight (DxuiMouseEventKind::Up, 20, 20)), L"the release is left to the window");

        Assert::IsTrue   (control.TryGetContextMenu (MakeRequest (false, POINT { 20, 20 }), items, at));
        Assert::IsFalse  (items.empty());
        Assert::AreEqual (20L, at.x);

        items.clear();
        Assert::IsTrue   (control.TryGetContextMenu (MakeRequest (true), items, at));
        Assert::IsFalse  (items.empty());
        Assert::IsTrue   (at.y > 20, L"under the caret");

        input.SetEnabled (false);
        items.clear();
        Assert::IsFalse  (control.TryGetContextMenu (MakeRequest (false, POINT { 20, 20 }), items, at));
    }


    //  FindFocusedIn returns the focused text box at any depth, or null.
    TEST_METHOD (TextInput_FindFocusedIn_ReturnsTheFocusedBox)
    {
        DxuiPanel        root;
        DxuiPanel      & inner = root.Add<DxuiPanel>();
        DxuiTextInput  & input = inner.Add<DxuiTextInput>();


        Assert::IsNull (DxuiTextInput::FindFocusedIn (root));

        input.SetFocused (true);

        Assert::IsTrue (DxuiTextInput::FindFocusedIn (root) == &input);
    }


    TEST_METHOD (TextView_HasTheHostsMenuByBothRoutes)
    {
        DxuiTextView                    view;
        IDxuiControl                  & control = view;
        std::vector<DxuiPopupMenuItem>  items;
        POINT                           at      = {};
        DxuiDpiScaler                   scaler;


        scaler.SetDpi (kDpi);
        control.Layout (RECT { 10, 10, 210, 110 }, scaler);

        Assert::IsFalse (control.TryGetContextMenu (MakeRequest (true), items, at), L"none without a function that supplies rows");

        view.SetOnContextMenu ([]()
        {
            return std::vector<DxuiPopupMenuItem> { DxuiPopupMenuItem::ForCommand (std::make_shared<DxuiCommand>()) };
        });

        Assert::IsFalse  (control.OnMouse (MakeRight (DxuiMouseEventKind::Up, 20, 20)));
        Assert::IsTrue   (control.TryGetContextMenu (MakeRequest (false, POINT { 20, 20 }), items, at));
        Assert::AreEqual (20L, at.x);

        items.clear();
        Assert::IsTrue   (control.TryGetContextMenu (MakeRequest (true), items, at));
        Assert::AreEqual (size_t (1), items.size());
    }


    //  A list of three rows at (10, 10), whose menu function adds its row to `rows`.
    static void  FillList (DxuiListView & list, std::vector<int> & rows)
    {
        std::vector<std::vector<DxuiListView::Cell>>  cells (3, std::vector<DxuiListView::Cell> { { L"a", false } });
        DxuiDpiScaler                                 scaler;


        scaler.SetDpi (kDpi);
        list.SetColumns    ({ DxuiListView::Column { L"A", 100 } });
        list.SetShowHeader (false);
        list.Layout        (RECT { 10, 10, 210, 210 }, scaler);
        list.SetRows       (std::move (cells));
        list.SetOnContextMenu ([&rows] (int row)
        {
            rows.push_back (row);
            return std::vector<DxuiPopupMenuItem> { DxuiPopupMenuItem::ForCommand (std::make_shared<DxuiCommand>()) };
        });
    }


    TEST_METHOD (ListView_RightClick_SelectsTheRowAndHasItsMenu)
    {
        DxuiListView                    list;
        std::vector<int>                rows;
        std::vector<DxuiPopupMenuItem>  items;
        POINT                           at    = {};
        POINT                           point = { 20, 10 + kRowPx + 5 };


        FillList (list, rows);

        Assert::IsTrue   (list.AsControl().OnMouse (MakeRight (DxuiMouseEventKind::Down, point.x, point.y)));
        Assert::AreEqual (1, list.GetSelectedRow());
        Assert::IsFalse  (list.AsControl().OnMouse (MakeRight (DxuiMouseEventKind::Up, point.x, point.y)));

        Assert::IsTrue   (list.AsControl().TryGetContextMenu (MakeRequest (false, point), items, at));
        Assert::AreEqual (1, rows.back());
        Assert::AreEqual (point.x, at.x);

        items.clear();
        Assert::IsTrue   (list.AsControl().TryGetContextMenu (MakeRequest (false, POINT { 20, 200 }), items, at));
        Assert::AreEqual (-1, rows.back(), L"the empty space");
    }


    TEST_METHOD (ListView_Keyboard_HasTheSelectedRowsMenuUnderIt)
    {
        DxuiListView                    list;
        std::vector<int>                rows;
        std::vector<DxuiPopupMenuItem>  items;
        POINT                           at = {};


        FillList (list, rows);
        list.SetSelectedRow (2);

        Assert::IsTrue   (list.AsControl().TryGetContextMenu (MakeRequest (true), items, at));
        Assert::AreEqual (2, rows.back());
        Assert::IsTrue   (at.y > 10 + 2 * kRowPx && at.y <= 10 + 3 * kRowPx, L"at the bottom of the row's text");
    }
};
