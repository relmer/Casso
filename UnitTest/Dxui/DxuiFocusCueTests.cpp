#include "Pch.h"

#include "MockDxuiControl.h"
#include "MockDxuiPainter.h"
#include "MockDxuiTextRenderer.h"
#include "MockDxuiTheme.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiFocusCueTests
//
//  When a window's focus rectangle is visible: not at first, then once a key
//  moves the focus, until a press of a mouse button. The routers run over fake
//  windows.
//
////////////////////////////////////////////////////////////////////////////////

namespace DxuiFocusCueTestTypes
{
    class FakeMouseHost : public IDxuiMouseRouterHost
    {
    public:
        IDxuiControl &  GetMouseRoot        () override                       { return root; }
        HWND            GetMouseHwnd        () const override                 { return nullptr; }
        bool            RouteOverlayMouse   (const DxuiMouseEvent &) override { return hasOverlay; }
        void            FocusPressedControl (POINT) override                  { }
        bool            RouteFilteredMouse  (const DxuiMouseEvent &) override { return false; }
        void            HideFocusCue        () override                       { root.SetFocusCueVisible (false); }
        void            BeginMouseBatch     () override                       { }
        void            EndMouseBatch       () override                       { }
        void            InvalidateForMouse  () override                       { }
        void            ShowContextMenu     (std::vector<DxuiPopupMenuItem>, POINT) override { }

        DxuiPanel  root;
        bool       hasOverlay = false;
    };


    class FakeKeyHost : public IDxuiKeyRouterHost
    {
    public:
        HWND             GetKeyHwnd               () const override                 { return nullptr; }
        bool             RouteFilteredKey         (WPARAM) override                 { return false; }
        bool             RouteOverlayKey          (WPARAM) override                 { return false; }
        bool             RunMappedCommand         (int)    override                 { return false; }
        bool             RouteOverlayChar         (wchar_t) override                { return false; }
        DxuiPopupMenu *  GetOpenContextMenu       () override                       { return menu; }
        bool             ShowKeyboardContextMenu  () override                       { return false; }
        void             BeginKeyBatch            () override                       { }
        void             EndKeyBatch              () override                       { }
        void             ShowFocusCue             () override                       { root.SetFocusCueVisible (true); }

        bool  RouteKeyToControls (const DxuiKeyEvent &) override
        {
            wasShownForControls = root.IsFocusCueVisible();
            return true;
        }

        DxuiPanel        root;
        DxuiPopupMenu  * menu                = nullptr;
        bool             wasShownForControls = false;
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


    //  A key router over the fakes, in a window whose focus rectangle is hidden.
    struct KeyRig
    {
        KeyRig() { host.root.SetFocusCueVisible (false); }

        FakeKeyHost           host;
        FakeDialogHost        dialogHost;
        DxuiFocusManager      focus;
        DxuiDialogController  dialog { dialogHost, focus, host.root };
        DxuiKeyRouter         router { host, dialog, focus };
    };


    //  A theme that outlines the row the keyboard is on.
    struct EdgeTheme : public MockDxuiTheme
    {
        static constexpr uint32_t  kEdge      = 0xFFC3C3C3u;
        static constexpr uint32_t  kMultiEdge = 0xFF60CDFFu;
        static constexpr uint32_t  kMultiFill = 0xFF626262u;

