#include "Pch.h"
#include "Ui/DiskInspector/Blocks/BlockPanelSplitters.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;

using Bar = BlockPanelSplitters::Bar;





////////////////////////////////////////////////////////////////////////////////
//
//  BlockPanelSplittersTests
//
//  The shares of block mode's splitters, and their drags.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (BlockPanelSplittersTests)
{
public:

    static constexpr BlockPanelSplitters::Areas  kAreas = { { 0, 0, 1000, 800 }, { 0, 40, 494, 800 }, { 400, 40, 1000, 800 }, true };

    static DxuiMouseEvent MakeMouse (DxuiMouseEventKind kind, int x, int y)
    {
        DxuiMouseEvent  ev;



        ev.kind        = kind;
        ev.button      = DxuiMouseButton::Left;
        ev.positionDip = { x, y };

        return ev;
    }


    //  Each bar 6 pixels wide.
    static void Place (BlockPanelSplitters & splitters)
    {
        splitters.SetBarRect (Bar::Map,  { 494, 0, 500, 800 });
        splitters.SetBarRect (Bar::Tabs, { 506, 400, 1000, 406 });
        splitters.SetBarRect (Bar::Hex,  { 760, 420, 766, 800 });
    }


    TEST_METHOD (DefaultMap_IsWideForAFloppyAndNarrowForAHardDrive)
    {
        BlockPanelSplitters  floppy;
        BlockPanelSplitters  drive;



        floppy.SetDefaultMap (BlockPanelSplitters::kFloppyBlocks);
        drive.SetDefaultMap  (BlockPanelSplitters::kFloppyBlocks * 40);

        Assert::AreEqual (BlockPanelSplitters::kWideMap,   floppy.GetMapShare());
        Assert::AreEqual (BlockPanelSplitters::kNarrowMap, drive.GetMapShare());
    }


    TEST_METHOD (DragMap_MovesTheMapEdgeAndKeepsItAfterAnotherImage)
    {
        BlockPanelSplitters  splitters;
        bool                 isMoved = false;



        Place (splitters);

        Assert::IsTrue (splitters.OnMouse (MakeMouse (DxuiMouseEventKind::Down, 496, 300), kAreas, isMoved));
        Assert::IsTrue (splitters.GetDragged() == Bar::Map);
        Assert::IsTrue (splitters.OnMouse (MakeMouse (DxuiMouseEventKind::Move, 300, 300), kAreas, isMoved));
        Assert::IsTrue (isMoved);
        Assert::AreEqual (0.3f, splitters.GetMapShare());
        Assert::IsTrue (splitters.OnMouse (MakeMouse (DxuiMouseEventKind::Up, 300, 300), kAreas, isMoved));
        Assert::IsTrue (splitters.GetDragged() == Bar::None);

        splitters.SetDefaultMap (BlockPanelSplitters::kFloppyBlocks);
        Assert::AreEqual (0.3f, splitters.GetMapShare(), L"the default doesn't replace a dragged place");
    }


    TEST_METHOD (DragMap_StopsAtItsRange)
    {
        BlockPanelSplitters  splitters;
        bool                 isMoved = false;



        Place (splitters);

        (void) splitters.OnMouse (MakeMouse (DxuiMouseEventKind::Down, 496, 300), kAreas, isMoved);
        (void) splitters.OnMouse (MakeMouse (DxuiMouseEventKind::Move, 990, 300), kAreas, isMoved);

        Assert::AreEqual (BlockPanelSplitters::kMaxMap, splitters.GetMapShare());
    }


    TEST_METHOD (DragTabs_MovesTheTabsEnd)
    {
        BlockPanelSplitters  splitters;
        bool                 isMoved = false;



        Place (splitters);

        Assert::IsTrue (splitters.OnMouse (MakeMouse (DxuiMouseEventKind::Down, 700, 402), kAreas, isMoved));
        Assert::IsTrue (splitters.OnMouse (MakeMouse (DxuiMouseEventKind::Move, 700, 420), kAreas, isMoved));
        Assert::AreEqual (0.5f, splitters.GetTabsShare());
    }


    TEST_METHOD (DragHex_MovesTheHexEnd)
    {
        BlockPanelSplitters  splitters;
        bool                 isMoved = false;



        Place (splitters);

        Assert::IsTrue (splitters.OnMouse (MakeMouse (DxuiMouseEventKind::Down, 762, 500), kAreas, isMoved));
        Assert::IsTrue (splitters.OnMouse (MakeMouse (DxuiMouseEventKind::Move, 820, 500), kAreas, isMoved));
        Assert::AreEqual (0.7f, splitters.GetHexShare());
    }


    TEST_METHOD (DragHex_WithTheFieldsUnderTheHex_MovesTheHexBottom)
    {
        BlockPanelSplitters          splitters;
        BlockPanelSplitters::Areas   areas   = kAreas;
        bool                         isMoved = false;



        Place (splitters);
        areas.isFieldsBeside = false;

        Assert::IsTrue (splitters.OnMouse (MakeMouse (DxuiMouseEventKind::Down, 762, 500), areas, isMoved));
        Assert::IsTrue (splitters.OnMouse (MakeMouse (DxuiMouseEventKind::Move, 762, 420), areas, isMoved));
        Assert::AreEqual (0.5f, splitters.GetHexShare());
    }


    TEST_METHOD (ClickHex_WithoutADrag_CollapsesAndOpensTheFields)
    {
        BlockPanelSplitters  splitters;
        bool                 isMoved = false;



        Place (splitters);

        (void) splitters.OnMouse (MakeMouse (DxuiMouseEventKind::Down, 762, 500), kAreas, isMoved);
        (void) splitters.OnMouse (MakeMouse (DxuiMouseEventKind::Up,   762, 500), kAreas, isMoved);
        Assert::IsTrue (splitters.IsCollapsed() && isMoved, L"a click collapses the fields");

        (void) splitters.OnMouse (MakeMouse (DxuiMouseEventKind::Down, 762, 500), kAreas, isMoved);
        (void) splitters.OnMouse (MakeMouse (DxuiMouseEventKind::Up,   762, 500), kAreas, isMoved);
        Assert::IsFalse (splitters.IsCollapsed(), L"another click opens them");

        (void) splitters.OnMouse (MakeMouse (DxuiMouseEventKind::Down, 762, 500), kAreas, isMoved);
        (void) splitters.OnMouse (MakeMouse (DxuiMouseEventKind::Move, 820, 500), kAreas, isMoved);
        (void) splitters.OnMouse (MakeMouse (DxuiMouseEventKind::Up,   820, 500), kAreas, isMoved);
        Assert::IsFalse (splitters.IsCollapsed(), L"a drag doesn't collapse them");
    }


    TEST_METHOD (PressOffTheBars_IsNotTaken)
    {
        BlockPanelSplitters  splitters;
        bool                 isMoved = false;



        Place (splitters);

        Assert::IsFalse (splitters.OnMouse (MakeMouse (DxuiMouseEventKind::Down, 50, 50), kAreas, isMoved));
        Assert::IsFalse (splitters.OnMouse (MakeMouse (DxuiMouseEventKind::Move, 60, 50), kAreas, isMoved));
        Assert::IsFalse (isMoved);
    }


    TEST_METHOD (Cursor_FollowsTheBar)
    {
        BlockPanelSplitters  splitters;



        Place (splitters);

        Assert::IsTrue (splitters.GetCursor ({ 496, 300 }, true) == IDC_SIZEWE);
        Assert::IsTrue (splitters.GetCursor ({ 700, 402 }, true) == IDC_SIZENS);
        Assert::IsTrue (splitters.GetCursor ({ 762, 500 }, true) == IDC_SIZEWE);
        Assert::IsTrue (splitters.GetCursor ({ 762, 500 }, false) == IDC_SIZENS, L"the hex bar runs across with the fields under the hex view");
        Assert::IsTrue (splitters.GetCursor ({ 50, 50 }, true) == nullptr);
    }


    TEST_METHOD (FitHex_KeepsRoomForTheHexView)
    {
        BlockPanelSplitters  splitters;



        splitters.FitHex (0.20f, 0.50f);

        Assert::AreEqual (0.50f, splitters.GetHexShare());
    }
};
