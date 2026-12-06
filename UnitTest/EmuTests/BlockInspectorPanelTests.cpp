#include "Pch.h"
#include "../EhmTestHelper.h"
#include "../Dxui/MockDxuiPainter.h"
#include "../Dxui/MockDxuiTextRenderer.h"
#include "FakeDiskFileIo.h"
#include "Devices/Disk/FilePath.h"
#include "Devices/Disk/Inspector/Blocks/BlockInspectorModel.h"
#include "Devices/Disk/Inspector/InspectorFormat.h"
#include "Machines/Apple2/Common/ProDosSkeleton.h"
#include "Machines/Apple2/Common/ProDosVolume.h"
#include "Ui/DiskInspector/Blocks/BlockFieldsView.h"
#include "Ui/DiskInspector/Blocks/BlockHeaderText.h"
#include "Ui/DiskInspector/Blocks/BlockHeaderView.h"
#include "Ui/DiskInspector/Blocks/BlockHexPane.h"
#include "Ui/DiskInspector/Blocks/BlockHexSource.h"
#include "Ui/DiskInspector/Blocks/BlockHexView.h"
#include "Ui/DiskInspector/Blocks/BlockDifferencesView.h"
#include "Ui/DiskInspector/Blocks/BlockImageTabs.h"
#include "Ui/DiskInspector/Blocks/BlockInspectorPanel.h"
#include "Ui/DiskInspector/Blocks/BlockMapGrid.h"
#include "Ui/DiskInspector/Blocks/BlockMapView.h"
#include "Ui/DiskInspector/InspectorMarquee.h"
#include "Core/NumberFormat.h"
#include "Core/UnicodeSymbols.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorPanelTests
//
//  Block mode's window parts without a window: the map's grid, a click and
//  a point on the map, a click on a linked field, typing in the hex view,
//  and the panel's status line, block number and typing through to the
//  model's edits.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (BlockInspectorPanelTests)
{
public:

    static constexpr size_t   kBlockBytes = 512;
    static constexpr size_t   k800KBlocks = 1600;
    static constexpr int64_t  kTime       = 1'700'000'000;
    static constexpr Word     kLoad       = 0x2000;

    static void OpenModel (FakeDiskFileIo & io, BlockInspectorModel & model)
    {
        vector<Byte>                     buffer (k800KBlocks * kBlockBytes, 0);
        vector<Byte>                     next;
        FilePayload                      payload;
        std::unique_ptr<BlockImageFile>  file;
        std::wstring                     error;



        AssertSucceeded (ProDosSkeleton::Write (buffer, "BLOCKS"));

        payload.bytes.assign (300, 0x5A);
        payload.type           = ProDosVolume::kTypeBinary;
        payload.loadAddress    = kLoad;
        payload.hasLoadAddress = true;

        AssertSucceeded (ProDosVolume (buffer).Write (FilePath::Parse ("SEED"), payload, next));

        io.files["vol.po"]  = next;
        io.stamps["vol.po"] = { next.size(), kTime };

        AssertSucceeded (BlockImageFile::Open (io, "vol.po", file, error));
        AssertSucceeded (model.Open (std::move (file)));
    }


    //  A volume with a file BIG of 200 blocks, and the blocks it uses.
    static void OpenBigFileModel (FakeDiskFileIo & io, BlockInspectorModel & model, vector<uint32_t> & outBlocks)
    {
        vector<Byte>                     buffer (k800KBlocks * kBlockBytes, 0);
        vector<Byte>                     next;
        FilePayload                      payload;
        std::unique_ptr<BlockImageFile>  file;
        std::wstring                     error;



        AssertSucceeded (ProDosSkeleton::Write (buffer, "BLOCKS"));

        payload.bytes.assign (200 * kBlockBytes, 0x5A);
        payload.type           = ProDosVolume::kTypeBinary;
        payload.loadAddress    = kLoad;
        payload.hasLoadAddress = true;

        AssertSucceeded (ProDosVolume (buffer).Write (FilePath::Parse ("BIG"), payload, next));

        io.files["vol.po"]  = next;
        io.stamps["vol.po"] = { next.size(), kTime };

        AssertSucceeded (BlockImageFile::Open (io, "vol.po", file, error));
        AssertSucceeded (model.Open (std::move (file)));

        for (uint32_t block = 0; block < k800KBlocks; block++)
        {
            if (model.GetOwners (block).find (L"BIG") != std::wstring::npos)
            {
                outBlocks.push_back (block);
            }
        }

        Assert::IsTrue (outBlocks.size() > 150);
    }


    static bool HasText (const MockDxuiTextRenderer & text, const std::wstring & part)
    {
        for (const RecordedTextCall & call : text.Calls())
        {
            if (call.text.find (part) != std::wstring::npos)
            {
                return true;
            }
        }

        return false;
    }


    TEST_METHOD (Grid_EveryCellIsInsideTheFrame)
    {
        RECT  last = {};



        for (uint32_t count : { 280u, 1600u, 65535u, 2'100'000u })
        {
            for (int width : { 97, 211, 437, 640, 1003 })
            {
                for (int height : { 61, 311, 800 })
                {
                    BlockMapGrid  grid (count, width, height);

                    if (grid.GetCellCount() == 0)
                    {
                        continue;
                    }

                    Assert::IsTrue ((double) grid.GetColumns() * grid.GetPitch() <= (double) width + 1e-9, L"the columns fit the frame's width");

                    for (uint32_t cell = 0; cell < grid.GetCellCount(); cell += std::max (1u, grid.GetCellCount() / 64))
                    {
                        last = grid.GetCellRect (cell);
                        Assert::IsTrue (last.right <= width && last.bottom <= height, L"each cell is inside the frame");
                    }

                    last = grid.GetCellRect (grid.GetCellCount() - 1);
                    Assert::IsTrue (last.right <= width && last.bottom <= height, L"the last cell too");
                }
            }
        }
    }


    TEST_METHOD (Grid_FitsEveryBlockAndFindsTheCellAtAPoint)
    {
        BlockMapGrid  floppy   (280, 400, 400);
        BlockMapGrid  hardDisk (65535, 300, 300);
        BlockMapGrid  huge     (2'100'000, 300, 300);
        POINT         at       = floppy.GetCellOrigin (17);



        Assert::AreEqual ((uint32_t) 1, floppy.GetBlocksPerCell());
        Assert::IsTrue (floppy.GetCellPx() > BlockMapGrid::kMinCellPx);
        Assert::IsTrue ((uint64_t) floppy.GetColumns() * floppy.GetRows() >= 280);

        Assert::AreEqual ((uint32_t) 1, hardDisk.GetBlocksPerCell(), L"a block a cell while a block is at least a pixel");
        Assert::AreEqual (0, hardDisk.GetGapPx(), L"cells this small touch");
        Assert::IsTrue   (hardDisk.GetRows() * hardDisk.GetPitch() <= 300.0);
        Assert::AreEqual (65534u, hardDisk.GetLastBlock (hardDisk.GetCellCount() - 1));
        Assert::IsTrue   (huge.GetBlocksPerCell() > 1, L"blocks less than a pixel are joined");
        Assert::IsTrue   (huge.GetPitch() >= 1.0);

        Assert::AreEqual ((int64_t) 17, floppy.FindCellAt (at.x + 1, at.y + 1));
        Assert::AreEqual ((int64_t) -1, floppy.FindCellAt (-1, 0));
    }


    TEST_METHOD (Grid_PicksTheMoreNotableRole)
    {
        Assert::IsTrue (BlockMap::PickRole (SectorRole::FileData, SectorRole::CrossLinked) == SectorRole::CrossLinked);
        Assert::IsTrue (BlockMap::PickRole (SectorRole::IndexBlock, SectorRole::Free) == SectorRole::IndexBlock);
    }


    TEST_METHOD (MapView_AClickSelectsTheBlockAndAPointDescribesIt)
    {
        FakeDiskFileIo       io;
        BlockInspectorModel  model;
        BlockMapView         view;
        DxuiDpiScaler        scaler;
        DxuiMouseEvent       ev;
        uint32_t             selected = UINT32_MAX;
        std::wstring         hover;
        BlockMapGrid         grid (k800KBlocks, 400, 400);
        POINT                at     = grid.GetCellOrigin (2);



        OpenModel (io, model);

        view.SetModel    (&model);
        view.SetOnSelect ([&] (uint32_t block) { selected = block; });
        view.SetOnHover  ([&] (const std::wstring & text) { hover = text; });
        view.Layout      (RECT { 0, 0, 400, 400 }, scaler);

        ev.kind        = DxuiMouseEventKind::Move;
        ev.positionDip = { at.x + 1, at.y + 1 };
        view.OnMouse (ev);

        Assert::AreEqual (std::wstring (L"Block 2: Volume header"), hover);

        ev.kind   = DxuiMouseEventKind::Down;
        ev.button = DxuiMouseButton::Left;
        view.OnMouse (ev);

        Assert::AreEqual (2u, selected);
    }


    TEST_METHOD (Grid_EachZoomDrawsEveryCellLargerThanTheLast)
    {
        BlockMapGrid  fit    (65535, 300, 300);
        double        before = 0.0;
        double        zoom   = 1.0;
        bool          isGap  = false;



        for (zoom = 1.0; zoom < 40.0; zoom *= 1.25)
        {
            BlockMapGrid  grid (65535, fit.GetBlockColumns(), fit.GetBlockPx() * zoom);
            double        size = grid.GetPitch() - grid.GetGapPx();

            Assert::AreEqual ((uint32_t) 1, grid.GetGroup());
            Assert::IsTrue   (size > before, std::format (L"a cell at zoom {} is {} px, after {} px", zoom, size, before).c_str());

            isGap  = isGap || grid.GetGapPx() > 0;
            before = size;
        }

        Assert::IsTrue (isGap, L"the cells are drawn apart once they are large enough");
    }


    TEST_METHOD (MapView_AFlightZoomsOutThenInToTheHighlightedBlocks)
    {
        FakeDiskFileIo       io;
        BlockInspectorModel  model;
        BlockMapView         view;
        DxuiDpiScaler        scaler;
        std::wstring         tip;
        RECT                 anchor = {};
        double               start  = 0.0;
        double               least  = 0.0;
        double               ms     = 0.0;



        OpenModel (io, model);

        view.SetModel    (&model);
        view.SetZoomable (true);
        view.Layout      (RECT { 0, 0, 400, 400 }, scaler);
        view.Refresh();

        //  Zoomed in on the first blocks, then a block in the middle of the
        //  volume is highlighted.
        view.StepZoomAt (100, { 1, 1 });
        start = view.GetZoom();
        least = start;

        model.HighlightBlocks ({ 820 });
        view.Refresh();
        view.StartFlight (0.0);
        Assert::IsTrue (view.IsFlying());

        for (ms = 0.0; view.StepFlight (ms); ms += 20.0)
        {
            least = std::min (least, view.GetZoom());
        }

        Assert::IsFalse (view.IsFlying());
        Assert::IsTrue  (least < start && least < view.GetZoom(), std::format (L"from {} out to {} and in to {}", start, least, view.GetZoom()).c_str());
        Assert::IsTrue  (view.GetTooltip ({ 200, 200 }, tip, anchor));
        Assert::IsTrue  (tip.starts_with (L"Block 820\n"), tip.c_str());

        //  A zoom ends a flight.
        view.StartFlight (ms);
        view.StepZoom (-1);
        Assert::IsFalse (view.IsFlying());
    }


    TEST_METHOD (Grid_EveryGapIsOnePixelAndEachPixelIsInTheCellDrawnThere)
    {
        BlockMapGrid  fit  (65535, 437, 311);
        BlockMapGrid  zoom (65535, fit.GetBlockColumns(), fit.GetBlockPx() * 5.0);



        for (const BlockMapGrid * grid : { &fit, &zoom })
        {
            int  x = 0;
            int  c = 0;

            for (c = 0; c + 1 < grid->GetColumns(); c++)
            {
                RECT  a = grid->GetCellRect ((uint32_t) c);
                RECT  b = grid->GetCellRect ((uint32_t) c + 1);

                Assert::AreEqual ((LONG) grid->GetGapPx(), b.left - a.right, std::format (L"the gap after column {}", c).c_str());
            }

            for (x = 0; x < grid->GetColumns() * (int) grid->GetPitch() - 2; x++)
            {
                int64_t  cell = grid->FindCellAt (x, 0);
                RECT     r    = grid->GetCellRect ((uint32_t) cell);

                Assert::IsTrue (cell >= 0 && x >= r.left && x <= r.right, std::format (L"pixel {} in cell {}", x, cell).c_str());
            }
        }
    }


    TEST_METHOD (MapView_FreeSpaceIsNotDimmedAndRunsAreLabeledWithTheirFile)
    {
        FakeDiskFileIo             io;
        BlockInspectorModel        model;
        BlockMapView               view;
        DxuiDpiScaler              scaler;
        DxuiDarkTheme              theme;
        MockDxuiPainter            painter;
        MockDxuiTextRenderer       text;
        BlockMapGrid               grid (k800KBlocks, 400, 400);
        POINT                      at   = grid.GetCellOrigin (grid.GetCellOf (1500));
        vector<DxuiTooltipSwatch>  plain;
        vector<DxuiTooltipSwatch>  dimmed;
        uint32_t                   seed = 0;



        OpenModel (io, model);

        view.SetModel    (&model);
        view.SetZoomable (true);
        view.Layout      (RECT { 0, 0, 400, 400 }, scaler);
        view.Refresh();

        Assert::IsTrue (view.GetTooltipSwatches ({ at.x + 1, at.y + 1 }, plain));

        model.HighlightBlocks ({ 2 });
        view.Refresh();
        Assert::IsTrue   (view.GetTooltipSwatches ({ at.x + 1, at.y + 1 }, dimmed));
        Assert::AreEqual (plain[0].argb, dimmed[0].argb, L"free space is not dimmed while other blocks are highlighted");

        //  At the closest zoom, the file's block has its name.
        while (seed < k800KBlocks && model.GetOwners (seed).find (L"SEED") == std::wstring::npos)
        {
            seed++;
        }

        Assert::IsTrue (seed < k800KBlocks);

        model.ClearHighlight();
        at = grid.GetCellOrigin (grid.GetCellOf (seed));
        view.StepZoomAt (100, { at.x + 1, at.y + 1 });
        view.Paint (painter, text, theme);

        Assert::IsTrue  (HasText (text, L"SEED"));
        Assert::IsFalse (HasText (text, L"1,500"), L"blocks are not labeled with their numbers");
    }


    TEST_METHOD (MapView_ATallRunHasItsNameCenteredInTheWholeRun)
    {
        static constexpr float  kMostCell = 48.0f;

        FakeDiskFileIo              io;
        BlockInspectorModel         model;
        BlockMapView                view;
        DxuiDpiScaler               scaler;
        DxuiDarkTheme               theme;
        MockDxuiPainter             painter;
        MockDxuiTextRenderer        text;
        BlockMapGrid                grid (k800KBlocks, 400, 400);
        vector<uint32_t>            blocks;
        POINT                       at    = {};
        const RecordedTextCall    * label = nullptr;



        OpenBigFileModel (io, model, blocks);

        view.SetModel    (&model);
        view.SetZoomable (true);
        view.Layout      (RECT { 0, 0, 400, 400 }, scaler);
        view.Refresh();

        at = grid.GetCellOrigin (grid.GetCellOf (blocks[blocks.size() / 2]));
        view.StepZoomAt (100, { at.x + 1, at.y + 1 });
        view.Paint (painter, text, theme);

        for (const RecordedTextCall & call : text.Calls())
        {
            label = (call.text == L"BIG") ? &call : label;
        }

        Assert::IsNotNull (label);
        Assert::IsTrue    (label->height > kMostCell * 2, L"the name's rectangle spans the rows of the run, not one row");
        Assert::IsTrue    (label->vAlign == DxuiTextVAlign::Center);
    }


    TEST_METHOD (MapView_AFlightDoesNotZoomOutToAFileAsWideAsTheMap)
    {
        FakeDiskFileIo        io;
        BlockInspectorModel   model;
        BlockMapView          view;
        DxuiDpiScaler         scaler;
        BlockMapGrid          grid (k800KBlocks, 400, 400);
        vector<uint32_t>      blocks;
        POINT                 at     = {};
        double                start  = 0.0;
        double                ms     = 0.0;
        std::wstring          tip;
        RECT                  anchor = {};



        OpenBigFileModel (io, model, blocks);

        view.SetModel    (&model);
        view.SetZoomable (true);
        view.Layout      (RECT { 0, 0, 400, 400 }, scaler);
        view.Refresh();

        //  Zoomed in on the file, selecting all of it leaves the map as it is.
        at = grid.GetCellOrigin (grid.GetCellOf (blocks[blocks.size() / 2]));
        view.StepZoomAt (100, { at.x + 1, at.y + 1 });
        start = view.GetZoom();

        model.HighlightBlocks (blocks);
        view.Refresh();
        view.StartFlight (0.0);
        Assert::IsFalse  (view.IsFlying(), L"part of the file is in view");
        Assert::AreEqual (start, view.GetZoom());

        //  Zoomed in on the last blocks, away from the file, the map goes to
        //  the file's first block at the same zoom.
        model.ClearHighlight();
        view.Fit();
        at = grid.GetCellOrigin (grid.GetCellOf ((uint32_t) k800KBlocks - 1));
        view.StepZoomAt (100, { at.x + 1, at.y + 1 });
        start = view.GetZoom();

        model.HighlightBlocks (blocks);
        view.Refresh();
        view.StartFlight (0.0);
        Assert::IsTrue (view.IsFlying());

        for (ms = 0.0; view.StepFlight (ms); ms += 20.0)
        {
            Assert::IsTrue (view.GetZoom() >= start - 1e-9, L"the flight never zooms out");
        }

        Assert::AreEqual (start, view.GetZoom());
        Assert::IsTrue   (view.GetTooltip ({ 200, 200 }, tip, anchor));
        Assert::IsTrue   (tip.find (L"BIG") != std::wstring::npos, tip.c_str());
    }


    TEST_METHOD (MapView_ALargeFileHasItsNameAtTheWholeVolumeView)
    {
        FakeDiskFileIo        io;
        BlockInspectorModel   model;
        BlockMapView          view;
        DxuiDpiScaler         scaler;
        DxuiDarkTheme         theme;
        MockDxuiPainter       painter;
        MockDxuiTextRenderer  text;
        vector<uint32_t>      blocks;



        OpenBigFileModel (io, model, blocks);

        view.SetModel    (&model);
        view.SetZoomable (true);
        view.Layout      (RECT { 0, 0, 400, 400 }, scaler);
        view.Refresh();
        view.Paint (painter, text, theme);

        Assert::IsTrue (view.IsAtFit());
        Assert::IsTrue (HasText (text, L"BIG"), L"the file's rows have room for its name");
    }


    //  A second volume of the same size, set on a view that drew the first,
    //  is drawn as a new view draws it.
    TEST_METHOD (MapView_AnotherVolumeOfTheSameSize_IsDrawnAfresh)
    {
        FakeDiskFileIo        bigIo;
        FakeDiskFileIo        seedIo;
        BlockInspectorModel   big;
        BlockInspectorModel   seed;
        BlockMapView          reused;
        BlockMapView          fresh;
        DxuiDpiScaler         scaler;
        DxuiDarkTheme         theme;
        MockDxuiPainter       first;
        MockDxuiPainter       reusedPainter;
        MockDxuiPainter       freshPainter;
        MockDxuiTextRenderer  text;
        vector<uint32_t>      blocks;



        OpenBigFileModel (bigIo, big, blocks);
        OpenModel        (seedIo, seed);

        //  The marquee's dashes move with the clock, so both paints use one time.
        InspectorMarquee::SetFrozenClockMs (1000.0);

        reused.SetModel (&big);
        reused.Layout   (RECT { 0, 0, 400, 400 }, scaler);
        reused.Refresh();
        reused.Paint    (first, text, theme);

        reused.SetModel (&seed);
        reused.Refresh();
        reused.Paint    (reusedPainter, text, theme);

        fresh.SetModel (&seed);
        fresh.Layout   (RECT { 0, 0, 400, 400 }, scaler);
        fresh.Refresh();
        fresh.Paint    (freshPainter, text, theme);

        InspectorMarquee::SetFrozenClockMs (-1.0);

        Assert::AreEqual (freshPainter.Calls().size(), reusedPainter.Calls().size());

        for (size_t i = 0; i < freshPainter.Calls().size(); i++)
        {
            Assert::AreEqual (freshPainter.Calls()[i].argb, reusedPainter.Calls()[i].argb, std::format (L"paint call {}", i).c_str());
        }
    }


    TEST_METHOD (MapView_FilesWithTheSameNameAreEachLabeled)
    {
        FakeDiskFileIo                   io;
        BlockInspectorModel              model;
        BlockMapView                     view;
        DxuiDpiScaler                    scaler;
        DxuiDarkTheme                    theme;
        MockDxuiPainter                  painter;
        MockDxuiTextRenderer             text;
        vector<Byte>                     buffer (k800KBlocks * kBlockBytes, 0);
        vector<Byte>                     next;
        FilePayload                      payload;
        std::unique_ptr<BlockImageFile>  file;
        std::wstring                     error;
        int                              count = 0;



        AssertSucceeded (ProDosSkeleton::Write (buffer, "BLOCKS"));

        payload.bytes.assign (200 * kBlockBytes, 0x5A);
        payload.type           = ProDosVolume::kTypeBinary;
        payload.loadAddress    = kLoad;
        payload.hasLoadAddress = true;

        for (const char * directory : { "ONE", "TWO" })
        {
            AssertSucceeded (ProDosVolume (buffer).CreateDirectory (FilePath::Parse (directory), next));
            buffer = next;
            AssertSucceeded (ProDosVolume (buffer).Write (FilePath::Parse (std::string (directory) + "/BIG"), payload, next));
            buffer = next;
        }

        io.files["vol.po"]  = buffer;
        io.stamps["vol.po"] = { buffer.size(), kTime };

        AssertSucceeded (BlockImageFile::Open (io, "vol.po", file, error));
        AssertSucceeded (model.Open (std::move (file)));

        view.SetModel    (&model);
        view.SetZoomable (true);
        view.Layout      (RECT { 0, 0, 400, 400 }, scaler);
        view.Refresh();
        view.Paint (painter, text, theme);

        for (const RecordedTextCall & call : text.Calls())
        {
            count += (call.text == L"BIG") ? 1 : 0;
        }

        Assert::AreEqual (2, count, L"each file named BIG has its name");
    }


    TEST_METHOD (MapView_ZoomStepsEvenlyToALargeCellAndTipsAsTheFileMapGrid)
    {
        FakeDiskFileIo             io;
        BlockInspectorModel        model;
        BlockMapView               view;
        DxuiDpiScaler              scaler;
        std::wstring               tip;
        RECT                       anchor = {};
        vector<DxuiTooltipSwatch>  swatches;
        BlockMapGrid               grid (k800KBlocks, 400, 400);
        POINT                      at     = grid.GetCellOrigin (2);
        int                        steps  = 0;



        OpenModel (io, model);

        view.SetModel    (&model);
        view.SetZoomable (true);
        view.Layout      (RECT { 0, 0, 400, 400 }, scaler);
        view.Refresh();

        Assert::IsTrue (view.GetTooltip ({ at.x + 1, at.y + 1 }, tip, anchor));
        Assert::AreEqual (std::wstring (L"Block 2\nVolume header"), tip);
        Assert::IsTrue   (view.GetTooltipSwatches ({ at.x + 1, at.y + 1 }, swatches));
        Assert::AreEqual (1, swatches[0].line);

        //  After a zoom about block 2, block 2 is under the point.
        view.StepZoomAt (3, { at.x + 1, at.y + 1 });
        Assert::IsTrue (view.GetTooltip ({ at.x + 1, at.y + 1 }, tip, anchor));
        Assert::AreEqual (std::wstring (L"Block 2\nVolume header"), tip);
        view.Fit();

        while (!view.IsAtMost() && steps < 100)
        {
            double  before = view.GetZoom();

            view.StepZoom (1);
            Assert::IsTrue (view.GetZoom() / before < 1.3, L"each step zooms by about the same ratio");
            steps++;
        }

        Assert::IsTrue (steps >= 5, std::format (L"{} steps", steps).c_str());
    }


    TEST_METHOD (FieldsView_IsAListWithAHeaderUnderItsHeading)
    {
        DxuiDpiScaler         scaler;
        BlockFieldsView       view;
        DxuiDarkTheme         theme;
        MockDxuiPainter       painter;
        MockDxuiTextRenderer  text;
        vector<BlockField>    fields (2);
        RECT                  list = {};
        RECT                  cell = {};



        fields[0].label = L"Next";
        fields[1].label = L"Previous";

        view.SetHeading (L"Fields in block 2");
        view.SetFields  (fields);
        view.Layout     (RECT { 0, 0, 300, 200 }, scaler);
        view.Paint      (painter, text, theme);

        list = view.GetList().GetBounds();

        Assert::AreEqual (scaler.ToPx ((int) BlockFieldsView::kRowDip), (int) list.top, L"the list is under the heading");
        Assert::IsTrue   (view.GetList().GetHeaderHeightPx() > 0, L"the list has a header, so its columns resize");
        Assert::IsTrue   (view.GetList().GetCellRectPx (1, 1, cell));
        Assert::AreEqual (1, view.FindRowAt ({ list.left + (cell.left + cell.right) / 2, list.top + (cell.top + cell.bottom) / 2 }));
    }


    TEST_METHOD (FieldsView_TheSameBlocksFieldsKeepTheRowsWhereTheyWere)
    {
        DxuiDpiScaler       scaler;
        BlockFieldsView     view;
        vector<BlockField>  fields (40);
        DxuiMouseEvent      ev;



        view.SetFields (fields);
        view.Layout    (RECT { 0, 0, 300, 200 }, scaler);

        ev.kind        = DxuiMouseEventKind::Wheel;
        ev.wheelDelta  = -2.0f;
        ev.positionDip = { 10, 100 };
        Assert::IsTrue (view.OnMouse (ev));
        Assert::IsTrue (view.GetList().GetTopRow() > 0);

        //  As marking the field under the pointer draws the block again.
        view.UpdateFields (fields);
        Assert::IsTrue (view.GetList().GetTopRow() > 0, L"the rows stay scrolled");

        view.SetFields (fields);
        Assert::AreEqual (0, view.GetList().GetTopRow(), L"a new block's fields start at the top");
    }


    TEST_METHOD (FieldsView_AClickOnALinkedFieldFollowsIt)
    {
        DxuiDpiScaler         scaler;
        BlockFieldsView       view;
        DxuiDarkTheme         theme;
        MockDxuiPainter       painter;
        MockDxuiTextRenderer  text;
        vector<BlockField>    fields (2);
        DxuiMouseEvent        ev;
        int64_t               followed = -1;
        RECT                  list     = {};
        RECT                  cell     = {};
        auto                  center   = [&] (int row, size_t column) -> POINT
        {
            Assert::IsTrue (view.GetList().GetCellRectPx (row, column, cell));
            return { list.left + (cell.left + cell.right) / 2, list.top + (cell.top + cell.bottom) / 2 };
        };



        fields[0].label = L"Plain";
        fields[1].label = L"Next directory block";
        fields[1].link  = 3;

        view.SetFields   (fields);
        view.SetOnFollow ([&] (const BlockField * field) { followed = field->link; });
        view.Layout      (RECT { 0, 0, 300, 200 }, scaler);
        view.Paint       (painter, text, theme);

        list           = view.GetList().GetBounds();
        ev.kind        = DxuiMouseEventKind::Down;
        ev.button      = DxuiMouseButton::Left;
        ev.positionDip = center (0, 2);
        view.OnMouse (ev);

        Assert::AreEqual ((int64_t) -1, followed, L"a field with no link isn't followed");

        ev.positionDip = center (1, 1);
        view.OnMouse (ev);

        Assert::AreEqual ((int64_t) -1, followed, L"a click on the field's label isn't on its link");

        ev.positionDip = center (1, 2);
        view.OnMouse (ev);

        Assert::AreEqual ((int64_t) 3, followed, L"a click on the linked value follows it");
    }


    TEST_METHOD (HexView_TwoDigitsSetOneByteAndMoveTheCaret)
    {
        BlockHexView                                 hex;
        BlockHexSource                               source;
        std::array<Byte, kBlockBytes>                bytes  = {};
        vector<std::tuple<uint64_t, bool, wchar_t>>  typed;



        source.SetBytes (bytes);
        hex.SetSource   (&source);
        hex.GetHostEdit().SetEditing (true);
        hex.GetHostEdit().SetOnType ([&] (uint64_t offset, bool isHex, bool isHigh, wchar_t ch) { (void) isHex; typed.push_back ({ offset, isHigh, ch }); return true; });
        hex.GoToOffset  (10);

        Assert::IsTrue (hex.OnChar (L'A'));
        Assert::IsTrue (hex.OnChar (L'5'));

        Assert::AreEqual ((size_t) 2, typed.size());
        Assert::IsTrue (typed[0] == std::tuple<uint64_t, bool, wchar_t> (10, true, L'A'));
        Assert::IsTrue (typed[1] == std::tuple<uint64_t, bool, wchar_t> (10, false, L'5'));
        Assert::AreEqual ((uint64_t) 11, hex.GetCaret());
    }


    TEST_METHOD (Panel_ShowsTheBlockAndTypingEditsIt)
    {
        FakeDiskFileIo        io;
        BlockInspectorModel   model;
        BlockInspectorPanel   panel;
        DxuiDarkTheme         theme;
        DxuiDpiScaler         scaler;
        MockDxuiPainter       painter;
        MockDxuiTextRenderer  text;



        OpenModel (io, model);

        panel.Init   (&model, nullptr, &theme, nullptr, &text);
        panel.Layout (RECT { 0, 0, 1180, 700 }, scaler);
        panel.GetSelector().SelectBlock (2);
        panel.Paint  (painter, text, theme);

        Assert::IsTrue (HasText (text, L"Block 2"));
        Assert::IsTrue (HasText (text, L"Volume header"));

        panel.GetSelector().SelectBlock (300);
        panel.GetHexView()->GoToOffset (panel.GetHexPane().ToViewOffset (300, 4));

        Assert::IsFalse (panel.GetHexView()->OnChar (L'C'), L"typing doesn't edit until Edit block");
        Assert::IsTrue  (model.GetEdits().IsEmpty());

        panel.SetEditing (true);

        //  As a window delivers a keystroke: the key-down, then the character.
        for (wchar_t ch : { L'C', L'3' })
        {
            (void) panel.GetHexView()->OnKey (DxuiKeyEvent { DxuiKeyEventKind::Down, (WPARAM) ch });
            Assert::IsTrue (panel.GetHexView()->OnKey (DxuiKeyEvent { DxuiKeyEventKind::Char, (WPARAM) ch }));
        }

        Assert::IsTrue (model.GetEdits().IsChanged (300, 4));
        Assert::AreEqual (1, model.GetEdits().CountChangedBytes(), L"both digits went into one byte");
    }


    //  This image with byte 4 of block 300 changed in the other image, which
    //  the model compares with it, and the panel at block 300.
    static void OpenComparison (FakeDiskFileIo & io, BlockInspectorModel & model, BlockInspectorPanel & panel, DxuiDarkTheme & theme, MockDxuiTextRenderer & text)
    {
        DxuiDpiScaler                    scaler;
        MockDxuiPainter                  painter;
        std::unique_ptr<BlockImageFile>  other;
        std::wstring                     error;
        vector<Byte>                     bytes;



        OpenModel (io, model);

        bytes = io.files["vol.po"];
        bytes[300 * kBlockBytes + 4] ^= 0xFF;
        io.files["other.po"]  = bytes;
        io.stamps["other.po"] = { bytes.size(), kTime };

        AssertSucceeded (BlockImageFile::Open (io, "other.po", other, error));
        AssertSucceeded (model.CompareWith (std::move (other)));

        panel.Init   (&model, nullptr, &theme, nullptr, &text);
        panel.Layout (RECT { 0, 0, 1180, 700 }, scaler);
        panel.GetSelector().SelectBlock (300);

        //  The hex view measures its cells on the first paint.
        panel.Paint  (painter, text, theme);
        panel.Paint  (painter, text, theme);
    }


    TEST_METHOD (Panel_WhileComparingEachImageHasAViewAndADifferingByteIsMarkedInBoth)
    {
        FakeDiskFileIo        io;
        BlockInspectorModel   model;
        BlockInspectorPanel   panel;
        DxuiDarkTheme         theme;
        MockDxuiTextRenderer  text;
        BlockHexView        * viewB = nullptr;
        uint64_t              at    = 0;
        uint8_t               byte  = 0;



        OpenComparison (io, model, panel, theme, text);

        viewB = &panel.GetHexPane().GetHexViewB();
        at    = panel.GetHexPane().ToViewOffset (300, 4);

        Assert::IsTrue (viewB->IsVisible(), L"B's view is visible while comparing");
        Assert::IsTrue (HasText (text, L"vol.po") && HasText (text, L"other.po"), L"each view is titled with its file name");

        viewB->GetSource()->ReadBytes (at, std::span<uint8_t> (&byte, 1));
        Assert::AreEqual ((uint8_t) 0xFF, byte, L"B's view has B's bytes");

        //  Ctrl+C copies the selected bytes, and in B's view they are B's.
        viewB->SelectByte (at, DxuiHexViewTypes::Column::Hex);
        Assert::AreEqual (std::wstring (L"FF"), viewB->GetSelectionText());

        model.EndComparison();
        panel.Refresh();

        Assert::IsFalse (viewB->IsVisible(), L"B's view is hidden when comparing ends");
    }


    TEST_METHOD (Panel_OpeningAComparisonSelectsTheDifferencesTabAndItsFirstRow)
    {
        FakeDiskFileIo        io;
        BlockInspectorModel   model;
        BlockInspectorPanel   panel;
        DxuiDarkTheme         theme;
        MockDxuiTextRenderer  text;



        OpenComparison (io, model, panel, theme, text);

        Assert::IsTrue   (panel.GetShownTab() == BlockInspectorPanel::Tab::Differences);
        Assert::AreEqual (0, panel.GetDifferences().GetSelected(), L"the first row");
        Assert::IsFalse  (panel.GetDifferences().GetItems().empty());
        Assert::IsTrue   (HasText (text, BlockDifferenceText::FormatSummary (model.GetVolumeDifferences(), BlockHeaderText::GetSideNames (model))), L"the summary is over the tabs");
    }

    TEST_METHOD (Panel_AClickOnTabBMakesBTheActiveImage)
    {
        FakeDiskFileIo        io;
        BlockInspectorModel   model;
        BlockInspectorPanel   panel;
        DxuiDarkTheme         theme;
        MockDxuiTextRenderer  text;
        DxuiMouseEvent        ev;
        RECT                  tab   = {};



        OpenComparison (io, model, panel, theme, text);

        Assert::AreEqual ((size_t) 2, panel.GetImageTabs().GetTabs().size());

        //  A click on the bar beside the preview does nothing; the preview
        //  takes the clicks.
        tab            = panel.GetImageTabs().GetTabs()[1];
        ev.button      = DxuiMouseButton::Left;
        ev.positionDip = { tab.left + 2, (tab.top + tab.bottom) / 2 };
        ev.kind        = DxuiMouseEventKind::Down;
        panel.OnMouse (ev);
        ev.kind        = DxuiMouseEventKind::Up;
        panel.OnMouse (ev);

        Assert::IsTrue (&panel.GetCompare().GetActiveModel() == &model, L"A's maps are drawn after a click on the bar");

        tab            = panel.GetImageTabs().GetThumbRect (1);
        ev.positionDip = { (tab.left + tab.right) / 2, (tab.top + tab.bottom) / 2 };
        ev.kind        = DxuiMouseEventKind::Down;
        panel.OnMouse (ev);
        ev.kind        = DxuiMouseEventKind::Up;
        panel.OnMouse (ev);

        Assert::IsTrue (&panel.GetCompare().GetActiveModel() == model.GetOtherModel(), L"B's maps are drawn after a click on B's preview");
        Assert::IsTrue (panel.GetContents().GetTree().GetItemCount() > 0, L"and Contents is B's");

        model.EndComparison();
        panel.Refresh();

        Assert::IsTrue (&panel.GetCompare().GetActiveModel() == &model, L"A again once comparing ends");
    }

    TEST_METHOD (Panel_TypingInEachViewEditsItsOwnImage)
    {
        FakeDiskFileIo        io;
        BlockInspectorModel   model;
        BlockInspectorPanel   panel;
        DxuiDarkTheme         theme;
        MockDxuiTextRenderer  text;
        BlockHexView        * viewB = nullptr;



        OpenComparison (io, model, panel, theme, text);

        viewB = &panel.GetHexPane().GetHexViewB();

        panel.SetEditing (true);
        viewB->GoToOffset (panel.GetHexPane().ToViewOffset (300, 6));

        for (wchar_t ch : { L'C', L'3' })
        {
            (void) viewB->OnKey (DxuiKeyEvent { DxuiKeyEventKind::Down, (WPARAM) ch });
            (void) viewB->OnKey (DxuiKeyEvent { DxuiKeyEventKind::Char, (WPARAM) ch });
        }

        Assert::IsTrue (model.GetEdits().IsEmpty(), L"typing in B's view doesn't change A");
        Assert::IsTrue (model.GetOtherModel()->GetEdits().IsChanged (300, 6), L"B's view edits B's block");
        Assert::IsTrue (panel.IsEditingB(), L"the edit commands act on B");
        Assert::IsTrue (model.HasUnsavedEdits(), L"B's edits are unsaved");

        panel.GetHexView()->GoToOffset (panel.GetHexPane().ToViewOffset (300, 4));

        for (wchar_t ch : { L'C', L'3' })
        {
            (void) panel.GetHexView()->OnKey (DxuiKeyEvent { DxuiKeyEventKind::Down, (WPARAM) ch });
            (void) panel.GetHexView()->OnKey (DxuiKeyEvent { DxuiKeyEventKind::Char, (WPARAM) ch });
        }

        Assert::IsTrue   (model.GetEdits().IsChanged (300, 4), L"A's view edits A's block");
        Assert::IsFalse  (model.GetOtherModel()->GetEdits().IsChanged (300, 4));
        Assert::AreEqual ((size_t) 2, model.CountUnsavedBlocks(), L"a block in each image");
    }


    TEST_METHOD (HexPane_ShownBlocksReachEveryRowInView)
    {
        BlockHexPane::ShownRows  rows;
        uint32_t                 first = 0;
        uint32_t                 last  = 0;



        //  Before the view measures a row, its height is used: 600 pixels
        //  of 18-pixel rows of 16 bytes is more than the first 512-byte block.
        rows.perRow     = 16;
        rows.heightPx   = 600;
        rows.rowGuessPx = 18;

        BlockHexPane::FindShownBlocks (rows, 512, 1600, first, last);
        Assert::AreEqual (0u, first);
        Assert::AreEqual (1u, last, L"the second block is in view before the rows are measured");

        //  Once measured, the row partly in view at the bottom counts.
        rows.rowCap = 32;
        BlockHexPane::FindShownBlocks (rows, 512, 1600, first, last);
        Assert::AreEqual (1u, last, L"the row partly in view is the next block's");

        rows.topRow = 32 * 1599;
        BlockHexPane::FindShownBlocks (rows, 512, 1600, first, last);
        Assert::AreEqual (1599u, first);
        Assert::AreEqual (1599u, last, L"the last block is the last");
    }


    TEST_METHOD (Panel_EveryBlockInViewIsDrawn)
    {
        FakeDiskFileIo        io;
        BlockInspectorModel   model;
        BlockInspectorPanel   panel;
        DxuiDarkTheme         theme;
        DxuiDpiScaler         scaler;
        MockDxuiPainter       painter;
        MockDxuiTextRenderer  text;
        uint32_t              first  = 0;
        uint32_t              last   = 0;
        uint64_t              perRow = 1;



        OpenModel (io, model);

        panel.Init   (&model, nullptr, &theme, nullptr, &text);
        panel.Layout (RECT { 0, 0, 1180, 700 }, scaler);
        panel.GetSelector().SelectBlock (300);
        panel.Paint  (painter, text, theme);

        //  Block 300's last rows at the top, so block 301 starts in view.
        perRow = (uint64_t) std::max (1, panel.GetHexView()->GetBytesPerRow());
        panel.GetHexView()->SetTopRow ((panel.GetHexPane().ToViewOffset (301, 0) - 2 * perRow) / perRow);
        panel.Paint  (painter, text, theme);
        panel.Paint  (painter, text, theme);

        panel.GetHexPane().GetShownBlocks (first, last);

        Assert::IsTrue  (last > first, L"more than one block is in view");
        Assert::IsFalse (panel.GetHexPane().IsMissingBlocks(), L"each block in view is drawn");

        for (uint32_t block = first; block <= last; block++)
        {
            Assert::IsFalse (panel.GetHexView()->GetSource()->IsByteAbsent (panel.GetHexPane().ToViewOffset (block, 0)), std::format (L"block {} has bytes", block).c_str());
        }
    }


    TEST_METHOD (Panel_SavingBsEditsWritesBsFile)
    {
        FakeDiskFileIo        io;
        BlockInspectorModel   model;
        BlockInspectorPanel   panel;
        DxuiDarkTheme         theme;
        MockDxuiTextRenderer  text;
        std::wstring          error;
        vector<Byte>          before;



        OpenComparison (io, model, panel, theme, text);

        before = io.files["vol.po"];

        Assert::IsTrue (model.GetOtherModel()->TypeAt (300, 6, true, true, L'C'));
        AssertSucceeded (model.GetOtherModel()->ApplyEdits (error));

        Assert::AreEqual ((Byte) 0xC0, (Byte) (io.files["other.po"][300 * kBlockBytes + 6] & 0xF0), L"B's file has B's edit");
        Assert::IsTrue   (io.files["vol.po"] == before, L"A's file is as it was");
    }

    TEST_METHOD (Panel_ABlockIsDrawnOnlyAfterTheWorkerLoadsIt)
    {
        FakeDiskFileIo        io;
        BlockInspectorModel   model;
        BlockInspectorWorker  worker;
        BlockInspectorPanel   panel;
        DxuiDarkTheme         theme;
        DxuiDpiScaler         scaler;
        MockDxuiPainter       painter;
        MockDxuiTextRenderer  text;
        constexpr uint32_t    kFarBlock = 300;



        OpenModel (io, model);

        panel.Init   (&model, &worker, &theme, nullptr, &text);
        panel.Layout (RECT { 0, 0, 1180, 700 }, scaler);

        worker.WaitForWork();
        worker.RunFinished();
        panel.GetSelector().SelectBlock (kFarBlock);

        Assert::IsTrue  (panel.IsBusy(), L"a block past those loaded with block 0 is loaded by a job");
        Assert::IsFalse (panel.GetHexView()->OnChar (L'C'), L"typing is ignored while the job runs");

        worker.WaitForWork();
        Assert::IsTrue  (model.IsLoaded (kFarBlock));

        text.Reset();
        panel.Paint (painter, text, theme);
        Assert::IsFalse (HasText (text, L"Block 300"), L"drawn only once the job's completion runs");

        worker.RunFinished();
        Assert::IsFalse (panel.IsBusy());

        text.Reset();
        panel.Paint (painter, text, theme);
        Assert::IsTrue  (HasText (text, L"Block 300"));
    }


    TEST_METHOD (Panel_TheWheelScrollsTheHexViewUnderThePointer)
    {
        FakeDiskFileIo        io;
        BlockInspectorModel   model;
        BlockInspectorPanel   panel;
        DxuiDarkTheme         theme;
        DxuiDpiScaler         scaler;
        MockDxuiPainter       painter;
        MockDxuiTextRenderer  text;
        DxuiMouseEvent        ev;
        RECT                  hex = {};



        OpenModel (io, model);

        panel.Init   (&model, nullptr, &theme, nullptr, &text);
        panel.Layout (RECT { 0, 0, 1180, 700 }, scaler);
        panel.GetSelector().SelectBlock (2);
        panel.Paint  (painter, text, theme);

        hex            = panel.GetHexView()->GetBounds();
        ev.kind        = DxuiMouseEventKind::Wheel;
        ev.wheelDelta  = -1.0f;
        ev.positionDip = { (hex.left + hex.right) / 2, (hex.top + hex.bottom) / 2 };

        Assert::IsTrue (panel.OnMouse (ev));
        Assert::IsTrue (panel.GetHexView()->GetTopRow() > 0, L"the hex view scrolled down");
    }


    TEST_METHOD (Panel_ALinkedByteHasATipThatSaysWhereItLeads)
    {
        FakeDiskFileIo             io;
        BlockInspectorModel        model;
        BlockInspectorPanel        panel;
        DxuiDarkTheme              theme;
        DxuiDpiScaler              scaler;
        MockDxuiPainter            painter;
        MockDxuiTextRenderer       text;
        RECT                       hex     = {};
        RECT                       anchor  = {};
        std::wstring               tip;
        vector<DxuiTooltipSwatch>  swatches;
        bool                       isFound = false;



        OpenModel (io, model);

        panel.Init   (&model, nullptr, &theme, nullptr, &text);
        panel.Layout (RECT { 0, 0, 1180, 700 }, scaler);
        panel.GetSelector().SelectBlock (2);
        panel.Paint  (painter, text, theme);

        hex = panel.GetHexView()->GetBounds();

        //  Block 2, the volume directory's key block, starts with links to
        //  the previous and next directory blocks.
        for (int x = hex.left; x < hex.right && !isFound; x += 2)
        {
            isFound = panel.GetHexTooltip ({ x, hex.top + 4 }, tip, anchor, swatches) && tip.find (L"Links to block") != std::wstring::npos;
        }

        Assert::IsTrue (isFound, tip.c_str());
        Assert::IsFalse (swatches.empty());
    }


    TEST_METHOD (Panel_ABlocksBoxIsLabeledWithItsRoleAndFile)
    {
        FakeDiskFileIo        io;
        BlockInspectorModel   model;
        BlockInspectorPanel   panel;
        DxuiDarkTheme         theme;
        DxuiDpiScaler         scaler;
        MockDxuiPainter       painter;
        MockDxuiTextRenderer  text;
        uint32_t              block = 0;



        OpenModel (io, model);

        while (block < model.GetBlockCount() && model.GetOwners (block).find (L"SEED") == std::wstring::npos)
        {
            block++;
        }

        Assert::IsTrue (block < model.GetBlockCount(), L"the volume's file has a block");

        panel.Init   (&model, nullptr, &theme, nullptr, &text);
        panel.Layout (RECT { 0, 0, 1600, 900 }, scaler);
        panel.GetSelector().SelectBlock (block);
        panel.Paint  (painter, text, theme);
        panel.Paint  (painter, text, theme);

        Assert::IsTrue (HasText (text, std::format (L"Block {0} {1} File data {1} SEED", block, s_kpszMiddleDot).c_str()), L"the file's block has no such label");
    }


    TEST_METHOD (Panel_AByteOfAnotherBlockThanTheCurrentOneHasItsFieldInTheTip)
    {
        FakeDiskFileIo             io;
        BlockInspectorModel        model;
        BlockInspectorPanel        panel;
        DxuiDarkTheme              theme;
        DxuiDpiScaler              scaler;
        MockDxuiPainter            painter;
        MockDxuiTextRenderer       text;
        RECT                       hex     = {};
        RECT                       anchor  = {};
        std::wstring               tip;
        vector<DxuiTooltipSwatch>  swatches;
        bool                       isFound = false;



        OpenModel (io, model);

        panel.Init   (&model, nullptr, &theme, nullptr, &text);
        panel.Layout (RECT { 0, 0, 1600, 1600 }, scaler);
        panel.GetSelector().SelectBlock (2);
        panel.Paint  (painter, text, theme);

        hex = panel.GetHexView()->GetBounds();

        //  Block 3, the volume directory's second block, is below block 2 and
        //  starts with a link back to block 2.
        for (int y = hex.top; y < hex.bottom && !isFound; y += 2)
        {
            for (int x = hex.left; x < hex.right && !isFound; x += 2)
            {
                isFound = panel.GetHexTooltip ({ x, y }, tip, anchor, swatches) && tip.starts_with (L"Block 3\n") && tip.find (L"Links to block 2.") != std::wstring::npos;
            }
        }

        Assert::AreEqual ((uint32_t) 2, model.GetBlock());
        Assert::IsTrue   (isFound, L"block 3's link field wasn't in a tip");
    }


    TEST_METHOD (Panel_SelectingARowDrawsItsFirstBlockBesideTheTabs)
    {
        FakeDiskFileIo        io;
        BlockInspectorModel   model;
        BlockInspectorPanel   panel;
        DxuiDarkTheme         theme;
        DxuiDpiScaler         scaler;
        MockDxuiTextRenderer  text;
        int                   seed  = -1;



        OpenModel (io, model);

        panel.Init   (&model, nullptr, &theme, nullptr, &text);
        panel.Layout (RECT { 0, 0, 1180, 700 }, scaler);

        const BlockContentsTree  & tree = panel.GetContents().GetTree();

        for (int item : tree.GetRows())
        {
            seed = tree.GetItem (item).name == L"SEED" ? item : seed;
        }

        Assert::IsTrue (seed >= 0, L"the volume's file is a row");

        //  As a click on the row does.
        panel.GetSelector().SelectItem (seed);

        Assert::AreEqual (tree.GetFirstBlock (seed), model.GetBlock());
        Assert::AreEqual (seed, panel.GetSelector().GetCurrentItem());
        Assert::IsTrue   (panel.GetHexView()->IsVisible() && panel.GetContents().GetList().IsVisible());
    }


    TEST_METHOD (Panel_BackAfterFollowingAFieldDrawsTheEarlierBlock)
    {
        FakeDiskFileIo        io;
        BlockInspectorModel   model;
        BlockInspectorPanel   panel;
        DxuiDarkTheme         theme;
        DxuiDpiScaler         scaler;
        MockDxuiTextRenderer  text;



        OpenModel (io, model);

        panel.Init   (&model, nullptr, &theme, nullptr, &text);
        panel.Layout (RECT { 0, 0, 1180, 700 }, scaler);

        //  As a click on the volume directory's block, then on its link to
        //  the next directory block.
        panel.GetSelector().SelectBlock (2);
        Assert::AreEqual ((uint32_t) 2, model.GetBlock());

        panel.GetSelector().SelectBlock (3);
        Assert::AreEqual ((uint32_t) 3, model.GetBlock());
        Assert::IsTrue   (panel.GetSelector().CanGoBack());

        panel.GetSelector().GoBack();
        Assert::AreEqual ((uint32_t) 2, model.GetBlock(), L"Back draws block 2 again");

        panel.GetSelector().GoForward();
        Assert::AreEqual ((uint32_t) 3, model.GetBlock(), L"Forward draws block 3 again");
    }


    TEST_METHOD (Panel_ScrollingTheHexViewMakesTheBlockInViewCurrent)
    {
        FakeDiskFileIo        io;
        BlockInspectorModel   model;
        BlockInspectorPanel   panel;
        DxuiDarkTheme         theme;
        DxuiDpiScaler         scaler;
        MockDxuiTextRenderer  text;
        uint64_t              perRow = 0;



        OpenModel (io, model);

        panel.Init   (&model, nullptr, &theme, nullptr, &text);
        panel.Layout (RECT { 0, 0, 1180, 700 }, scaler);

        panel.GetSelector().SelectBlock (2);
        Assert::AreEqual ((uint32_t) 2, panel.GetHexPane().GetViewBlock(), L"a selected block is scrolled to");

        perRow = (uint64_t) panel.GetHexView()->GetBytesPerRow();
        panel.GetHexView()->SetTopRow (panel.GetHexPane().ToViewOffset (7, 0) / perRow);

        Assert::AreEqual ((uint32_t) 7, panel.GetHexPane().GetViewBlock());
        Assert::AreEqual ((uint32_t) 7, model.GetBlock(), L"the block scrolled to is current");
    }


    TEST_METHOD (Panel_SelectingABlockOfAStructureFliesTheMapToTheStructure)
    {
        FakeDiskFileIo        io;
        BlockInspectorModel   model;
        BlockInspectorPanel   panel;
        DxuiDarkTheme         theme;
        DxuiDpiScaler         scaler;
        MockDxuiTextRenderer  text;



        OpenModel (io, model);

        panel.Init   (&model, nullptr, &theme, nullptr, &text);
        panel.Layout (RECT { 0, 0, 1180, 700 }, scaler);

        //  Block 2 is the volume directory's key block, so its row, blocks 2
        //  to 5, is selected and highlighted.
        panel.GetSelector().GoToBlock (2);
        Assert::IsTrue (panel.GetMap().HasSeveralHighlighted());
        Assert::IsTrue (panel.GetMap().IsFlying(), L"the map flies to blocks 2 to 5");

        for (double ms = InspectorMarquee::GetClockMs(); panel.GetMap().StepFlight (ms); ms += InspectorViewModel::kFlightLegMs)
        {
        }

        Assert::IsTrue (panel.GetMap().GetZoom() > 1.0, L"the flight ends zoomed in");
    }


    TEST_METHOD (Panel_ADoubleClickOnAByteEditsItWithoutMovingTheHexView)
    {
        FakeDiskFileIo        io;
        BlockInspectorModel   model;
        BlockInspectorPanel   panel;
        DxuiDarkTheme         theme;
        DxuiDpiScaler         scaler;
        MockDxuiPainter       painter;
        MockDxuiTextRenderer  text;
        DxuiMouseEvent        ev;
        RECT                  before = {};
        RECT                  after  = {};
        RECT                  byte   = {};
        BlockEditState        state;
        int                   click  = 0;



        OpenModel (io, model);

        panel.Init   (&model, nullptr, &theme, nullptr, &text);
        panel.Layout (RECT { 0, 0, 1180, 700 }, scaler);
        panel.GetSelector().SelectBlock (2);
        panel.Paint  (painter, text, theme);

        before         = panel.GetHexView()->GetBounds();
        byte           = panel.GetHexView()->GetByteRect (panel.GetHexPane().ToViewOffset (2, 5), DxuiHexView::Column::Hex);
        ev.button      = DxuiMouseButton::Left;
        ev.positionDip = { (byte.left + byte.right) / 2, (byte.top + byte.bottom) / 2 };

        for (click = 0; click < 2; click++)
        {
            ev.kind = DxuiMouseEventKind::Down;
            panel.OnMouse (ev);
            ev.kind = DxuiMouseEventKind::Up;
            panel.OnMouse (ev);
        }

        Assert::IsTrue   (panel.IsEditing(), L"a double-click starts editing");
        Assert::AreEqual (panel.GetHexPane().ToViewOffset (2, 5), panel.GetHexView()->GetCaret());

        state.canEdit   = true;
        state.isEditing = true;
        panel.SetEditState (state);

        after = panel.GetHexView()->GetBounds();
        Assert::AreEqual (before.top, after.top, L"the hex view stays where it was");
        Assert::AreEqual (std::wstring (L"Done"), panel.GetHeader().GetEdit().GetAccessibleName());
        Assert::IsTrue   (panel.GetHeader().GetUndo().IsVisible());
    }


    TEST_METHOD (Panel_ExportSetBeforeCreate_ShowsExport)
    {
        FakeDiskFileIo        io;
        BlockInspectorModel   model;
        BlockInspectorPanel   panel;
        DxuiTheme             theme;
        MockDxuiTextRenderer  text;



        OpenModel (io, model);

        panel.GetHeader().SetOnExport ([] () {});
        panel.GetHeader().SetOnImport ([] () {});
        panel.Init (&model, nullptr, &theme, nullptr, &text);

        Assert::IsTrue (panel.GetHeader().GetExport().IsVisible(), L"the window sets Export before the panel is created");
        Assert::IsTrue (panel.GetHeader().GetImport().IsVisible());
    }


    TEST_METHOD (Panel_TheHexViewShowsAsManyColumnsAsFit)
    {
        FakeDiskFileIo        io;
        BlockInspectorModel   model;
        BlockInspectorPanel   panel;
        DxuiDarkTheme         theme;
        DxuiDpiScaler         scaler;
        MockDxuiPainter       painter;
        MockDxuiTextRenderer  text;
        BlockEditState        state;
        RECT                  before = {};
        RECT                  after  = {};
        int                   perRow = 0;
        int                   room   = 0;
        std::wstring          label;



        OpenModel (io, model);

        panel.Init   (&model, nullptr, &theme, nullptr, &text);
        panel.Layout (RECT { 0, 0, 1600, 700 }, scaler);
        panel.GetSelector().SelectBlock (2);
        panel.Paint  (painter, text, theme);
        panel.Paint  (painter, text, theme);

        before = panel.GetHexView()->GetBounds();
        perRow = panel.GetHexView()->GetBytesPerRow();
        room   = (int) (before.right - before.left) - scaler.ToPx ((int) BlockHexPane::kHexScrollDip);

        Assert::AreEqual (0, panel.GetHexView()->GetColumns(), L"the columns are Auto");
        Assert::IsTrue   (panel.GetHexView()->GetContentWidthPx() > 0);
        Assert::IsFalse  (panel.GetHexView()->IsHorzScrollbarVisible(), L"the columns fit");
        Assert::IsTrue   (panel.GetHexView()->GetContentWidthPxFor (perRow + 1) > room, L"one more column doesn't fit");

        //  Each block starts a row, whatever the bytes across, so its rows
        //  start at 000.
        Assert::AreEqual ((uint64_t) 0, panel.GetHexPane().ToViewOffset (3, 0) % (uint64_t) perRow);
        Assert::IsTrue   (panel.GetHexView()->GetSource()->TryGetRowLabel (panel.GetHexPane().ToViewOffset (3, 0), label));
        Assert::AreEqual (std::wstring (L"000"), label);

        state.canEdit   = true;
        state.isEditing = true;
        panel.SetEditState (state);
        panel.Paint (painter, text, theme);

        after = panel.GetHexView()->GetBounds();
        Assert::AreEqual (before.left,  after.left,  L"edit mode doesn't move the hex view");
        Assert::AreEqual (before.right, after.right, L"edit mode doesn't resize the hex view");
    }


    TEST_METHOD (HexPane_BytesAreDrawnAsTheMemoryWindowDrawsThem)
    {
        DxuiHexViewTypes::EditColors     colors      = { 0xFF0078D4, 0xFF1E1E1E, 0xFFD4D4D4 };
        DxuiHexViewTypes::EditByteState  idleState   = {};
        DxuiHexViewTypes::EditByteState  plainState  = { true, false, false, true, false, false };
        DxuiHexViewTypes::EditByteState  editedState = { true, false, false, true, false, true };
        DxuiHexViewTypes::EditByteState  caretState  = { true, true,  false, true, false, false };
        DxuiHexViewTypes::EditByteState  bothState   = { true, true,  false, true, false, true };
        DxuiHexViewTypes::EditByteState  typedState  = { true, true,  true,  true, false, true };
        DxuiHexViewTypes::EditByteState  typedText   = { true, true,  true,  false, false, true };
        DxuiHexViewTypes::EditByteState  selState    = { true, false, false, true, true,  true };
        DxuiHexViewTypes::ByteStyle      idle;
        DxuiHexViewTypes::ByteStyle      plain;
        DxuiHexViewTypes::ByteStyle      edited;
        DxuiHexViewTypes::ByteStyle      caret;
        DxuiHexViewTypes::ByteStyle      both;
        DxuiHexViewTypes::ByteStyle      typed;
        DxuiHexViewTypes::ByteStyle      typedChar;
        DxuiHexViewTypes::ByteStyle      selected;



        Assert::IsFalse (DxuiHexHostEdit::PickEditStyle (colors, idleState,   idle),     L"a byte not edited, outside editing, is the hex view's");
        Assert::IsFalse (DxuiHexHostEdit::PickEditStyle (colors, selState,    selected), L"a selected byte is the hex view's selection, edited or not");

        Assert::IsTrue  (DxuiHexHostEdit::PickEditStyle (colors, plainState,  plain));
        Assert::IsTrue  (DxuiHexHostEdit::PickEditStyle (colors, editedState, edited));
        Assert::IsTrue  (DxuiHexHostEdit::PickEditStyle (colors, caretState,  caret));
        Assert::IsTrue  (DxuiHexHostEdit::PickEditStyle (colors, bothState,   both));
        Assert::IsTrue  (DxuiHexHostEdit::PickEditStyle (colors, typedState,  typed));
        Assert::IsTrue  (DxuiHexHostEdit::PickEditStyle (colors, typedText,   typedChar));

        Assert::IsTrue   (plain.fill != 0 && plain.fill != colors.background, L"editable bytes have a tint");
        Assert::IsTrue   (!edited.isBold && !plain.isBold && !caret.isBold && !both.isBold, L"edited bytes are regular weight");
        Assert::AreEqual (DxuiHexHostEdit::GetReadableInk (DxuiHexHostEdit::GetChangedInk (colors.background), edited.fill), edited.ink, L"an edited byte is in the changed-byte red");
        Assert::IsTrue   (DxuiColor::ComputeContrastRatio (edited.ink, edited.fill) >= DxuiHexHostEdit::kMinContrast);

        Assert::AreEqual (colors.accent, caret.fill, L"the caret byte has the accent behind it");
        Assert::AreEqual (DxuiColor::GetContrastingInk (colors.accent), caret.ink);
        Assert::AreEqual (caret.fill, both.fill, L"an edited caret byte looks like any caret byte");
        Assert::AreEqual (caret.ink,  both.ink);

        Assert::AreEqual (0u,         typed.outline, L"a byte being typed has no box");
        Assert::AreEqual (caret.fill, typed.fill,    L"a byte being typed is a caret byte");
        Assert::AreEqual (caret.ink,  typed.ink);
        Assert::AreEqual (0u,         typedChar.outline);
        Assert::AreEqual (caret.fill, typedChar.fill);
    }


    TEST_METHOD (Panel_ADoubleClickOnTheMapOpensTheBlock)
    {
        FakeDiskFileIo        io;
        BlockInspectorModel   model;
        BlockInspectorPanel   panel;
        DxuiDarkTheme         theme;
        DxuiDpiScaler         scaler;
        MockDxuiTextRenderer  text;
        DxuiMouseEvent        ev;
        RECT                  map    = {};
        int                   click  = 0;



        OpenModel (io, model);

        panel.Init   (&model, nullptr, &theme, nullptr, &text);
        panel.Layout (RECT { 0, 0, 1180, 700 }, scaler);

        map            = panel.GetMap().GetBounds();
        ev.button      = DxuiMouseButton::Left;
        ev.positionDip = { (map.left + map.right) / 2, (map.top + map.bottom) / 2 };

        for (click = 0; click < 2; click++)
        {
            ev.kind = DxuiMouseEventKind::Down;
            panel.OnMouse (ev);
            ev.kind = DxuiMouseEventKind::Up;
            panel.OnMouse (ev);
        }

        Assert::IsTrue (model.GetBlock() > 100, L"the block at the middle of the map is drawn");
        Assert::IsTrue (panel.GetSelector().GetCurrentItem() >= 0, L"and the row it is part of is selected");
    }


    //  DxuiPanel passes every press to every child, so the panel sends a
    //  press to the control under it and to no other.
    TEST_METHOD (Panel_APressReachesTheSearchBoxAndNotTheMap)
    {
        FakeDiskFileIo        io;
        BlockInspectorModel   model;
        BlockInspectorPanel   panel;
        DxuiDarkTheme         theme;
        DxuiDpiScaler         scaler;
        MockDxuiTextRenderer  text;
        DxuiMouseEvent        ev;
        RECT                  search  = {};
        IDxuiControl        * pressed = nullptr;
        uint32_t              block   = 0;



        OpenModel (io, model);

        panel.Init   (&model, nullptr, &theme, nullptr, &text);
        panel.Layout (RECT { 0, 0, 1180, 700 }, scaler);
        panel.SetOnChildPressed ([&pressed] (IDxuiControl * child) { pressed = child; });

        block          = model.GetBlock();
        search         = panel.GetContents().GetSearch().GetBounds();
        ev.kind        = DxuiMouseEventKind::Down;
        ev.button      = DxuiMouseButton::Left;
        ev.positionDip = { (search.left + search.right) / 2, (search.top + search.bottom) / 2 };
        panel.OnMouse (ev);
        ev.kind        = DxuiMouseEventKind::Up;
        panel.OnMouse (ev);

        Assert::IsTrue   (pressed == &panel.GetContents().GetSearch(), L"the search box has the keyboard");
        Assert::AreEqual (block, model.GetBlock(), L"the press went to no other control");
    }


    TEST_METHOD (Panel_AClickOnAPathLinkSelectsItsRow)
    {
        FakeDiskFileIo        io;
        BlockInspectorModel   model;
        BlockInspectorPanel   panel;
        DxuiDarkTheme         theme;
        DxuiDpiScaler         scaler;
        MockDxuiTextRenderer  text;
        DxuiMouseEvent        ev;
        RECT                  link   = {};
        int                   item   = -1;
        vector<int>           path;



        OpenModel (io, model);

        panel.Init   (&model, nullptr, &theme, nullptr, &text);
        panel.Layout (RECT { 0, 0, 1180, 700 }, scaler);
        panel.GetSelector().SelectBlock (2);

        item = panel.GetSelector().GetCurrentItem();
        path = panel.GetContents().GetTree().GetPath (item);

        Assert::AreEqual ((size_t) 2, path.size(), L"the volume, then its directory");
        Assert::AreEqual ((size_t) 2, panel.GetHeader().GetPath().size());
        Assert::IsTrue   (panel.GetHeader().GetPathLink (0).IsVisible());

        link           = panel.GetHeader().GetPathLink (0).GetBounds();
        ev.button      = DxuiMouseButton::Left;
        ev.positionDip = { (link.left + link.right) / 2, (link.top + link.bottom) / 2 };
        ev.kind        = DxuiMouseEventKind::Down;
        panel.OnMouse (ev);
        ev.kind        = DxuiMouseEventKind::Up;
        panel.OnMouse (ev);

        Assert::AreEqual (path[0], panel.GetSelector().GetCurrentItem(), L"the volume's row is selected");
        Assert::AreEqual (path[0], panel.GetContents().GetSelectedItem());
    }


    TEST_METHOD (Panel_ADragOnTheZoomedMapPansIt)
    {
        FakeDiskFileIo        io;
        BlockInspectorModel   model;
        BlockInspectorPanel   panel;
        DxuiDarkTheme         theme;
        DxuiDpiScaler         scaler;
        MockDxuiTextRenderer  text;
        DxuiMouseEvent        ev;
        RECT                  map    = {};
        POINT                 center = {};
        std::wstring          before;
        std::wstring          after;
        RECT                  anchor = {};



        OpenModel (io, model);

        panel.Init   (&model, nullptr, &theme, nullptr, &text);
        panel.Layout (RECT { 0, 0, 1180, 700 }, scaler);

        map    = panel.GetMap().GetBounds();
        center = { (map.left + map.right) / 2, (map.top + map.bottom) / 2 };
        panel.GetMap().StepZoomAt (8, center);
        Assert::IsTrue (panel.GetMap().GetTooltip (center, before, anchor));

        ev.button      = DxuiMouseButton::Left;
        ev.kind        = DxuiMouseEventKind::Down;
        ev.positionDip = center;
        panel.OnMouse (ev);

        ev.kind        = DxuiMouseEventKind::Move;
        ev.positionDip = { center.x - 150, center.y - 150 };
        panel.OnMouse (ev);

        ev.kind = DxuiMouseEventKind::Up;
        panel.OnMouse (ev);

        Assert::IsTrue     (panel.GetMap().GetTooltip (center, after, anchor));
        Assert::AreNotEqual (before, after, L"a drag moves other blocks under the point");
    }


    TEST_METHOD (Panel_PointingAtTheGridReportsTheCellAndTheWheelZoomsIt)
    {
        FakeDiskFileIo        io;
        BlockInspectorModel   model;
        BlockInspectorPanel   panel;
        DxuiDarkTheme         theme;
        DxuiDpiScaler         scaler;
        MockDxuiTextRenderer  text;
        DxuiMouseEvent        ev;
        std::wstring          hint;
        RECT                  map   = {};



        OpenModel (io, model);

        panel.Init      (&model, nullptr, &theme, nullptr, &text);
        panel.SetOnHint ([&] (const std::wstring & value) { hint = value; });
        panel.Layout    (RECT { 0, 0, 1180, 700 }, scaler);

        map            = panel.GetMap().GetBounds();
        ev.kind        = DxuiMouseEventKind::Move;
        ev.positionDip = { (map.left + map.right) / 2, (map.top + map.bottom) / 2 };
        panel.OnMouse (ev);

        Assert::IsTrue (hint.find (L"Block") == 0, hint.c_str());

        ev.kind       = DxuiMouseEventKind::Wheel;
        ev.wheelDelta = WHEEL_DELTA;
        Assert::IsTrue (panel.OnMouse (ev));
        Assert::IsFalse (panel.GetMap().IsAtFit(), L"the wheel over the grid zooms it");
    }



    TEST_METHOD (Panel_ParsesDecimalAndHexBlockNumbers)
    {
        uint32_t  block = 0;



        Assert::IsTrue  (BlockInspectorPanel::TryParseBlock (L" 123 ", block));
        Assert::AreEqual (123u, block);
        Assert::IsTrue  (BlockInspectorPanel::TryParseBlock (NumberFormat::FormatInteger (21820), block));
        Assert::AreEqual (21820u, block);
        Assert::IsTrue  (BlockInspectorPanel::TryParseBlock (L"$1F", block));
        Assert::AreEqual (31u, block);
        Assert::IsFalse (BlockInspectorPanel::TryParseBlock (L"12x", block));
        Assert::IsFalse (BlockInspectorPanel::TryParseBlock (L"", block));
        Assert::IsFalse (BlockInspectorPanel::TryParseBlock (L"-4", block));
    }



    TEST_METHOD (Panel_WithGermanSettings_WritesAndParsesBlockNumbersWithDots)
    {
        NumberSettings  english;
        NumberSettings  german;
        uint32_t        block    = 0;
        std::wstring    written;
        bool            isParsed = false;



        german.thousands = L".";
        german.decimal   = L",";

        NumberFormat::SetSettings (&german);
        written  = NumberFormat::FormatInteger (47790);
        isParsed = BlockInspectorPanel::TryParseBlock (L"47.790", block);
        NumberFormat::SetSettings (&english);

        Assert::AreEqual (std::wstring (L"47.790"), written);
        Assert::IsTrue   (isParsed, L"a Go to of 47.790 is a block number");
        Assert::AreEqual (47790u, block);
    }
};
