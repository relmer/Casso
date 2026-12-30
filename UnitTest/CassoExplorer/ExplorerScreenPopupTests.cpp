#include "Pch.h"
#include "ExplorerWindowPartsRig.h"
#include "CassoExplorer/Window/Managers/ExplorerScreenPopup.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerScreenPopupTests
//
//  A disk image's thumbnail at 100% in its popup: its size and place, and the
//  keys and the click that open and close it, run through ExplorerWindowParts
//  with no window.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (ExplorerScreenPopupTests)
{
public:

    using Rig = ExplorerWindowPartsRig;



    //  A folder of two disk images and a text file between them, with a.dsk
    //  selected and the list focused. The host is declared before the rig, so
    //  the popup is returned to it as the rig is destroyed.
    struct Folder
    {
        std::unique_ptr<DxuiHwndSource>  host = std::make_unique<DxuiHwndSource>();   // too large for the stack
        FakeDiskPictures                 pictures;
        Rig                              rig;

        explicit Folder (UINT dpi = 96)
        {
            rig.app.pictures         = &pictures;
            rig.prefs.previewVisible = true;
            rig.scaler.SetDpi (dpi);
            rig.Seed ("CassoExplorer/dos33.dsk", L"C:\\Disks\\a.dsk");
            rig.SeedBytes ({ 'H', 'i' },         L"C:\\Disks\\b.txt");
            rig.Seed ("CassoExplorer/dos33.dsk", L"C:\\Disks\\c.dsk");
            rig.Open();
            rig.window.popupHost = host.get();
            Assert::IsTrue (rig.browser.GetNavigator().NavigateToAddress (L"C:\\Disks"));
            rig.parts->listPane.FillList();
            Select (L"a.dsk");
        }

        void  Select (const wchar_t * name)
        {
            Assert::IsTrue (rig.parts->listPane.SelectRowNamed (name));
            rig.parts->preview.FillPreview();
            rig.parts->layout.RecomputeLayout();
            rig.parts->input.SetFocusPane (ExplorerPane::List);
        }

        bool  Press (WPARAM vk, bool repeat = false)
        {
            return rig.parts->input.HandleKey (DxuiKeyEvent { .kind = DxuiKeyEventKind::Down, .vk = vk, .repeat = repeat });
        }

        bool  PressCtrl (WPARAM vk)
        {
            return rig.parts->input.HandleKey (DxuiKeyEvent { .kind = DxuiKeyEventKind::Down, .vk = vk, .ctrl = true });
        }

        //  The host popup the next opening takes: the pool returns the last
        //  one released first.
        DxuiPopupHost *  TakePopup()
        {
            DxuiPopupHost  * popup = host->AcquirePopup();



            host->ReleasePopup (popup);
            return popup;
        }

        bool  Type (wchar_t ch)
        {
            return rig.parts->input.HandleKey (DxuiKeyEvent { .kind = DxuiKeyEventKind::Char, .vk = (WPARAM) ch });
        }

        void  Mouse (DxuiMouseEventKind kind, POINT at)
        {
            DxuiMouseEvent  mouse;



            mouse.kind        = kind;
            mouse.button      = DxuiMouseButton::Left;
            mouse.positionDip = at;
            rig.parts->input.HandleMouse (mouse);
        }

        ExplorerScreenPopup  & Popup()  { return rig.parts->screenPopup; }
    };



    static void  AssertSize (LONG width, LONG height, SIZE size)
    {
        Assert::AreEqual (width,  size.cx);
        Assert::AreEqual (height, size.cy);
    }



    TEST_METHOD (GetFullSizePx_AScreen_Is560By420AtTheDisplaysScale)
    {
        DxuiDpiScaler  scaler;



        scaler.SetDpi (96);
        AssertSize (560, 420, ExplorerScreenPopup::GetFullSizePx (560, 384, scaler));
        AssertSize (560, 420, ExplorerScreenPopup::GetFullSizePx (0, 0, scaler));
        AssertSize (300, 200, ExplorerScreenPopup::GetFullSizePx (300, 200, scaler));

        scaler.SetDpi (144);
        AssertSize (840, 630, ExplorerScreenPopup::GetFullSizePx (560, 384, scaler));
    }



    TEST_METHOD (ClampZoom_IsFrom100PercentToWhatFitsOnTheMonitor)
    {
        static constexpr SIZE  kFull = { 560, 420 };



        Assert::AreEqual (1.0,  ExplorerScreenPopup::ClampZoom (1.0,  kFull, SIZE { 1680, 1050 }));
        Assert::AreEqual (2.5,  ExplorerScreenPopup::ClampZoom (9.0,  kFull, SIZE { 1680, 1050 }));
        Assert::AreEqual (1.0,  ExplorerScreenPopup::ClampZoom (0.5,  kFull, SIZE { 1680, 1050 }));
        Assert::AreEqual (0.25, ExplorerScreenPopup::ClampZoom (1.0,  kFull, SIZE { 140, 2000 }), L"a picture too large for the monitor is scaled down");
    }



    TEST_METHOD (CenterOver_IsCenteredAndStaysInTheWorkArea)
    {
        static constexpr RECT  kWork = { 0, 0, 1920, 1080 };
        RECT                   mid   = ExplorerScreenPopup::CenterOver (RECT { 400, 200, 1200, 800 }, kWork, SIZE { 600, 400 });
        RECT                   edge  = ExplorerScreenPopup::CenterOver (RECT { 1700, 900, 1900, 1000 }, kWork, SIZE { 600, 400 });



        Assert::AreEqual (500L, mid.left);
        Assert::AreEqual (300L, mid.top);
        Assert::AreEqual (1920L, edge.right);
        Assert::AreEqual (1080L, edge.bottom);
    }



    //  The second monitor's area starts at x 2000: a card that would cross the
    //  seam is moved onto the monitor.
    TEST_METHOD (PlaceAtPoint_PutsTheClickedPointUnderThePointer_OnOneMonitor)
    {
        static constexpr RECT            kArea  = { 2000, 0, 4000, 1000 };
        static constexpr RECT            kThumb = { 3000, 300, 3240, 480 };
        ExplorerScreenPopup::CardLayout  card   = { .size = { 576, 480 }, .picture = { 8, 8, 568, 428 } };
        RECT                             placed = {};



        //  A quarter across and two thirds down the thumbnail, and the picture.
        placed = ExplorerScreenPopup::PlaceAtPoint (POINT { 3060, 420 }, kThumb, card, kArea);
        Assert::AreEqual (3060L, placed.left + 8 + 560 / 4);
        Assert::AreEqual (420L,  placed.top  + 8 + 420 * 2 / 3);
        AssertSize (576, 480, SIZE { placed.right - placed.left, placed.bottom - placed.top });

        placed = ExplorerScreenPopup::PlaceAtPoint (POINT { 2230, 90 }, RECT { 2000, 0, 2240, 180 }, card, kArea);
        Assert::AreEqual (2000L, placed.left);
        Assert::AreEqual (0L,    placed.top);

        placed = ExplorerScreenPopup::PlaceAtPoint (POINT { 3770, 990 }, RECT { 3760, 820, 4000, 1000 }, card, kArea);
        Assert::AreEqual (4000L, placed.right);
        Assert::AreEqual (1000L, placed.bottom);
    }



    TEST_METHOD (Click_PutsTheClickedPointUnderThePointer_AndGrowsFromThePicture)
    {
        Folder           folder;
        DxuiPopupHost  * popup   = folder.TakePopup();
        RECT             thumb   = folder.rig.parts->preview.GetThumbnail().GetScreenRect();
        POINT            at      = { thumb.left + (thumb.right - thumb.left) / 4, thumb.top + (thumb.bottom - thumb.top) / 10 };
        RECT             picture = {};
        RECT             placed  = {};



        folder.Mouse (DxuiMouseEventKind::Down, at);
        folder.Mouse (DxuiMouseEventKind::Up,   at);
        Assert::IsTrue (folder.Popup().IsOpen());

        //  anchorRectScreen doesn't depend on the size of this computer's monitor,
        //  as the placed rect does.
        picture = folder.Popup().GetPictureRect();
        placed  = popup->GetParams().anchorRectScreen;
        Assert::IsTrue (std::abs (placed.left + picture.left + (picture.right  - picture.left) / 4  - at.x) <= 2, L"across");
        Assert::IsTrue (std::abs (placed.top  + picture.top  + (picture.bottom - picture.top)  / 10 - at.y) <= 2, L"down");

        Assert::IsTrue (EqualRect (&popup->GetParams().growFromScreenPx, &thumb)   != FALSE);
        Assert::IsTrue (EqualRect (&popup->GetParams().growPartPx,       &picture) != FALSE);
    }



    TEST_METHOD (Space_GrowsFromThePreviewsPicture_OnlyWhenBothHaveOne)
    {
        Folder           folder;
        DxuiPopupHost  * popup = folder.TakePopup();
        RECT             thumb = folder.rig.parts->preview.GetThumbnail().GetScreenRect();



        Assert::IsTrue (folder.Press (VK_SPACE));
        Assert::IsTrue (EqualRect (&popup->GetParams().growFromScreenPx, &thumb) != FALSE);

        folder.Press (VK_ESCAPE);
        folder.pictures.hasPicture = false;
        folder.pictures.isBooting  = true;
        Assert::IsTrue (folder.Press (VK_SPACE));
        Assert::IsTrue (IsRectEmpty (&popup->GetParams().growFromScreenPx) != FALSE);
    }



    TEST_METHOD (Space_OpensTheSelectedDisksScreen_AndSpaceClosesIt)
    {
        Folder  folder;



        Assert::IsTrue   (folder.Press (VK_SPACE));
        Assert::IsTrue   (folder.Popup().IsOpen());
        Assert::IsTrue   (folder.Popup().HasPicture());
        Assert::AreEqual (std::wstring (L"a.dsk"), folder.Popup().GetName());
        Assert::AreEqual (folder.pictures.resultLine, folder.Popup().GetResult());

        //  The Space's character doesn't start a type-ahead search.
        Assert::IsTrue (folder.Type (L' '));
        Assert::IsFalse (folder.rig.parts->listPane.GetListView()->IsTypingAhead());

        Assert::IsTrue  (folder.Press (VK_SPACE));
        Assert::IsFalse (folder.Popup().IsOpen());
        Assert::IsTrue  (folder.Type (L' '));
        Assert::AreEqual ((size_t) 1, folder.rig.browser.GetSelectedRows().size(), L"the disk is selected after the popup closes");
    }



    TEST_METHOD (Space_Held_LeavesThePopupOpen)
    {
        Folder  folder;



        Assert::IsTrue (folder.Press (VK_SPACE));
        Assert::IsTrue (folder.Type (L' '));

        for (int i = 0; i < 3; i++)
        {
            Assert::IsTrue (folder.Press (VK_SPACE, true));
            Assert::IsTrue (folder.Type (L' '));
        }

        Assert::IsTrue (folder.Popup().IsOpen());
    }



    TEST_METHOD (Arrow_ClosesThePopupAndMovesTheSelection)
    {
        Folder  folder;



        Assert::IsTrue  (folder.Press (VK_SPACE));
        folder.Press (VK_DOWN);
        Assert::IsFalse (folder.Popup().IsOpen());
        Assert::IsTrue  (folder.rig.browser.GetSelectedRows() == std::vector<int> { 1 });
    }



    TEST_METHOD (ModifierKeys_LeaveThePopupOpen)
    {
        Folder  folder;



        Assert::IsTrue (folder.Press (VK_SPACE));
        folder.Press (VK_CONTROL);
        folder.Press (VK_SHIFT);
        folder.Press (VK_LWIN);
        Assert::IsTrue (folder.Popup().IsOpen());
    }



    TEST_METHOD (Wheel_ZoomsThePopupAboutItsCenter)
    {
        Folder           folder;
        DxuiPopupHost  * popup  = folder.TakePopup();
        RECT             before = {};
        RECT             after  = {};



        Assert::IsTrue (folder.Press (VK_SPACE));
        before = popup->GetPlacedRectScreenPx();

        popup->GetParams().onWheel (WHEEL_DELTA);
        after = popup->GetPlacedRectScreenPx();
        Assert::AreEqual (1.1, folder.Popup().GetZoom(), 0.0001);
        Assert::IsTrue   (after.right - after.left > before.right - before.left);
        Assert::IsTrue   (std::abs ((after.left + after.right) - (before.left + before.right)) <= 2, L"the center stays in place");

        //  A touchpad's parts of a notch add up to the same zoom.
        for (int i = 0; i < 4; i++)
        {
            popup->GetParams().onWheel (-WHEEL_DELTA / 4);
        }

        Assert::AreEqual (1.0, folder.Popup().GetZoom(), 0.0001);
        Assert::IsTrue   (EqualRect (&before, std::addressof (popup->GetPlacedRectScreenPx())) != FALSE);

        //  It doesn't zoom out past 100%.
        popup->GetParams().onWheel (-3 * WHEEL_DELTA);
        Assert::AreEqual (1.0, folder.Popup().GetZoom(), 0.0001);
        Assert::IsTrue   (EqualRect (&before, std::addressof (popup->GetPlacedRectScreenPx())) != FALSE);
    }



    TEST_METHOD (WheelOverTheWindow_ZoomsTheOpenPopup)
    {
        Folder          folder;
        DxuiMouseEvent  wheel;



        wheel.kind       = DxuiMouseEventKind::Wheel;
        wheel.wheelDelta = 1.0f;

        Assert::IsTrue   (folder.Press (VK_SPACE));
        Assert::IsTrue   (folder.rig.parts->input.HandleMouse (wheel));
        Assert::AreEqual (1.1, folder.Popup().GetZoom(), 0.0001);
    }



    TEST_METHOD (ZoomKeys_ZoomAndResetWithoutClosing)
    {
        Folder  folder;



        Assert::IsTrue   (folder.Press (VK_SPACE));
        Assert::IsTrue   (folder.PressCtrl (VK_OEM_PLUS));
        Assert::AreEqual (1.1, folder.Popup().GetZoom(), 0.0001);
        Assert::IsTrue   (folder.PressCtrl ('0'));
        Assert::AreEqual (1.0, folder.Popup().GetZoom(), 0.0001);
        folder.PressCtrl (VK_OEM_PLUS);
        folder.PressCtrl (VK_OEM_PLUS);
        Assert::IsTrue   (folder.PressCtrl (VK_OEM_MINUS));
        Assert::AreEqual (1.1, folder.Popup().GetZoom(), 0.0001);
        Assert::IsTrue   (folder.Popup().IsOpen());

        //  Each opening is at 100%.
        folder.Press (VK_ESCAPE);
        folder.Press (VK_SPACE);
        Assert::AreEqual (1.0, folder.Popup().GetZoom(), 0.0001);
    }



    TEST_METHOD (Drag_MovesThePopup_AndZoomStaysThere)
    {
        Folder           folder;
        DxuiPopupHost  * popup  = folder.TakePopup();
        RECT             before = {};
        RECT             moved  = {};
        RECT             zoomed = {};



        Assert::IsTrue (folder.Press (VK_SPACE));
        before = popup->GetPlacedRectScreenPx();

        popup->BeginDrag (POINT { 500, 300 });
        popup->DragTo    (POINT { 520, 310 });
        popup->DragTo    (POINT { 560, 340 });
        popup->EndDrag();
        popup->DragTo    (POINT { 900, 900 });
        moved = popup->GetPlacedRectScreenPx();
        Assert::AreEqual (before.left + 60, moved.left);
        Assert::AreEqual (before.top  + 40, moved.top);
        Assert::IsTrue   (folder.Popup().IsOpen());

        Assert::IsTrue   (folder.PressCtrl (VK_OEM_PLUS));
        zoomed = popup->GetPlacedRectScreenPx();
        Assert::IsTrue   (std::abs ((zoomed.left + zoomed.right) - (moved.left + moved.right)) <= 2, L"it zooms where it was dragged to");
        Assert::IsTrue   (std::abs ((zoomed.top + zoomed.bottom) - (moved.top + moved.bottom)) <= 2);
    }



    TEST_METHOD (Escape_And_AnotherKey_CloseThePopup)
    {
        Folder  folder;



        Assert::IsTrue  (folder.Press (VK_SPACE));
        Assert::IsTrue  (folder.Press (VK_ESCAPE));
        Assert::IsFalse (folder.Popup().IsOpen());

        Assert::IsTrue  (folder.Press (VK_SPACE));
        folder.Press ('Q');
        Assert::IsFalse (folder.Popup().IsOpen());
    }



    TEST_METHOD (Space_OnAFileThatIsNotADisk_OpensNothing)
    {
        Folder  folder;



        folder.Select (L"b.txt");
        folder.Press (VK_SPACE);
        Assert::IsFalse (folder.Popup().IsOpen());
    }



    TEST_METHOD (Space_InATypeAheadSearch_OpensNothing)
    {
        Folder  folder;



        folder.Type (L'a');
        folder.Press (VK_SPACE);
        Assert::IsFalse (folder.Popup().IsOpen());
    }



    //  With item check boxes, Space in the list checks the item, and Space in
    //  the preview opens the popup.
    TEST_METHOD (Space_WithItemCheckBoxes_OpensFromThePreviewOnly)
    {
        Folder  folder;



        folder.rig.parts->explorerOptions.checkBoxes = true;
        folder.Press (VK_SPACE);
        Assert::IsFalse (folder.Popup().IsOpen());

        folder.Select (L"a.dsk");
        folder.rig.parts->input.SetFocusPane (ExplorerPane::Preview);
        Assert::IsTrue (folder.Press (VK_SPACE));
        Assert::IsTrue (folder.Popup().IsOpen());
    }



    TEST_METHOD (Click_OnThePreviewsPicture_OpensThePopup)
    {
        Folder  folder;
        RECT    screen = folder.rig.parts->preview.GetThumbnail().GetScreenRect();



        Assert::IsTrue (screen.right > screen.left, L"the picture is in the preview");
        folder.rig.Click (screen);
        Assert::IsTrue (folder.Popup().IsOpen());
        Assert::IsTrue (folder.rig.parts->input.GetFocusPane() == ExplorerPane::List, L"the focus doesn't move");
    }



    TEST_METHOD (Release_OnThePictureAfterAPressElsewhere_OpensNothing)
    {
        Folder  folder;
        RECT    screen = folder.rig.parts->preview.GetThumbnail().GetScreenRect();



        folder.Mouse (DxuiMouseEventKind::Up, POINT { (screen.left + screen.right) / 2, (screen.top + screen.bottom) / 2 });
        Assert::IsFalse (folder.Popup().IsOpen());
    }



    TEST_METHOD (OpenBeforeTheThumbnailIsMade_ShowsItOnceItIs)
    {
        Folder  folder;



        folder.pictures.hasPicture = false;
        folder.pictures.isBooting  = true;
        Assert::IsTrue   (folder.Press (VK_SPACE));
        Assert::IsFalse  (folder.Popup().HasPicture());
        Assert::AreEqual (std::wstring (L"Getting thumbnail..."), folder.Popup().GetWaitingText());

        folder.pictures.hasPicture = true;
        folder.pictures.isBooting  = false;
        folder.rig.parts->HandleAppMessage ((UINT) AppMessage::ExplorerPicturesReady, 0, 0);
        Assert::IsTrue (folder.Popup().IsOpen());
        Assert::IsTrue (folder.Popup().HasPicture());
        Assert::IsTrue (folder.Popup().GetWaitingText().empty());
    }



    TEST_METHOD (Card_IsOneSizeWithAndWithoutAThumbnail)
    {
        Folder  folder;
        SIZE    withPicture = {};



        Assert::IsTrue (folder.Press (VK_SPACE));
        withPicture = folder.Popup().GetCardSize();
        Assert::IsTrue (withPicture.cx > 560 && withPicture.cy > 420);

        folder.Press (VK_ESCAPE);
        folder.pictures.hasPicture = false;
        folder.pictures.isBooting  = true;
        folder.Press (VK_SPACE);
        Assert::IsFalse (folder.Popup().HasPicture());
        AssertSize (withPicture.cx, withPicture.cy, folder.Popup().GetCardSize());
    }



    //  A press outside, or another program coming to the front, closes the
    //  popup from its host.
    TEST_METHOD (ClosedByItsHost_OpensAgain)
    {
        Folder           folder;
        DxuiPopupHost  * popup = folder.TakePopup();



        Assert::IsTrue (folder.Press (VK_SPACE));
        Assert::IsTrue (popup->IsOpen());
        popup->Close();
        Assert::IsFalse (folder.Popup().IsOpen());
#ifdef _DEBUG
        Assert::AreEqual ((size_t) 0, folder.host->GetPopupActiveCount());
#endif

        Assert::IsTrue (folder.Press (VK_SPACE));
        Assert::IsTrue (folder.Popup().IsOpen());
    }
};