        uint32_t  ContentSelectionEdge       () const override { return kEdge; }
        uint32_t  ContentSelectionMultiEdge  () const override { return kMultiEdge; }
        uint32_t  ContentSelectionMulti      () const override { return kMultiFill; }
    };
}


using namespace DxuiFocusCueTestTypes;





TEST_CLASS (DxuiFocusCueTests)
{
public:

    static int  CountCalls (const MockDxuiPainter & painter, uint32_t argb)
    {
        int  count = 0;


        for (const RecordedPaintCall & call : painter.Calls())
        {
            count += (call.argb == argb) ? 1 : 0;
        }

        return count;
    }


    TEST_METHOD (Window_NewlyCreated_HidesTheRectangleOfEveryControl)
    {
        DxuiWindow    window;
        DxuiPanel   * panel  = window.CreateChild<DxuiPanel>();
        DxuiButton  * button = panel->CreateChild<DxuiButton> (L"OK");


        Assert::IsFalse (button->IsFocusCueVisible());

        window.SetFocusCueVisible (true);
        Assert::IsTrue (button->IsFocusCueVisible());
    }


    TEST_METHOD (Control_WithTheRectangleOff_StaysHiddenInAWindowThatShowsIt)
    {
        DxuiPanel     root;
        DxuiButton  * clicked = root.CreateChild<DxuiButton> (L"Clicked");
        DxuiButton  * other   = root.CreateChild<DxuiButton> (L"Other");


        clicked->SetFocusCueVisible (false);

        Assert::IsFalse (clicked->IsFocusCueVisible());
        Assert::IsTrue  (other->IsFocusCueVisible());
    }


    TEST_METHOD (NavigationKeys_ShowTheRectangleBeforeTheControlsGetTheKey)
    {
        for (WPARAM vk : { VK_TAB, VK_F6, VK_LEFT, VK_RIGHT, VK_UP, VK_DOWN, VK_HOME, VK_END, VK_PRIOR, VK_NEXT })
        {
            KeyRig  rig;

            (void) rig.router.OnKeyDown (vk);

            Assert::IsTrue (rig.host.wasShownForControls, std::format (L"key {:#x}", vk).c_str());
        }
    }


    TEST_METHOD (OtherKeys_LeaveTheRectangleHidden)
    {
        for (WPARAM vk : { (WPARAM) VK_RETURN, (WPARAM) VK_SPACE, (WPARAM) VK_ESCAPE, (WPARAM) VK_F2, (WPARAM) VK_SHIFT, (WPARAM) 'A' })
        {
            KeyRig  rig;

            (void) rig.router.OnKeyDown (vk);

            Assert::IsFalse (rig.host.root.IsFocusCueVisible(), std::format (L"key {:#x}", vk).c_str());
        }

        Assert::IsFalse (DxuiKeyRouter::IsNavigationKey (VK_LEFT, true), L"Alt+Left goes back");
    }


    TEST_METHOD (ArrowKey_InAnOpenMenu_LeavesTheRectangleHidden)
    {
        KeyRig         rig;
        DxuiPopupMenu  menu;


        rig.host.menu = &menu;

        (void) rig.router.OnKeyDown (VK_DOWN);

        Assert::IsFalse (rig.host.root.IsFocusCueVisible());
    }


    TEST_METHOD (Tab_InADialog_ShowsTheRectangle)
    {
        KeyRig         rig;
        MockDxuiTheme  theme;
        DxuiButton   * first  = rig.host.root.CreateChild<DxuiButton> (L"First");
        DxuiButton   * second = rig.host.root.CreateChild<DxuiButton> (L"Second");


        first->SetBounds  (RECT {  0, 0,  50, 20 });
        second->SetBounds (RECT { 60, 0, 110, 20 });
        rig.focus.Attach  (&rig.host.root);
        rig.dialog.Begin  (&theme, 0, false, first);

        Assert::IsFalse (first->IsFocusCueVisible(), L"a dialog opens without it");

        (void) rig.router.OnKeyDown (VK_TAB);

        Assert::IsTrue (rig.focus.GetFocusedControl() == second);
        Assert::IsTrue (second->IsFocusCueVisible());
    }


    TEST_METHOD (MousePress_HidesTheRectangle)
    {
        for (DxuiMouseButton button : { DxuiMouseButton::Left, DxuiMouseButton::Right })
        {
            FakeMouseHost    host;
            DxuiMouseRouter  router (host);

            (void) router.OnMove (0, MAKELPARAM (5, 5));
            Assert::IsTrue (host.root.IsFocusCueVisible(), L"moving the pointer doesn't hide it");

            (void) router.OnButton (DxuiMouseEventKind::Down, button, MAKELPARAM (5, 5));
            Assert::IsFalse (host.root.IsFocusCueVisible());
        }
    }


    TEST_METHOD (Button_Focused_DrawsNoRectangleWhileTheWindowHidesIt)
    {
        DxuiPanel             root;
        DxuiButton          * button = root.CreateChild<DxuiButton> (L"OK");
        MockDxuiTextRenderer  text;
        MockDxuiTheme         theme;
        DxuiDpiScaler         scaler;


        scaler.SetDpi (96);
        button->Layout     (RECT { 0, 0, 80, 24 }, scaler);
        button->SetFocused (true);

        for (bool isShown : { false, true })
        {
            MockDxuiPainter  painter;

            root.SetFocusCueVisible (isShown);
            button->Paint (painter, text, theme);

            Assert::AreEqual (isShown, CountCalls (painter, theme.FocusRing()) > 0);
        }
    }


    TEST_METHOD (ClickedRow_IsFilledWithoutAnOutline)
    {
        EdgeTheme  theme;


        Assert::AreEqual (0u, DxuiRowLook::Resolve (theme, true,  true,  false, true, false).edge);
        Assert::AreEqual (0u, DxuiRowLook::Resolve (theme, false, true,  false, true, false).edge, L"nor is an unselected row");
        Assert::AreEqual (EdgeTheme::kEdge,           DxuiRowLook::Resolve (theme, true, true,  false, true, true).edge);
        Assert::AreEqual (EdgeTheme::kMultiEdge,      DxuiRowLook::Resolve (theme, true, false, false, true, false).edge);
        Assert::AreEqual (theme.ContentSelection(),   DxuiRowLook::Resolve (theme, true, true,  false, true, false).fill);
    }


    TEST_METHOD (SeveralClickedRows_LookTheSame)
    {
        DxuiPanel                                      root;
        DxuiListView                                 * list = root.CreateChild<DxuiListView>();
        MockDxuiPainter                                painter;
        MockDxuiTextRenderer                           text;
        EdgeTheme                                      theme;
        DxuiDpiScaler                                  scaler;
        std::vector<std::vector<DxuiListView::Cell>>   rows (3, std::vector<DxuiListView::Cell> { { L"a", false } });


        scaler.SetDpi (96);
        list->SetColumns     ({ DxuiListView::Column { L"A", 100 } });
        list->SetShowHeader  (false);
        list->SetMultiSelect (true);
        list->Layout         (RECT { 0, 0, 400, 300 }, scaler);
        list->SetRows        (std::move (rows));
        list->SetListFocused (true);
        list->SelectAllRows();

        root.SetFocusCueVisible (false);
        static_cast<IDxuiControl &> (*list).Paint (painter, text, theme);

        Assert::AreEqual (3, CountCalls (painter, EdgeTheme::kMultiFill));
        Assert::AreEqual (8, CountCalls (painter, EdgeTheme::kMultiEdge), L"one outline around the block: its top, its bottom, and the two sides of each row");
        Assert::AreEqual (0, CountCalls (painter, EdgeTheme::kEdge));
    }
};
