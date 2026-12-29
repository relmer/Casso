#include "Pch.h"

#include "../Dxui/MockDxuiPainter.h"
#include "../Dxui/MockDxuiTextRenderer.h"
#include "../Dxui/MockDxuiTheme.h"
#include "CassoExplorer/Window/DiskPicture.h"



using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  DiskPictureTests
//
//  The disk picture with no window: which sector a point is on, on the disk and
//  in the grid, the keys, and the colors of the cells that are painted.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (DiskPictureTests)
{
public:

    static constexpr RECT      kBounds = { 10, 20, 410, 420 };
    static constexpr uint32_t  kGood   = 0xFF000001;
    static constexpr uint32_t  kFresh  = 0xFF000002;
    static constexpr uint32_t  kWeak   = 0xFF000003;
    static constexpr uint32_t  kBad    = 0xFF000004;
    static constexpr uint32_t  kBlue   = 0xFF000005;


    static void  Prepare (DiskPicture & picture)
    {
        DiskPicture::TurnList  turns = {};
        DxuiDpiScaler          scaler;



        for (size_t track = 0; track < turns.size(); track++)
        {
            turns[track] = 0.13 * (double) track;
        }

        picture.SetTurns    (turns);
        picture.SetAnimated (false);
        picture.SetPalette  ([] (const IDxuiTheme &) { return DiskPicturePalette { kGood, kFresh, kWeak, kBad, kBlue }; });
        picture.Layout      (kBounds, scaler);
    }


    static void  AssertEachCellIsFound (const DiskPicture & picture)
    {
        for (int track = 0; track < DiskPicture::kTrackCount; track++)
        {
            for (int sector = 0; sector < DiskPicture::kSectorsPerTrack; sector++)
            {
                int  col = -1;
                int  row = -1;



                Assert::IsTrue   (picture.TryFindTipCell (picture.GetCellCenter (track, sector), col, row));
                Assert::AreEqual (track,  col);
                Assert::AreEqual (sector, row);
            }
        }
    }


    //  The cells painted on the disk, which MockDxuiPainter doesn't list.
    class CellPainter : public MockDxuiPainter
    {
    public:
        int  cells = 0;

        void  FillRingSector (float, float, float, float, float, float, double, double, int, uint32_t) override { cells++; }
    };


    static size_t  CountColor (const MockDxuiPainter & painter, uint32_t argb)
    {
        return (size_t) std::count_if (painter.Calls().begin(), painter.Calls().end(), [argb] (const RecordedPaintCall & call) { return call.argb == argb; });
    }


    TEST_METHOD (Disk_ThePointAtEachCellsCenter_IsTheCell)
    {
        DiskPicture  picture;



        Prepare (picture);
        AssertEachCellIsFound (picture);
    }


    TEST_METHOD (Grid_ThePointAtEachCellsCenter_IsTheCell)
    {
        DiskPicture  picture;



        Prepare (picture);
        picture.SetGridShown (true);
        AssertEachCellIsFound (picture);
    }


    TEST_METHOD (Disk_TheHubAndTheCorner_AreNoCell)
    {
        DiskPicture  picture;
        int          col = -1;
        int          row = -1;



        Prepare (picture);

        Assert::IsFalse (picture.TryFindTipCell (POINT { 210, 220 }, col, row), L"the hub");
        Assert::IsFalse (picture.TryFindTipCell (POINT { 12, 22 },   col, row), L"the corner");
    }


    TEST_METHOD (Disk_WithNoRoom_HasNoCells)
    {
        DiskPicture    picture;
        DxuiDpiScaler  scaler;
        int            col = -1;
        int            row = -1;



        picture.Layout (RECT {}, scaler);

        Assert::IsFalse (picture.TryFindTipCell (POINT { 0, 0 }, col, row));
    }


    TEST_METHOD (ArrowKeys_ChangeTheSelectedSector)
    {
        DiskPicture   picture;
        DxuiKeyEvent  key;



        Prepare (picture);
        picture.OnFocusChanged (true);

        key.kind = DxuiKeyEventKind::Down;
        key.vk   = VK_RIGHT;
        Assert::IsTrue (picture.OnKey (key));

        key.vk = VK_DOWN;
        Assert::IsTrue (picture.OnKey (key));

        Assert::AreEqual (std::wstring (L"Track 1, sector 1"), picture.GetAccessibleName());
    }


    TEST_METHOD (Grid_EachMark_HasItsColor_AndAFileIsHighlighted)
    {
        DiskPicture            picture;
        DiskPicture::CellList  cells = {};
        MockDxuiPainter        painter;
        MockDxuiTextRenderer   text;
        MockDxuiTheme          theme;



        Prepare (picture);
        picture.SetGridShown (true);

        cells[0].mark          = DiskPictureMark::Weak;
        cells[1].mark          = DiskPictureMark::Bad;
        cells[2].mark          = DiskPictureMark::Good;
        cells[3].mark          = DiskPictureMark::Good;
        cells[3].isHighlighted = true;
        cells[4].mark          = DiskPictureMark::Bad;
        cells[4].isHighlighted = true;

        picture.SetCells (cells);
        picture.Paint    (painter, text, theme);

        Assert::IsTrue (CountColor (painter, kGood) > 0);
        Assert::IsTrue (CountColor (painter, kWeak) > 0);
        Assert::IsTrue (CountColor (painter, kBlue) > 0);
        Assert::AreEqual (2 * CountColor (painter, kWeak), CountColor (painter, kBad), L"a bad sector of a highlighted file is marked bad");
    }


    //  An empty cell has two parts, its line and its inside.
    TEST_METHOD (Motion_IsOnlyForAnOutlineOnTheDisk_WithAnimationsOn)
    {
        DiskPicture  picture;

        Prepare (picture);
        picture.SetAnimated (true);
        Assert::IsFalse (picture.HasMotion(), L"no outline");

        picture.SetAreas ({ DiskPictureArea { 29, 33, 0.1, 0.2, L"" } });
        Assert::IsTrue (picture.HasMotion(), L"outline");

        picture.SetGridShown (true);
        Assert::IsFalse (picture.HasMotion(), L"grid");

        picture.SetGridShown (false);
        picture.SetAnimated  (false);
        Assert::IsFalse (picture.HasMotion(), L"animations off");
    }





    TEST_METHOD (Disk_ATrackWithNoSectorRead_HasNoCells)
    {
        static constexpr int   kTrack = 4;

        DiskPicture            picture;
        DiskPicture::CellList  cells = {};
        CellPainter            empty;
        CellPainter            started;
        MockDxuiTextRenderer   text;
        MockDxuiTheme          theme;



        Prepare (picture);
        picture.Paint (empty, text, theme);
        Assert::AreEqual (0, empty.cells, L"every track is a plain ring");

        cells[(size_t) kTrack * DiskPicture::kSectorsPerTrack + 3].mark = DiskPictureMark::Good;
        picture.SetCells (cells);
        picture.Paint    (started, text, theme);
        Assert::AreEqual (1 + 2 * (DiskPicture::kSectorsPerTrack - 1), started.cells, L"the cells of one track");
    }
};





