#include "Pch.h"
#include "../EhmTestHelper.h"
#include "../Dxui/MockDxuiTextRenderer.h"
#include "FakeDiskFileIo.h"
#include "Devices/Disk/FilePath.h"
#include "Devices/Disk/Inspector/Blocks/BlockInspectorModel.h"
#include "Machines/Apple2/Common/Dos33Geometry.h"
#include "Machines/Apple2/Common/Dos33Skeleton.h"
#include "Machines/Apple2/Common/ProDosSkeleton.h"
#include "Machines/Apple2/Common/ProDosVolume.h"
#include "Ui/DiskInspector/Blocks/BlockContentsTree.h"
#include "Ui/DiskInspector/Blocks/BlockInspectorPanel.h"
#include "Ui/DiskInspector/Blocks/BlockMapGrid.h"
#include "Ui/DiskInspector/Blocks/BlockImageTabs.h"
#include "Ui/DiskInspector/Blocks/BlockMapView.h"
#include "Ui/DiskInspector/Components/InspectorCommands.h"
#include "../Dxui/MockDxuiPainter.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  BlockContentsTests
//
//  Block mode's Contents tree without a window: its items, their cells and
//  parts, the item a block is part of, and a search; then the panel's one
//  selection over it: a row, a block, Back and Forward, the search box, and
//  the map column's width.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (BlockContentsTests)
{
public:

    static constexpr size_t   kBlockBytes = 512;
    static constexpr size_t   k800KBlocks = 1600;
    static constexpr int64_t  kTime       = 1'700'000'000;

    //  BLOCKS with SEED, 300 bytes, and GAMES/HELLO, 1,200 bytes.
    static void OpenModel (FakeDiskFileIo & io, BlockInspectorModel & model, size_t blocks = k800KBlocks)
    {
        vector<Byte>                     buffer (blocks * kBlockBytes, 0);
        vector<Byte>                     next;
        FilePayload                      payload;
        std::unique_ptr<BlockImageFile>  file;
        std::wstring                     error;



        AssertSucceeded (ProDosSkeleton::Write (buffer, "BLOCKS"));

        payload.bytes.assign (300, 0x5A);
        payload.type           = ProDosVolume::kTypeBinary;
        payload.loadAddress    = 0x2000;
        payload.hasLoadAddress = true;
        AssertSucceeded (ProDosVolume (buffer).Write (FilePath::Parse ("SEED"), payload, next));
        buffer = next;

        AssertSucceeded (ProDosVolume (buffer).CreateDirectory (FilePath::Parse ("GAMES"), next));
        buffer = next;

        payload.bytes.assign (1200, 0x41);
        AssertSucceeded (ProDosVolume (buffer).Write (FilePath::Parse ("GAMES/HELLO"), payload, next));

        io.files["vol.po"]  = next;
        io.stamps["vol.po"] = { next.size(), kTime };

        AssertSucceeded (BlockImageFile::Open (io, "vol.po", file, error));
        AssertSucceeded (model.Open (std::move (file)));
    }


    static int FindEntry (const BlockMap & map, const std::wstring & path)
    {
        auto  found = std::find (map.files.begin(), map.files.end(), path);



        return found == map.files.end() ? -1 : (int) (found - map.files.begin());
    }


    //  The built item whose name is `name`, or -1.
    static int FindItem (const BlockContentsTree & tree, const std::wstring & name)
    {
        for (size_t i = 0; i < tree.GetItemCount(); i++)
        {
            if (tree.GetItem ((int) i).name == name)
            {
                return (int) i;
            }
        }

        return -1;
    }


    //  The rows on screen as text: each row's name, indented by its depth,
    //  a line each.
    static std::wstring DescribeRows (const BlockContentsTree & tree)
    {
        std::wstring  text;



        for (int item : tree.GetRows())
        {
            text += std::wstring ((size_t) tree.GetItem (item).depth * 2, L' ') + tree.GetItem (item).name + L"\n";
        }

        return text;
    }


    //  Each card, partition and volume opened, so the rows have every one.
    static void ExpandVolumes (BlockContentsTree & tree)
    {
        for (size_t i = 0; i < tree.GetItemCount(); i++)
        {
            BlockContentsItem::Kind  kind = tree.GetItem ((int) i).kind;

            if (kind == BlockContentsItem::Kind::Card || kind == BlockContentsItem::Kind::Partition)
            {
                tree.SetExpanded ((int) i, true);
            }
        }
    }


    TEST_METHOD (Tree_HasTheVolumeItsSystemAreasThenItsDirectoriesAndFiles)
    {
        FakeDiskFileIo       io;
        BlockInspectorModel  model;
        BlockContentsTree    tree (&model);
        std::wstring         rows;



        OpenModel (io, model);
        tree.Build (L"vol.po");
        rows = DescribeRows (tree);

        Assert::AreEqual (std::wstring (L"BLOCKS\n  Boot blocks\n  Volume directory\n  Volume bitmap\n  GAMES\n  SEED\n"), rows, rows.c_str());
        Assert::IsTrue   (tree.GetItem (tree.GetRows()[4]).kind == BlockContentsItem::Kind::Directory);
    }


    //  Two DOS Master volumes at the end of an 800K ProDOS volume are in the
    //  tree under the rows of its blocks they are in, not beside it.
    TEST_METHOD (Tree_HasEachVolumeInsideTheVolumeItIsIn)
    {
        FakeDiskFileIo                   io;
        BlockInspectorModel              model;
        BlockContentsTree                tree (&model);
        vector<Byte>                     bytes    = vector<Byte> (k800KBlocks * kBlockBytes, 0);
        Dos33Geometry                    geometry = Dos33Geometry::Make (35, 16);
        vector<Byte>                     dos      (geometry.GetImageByteSize(), 0);
        std::unique_ptr<BlockImageFile>  file;
        std::wstring                     error;
        std::wstring                     rows;
        int                              outer    = -1;
        int                              run      = -1;



        AssertSucceeded (ProDosSkeleton::Write (bytes, "OUTER"));
        AssertSucceeded (Dos33Skeleton::Write (dos, 254, geometry));

        for (uint32_t block = 1040; block < k800KBlocks; block++)
        {
            bytes[ProDosSkeleton::GetBitmapByteOffset (bytes, block)] &= (Byte) ~(0x80 >> (block & 7));
        }

        std::copy (dos.begin(), dos.end(), bytes.begin() + (ptrdiff_t) (1040 * kBlockBytes));
        std::copy (dos.begin(), dos.end(), bytes.begin() + (ptrdiff_t) (1320 * kBlockBytes));

        io.files["dm.po"]  = bytes;
        io.stamps["dm.po"] = { bytes.size(), kTime };

        AssertSucceeded (BlockImageFile::Open (io, "dm.po", file, error));
        AssertSucceeded (model.Open (std::move (file)));

        tree.Build (L"dm.po");
        outer = FindItem (tree, L"OUTER");
        Assert::IsTrue (outer >= 0);

        tree.SetExpanded (outer, true);

        for (size_t item = 0; item < tree.GetItemCount(); item++)
        {
            if (tree.GetItem ((int) item).kind == BlockContentsItem::Kind::Volume && (int) item != outer)
            {
                run   = tree.GetItem ((int) item).parent;
                rows += tree.GetItem ((int) item).name + L"\n";

                Assert::IsTrue (run >= 0 && tree.GetItem (run).parent == outer, L"the row of the blocks it is in is under the volume");
            }
        }

        Assert::AreEqual (std::wstring (L"DOS 3.3 volume 254\nDOS 3.3 volume 254\n"), rows, rows.c_str());
    }


    //  A partition of an Apple Partition Map is a row with the map's name,
    //  and the volume in it is its child. A partition or a volume selected
    //  highlights its blocks on the map.
    TEST_METHOD (Tree_HasEachPartitionWithItsVolumeInside)
    {
        static constexpr uint32_t  kFirst = 8;
        static constexpr uint32_t  kCount = 400;

        FakeDiskFileIo                   io;
        BlockInspectorModel              model;
        vector<Byte>                     bytes   = vector<Byte> ((size_t) (kFirst + 2 * kCount) * kBlockBytes, 0);
        vector<Byte>                     volume  = vector<Byte> (kCount * kBlockBytes, 0);
        std::unique_ptr<BlockImageFile>  file;
        std::wstring                     error;
        std::wstring                     rows;
        BlockInspectorPanel              panel;
        DxuiDarkTheme                    theme;
        DxuiDpiScaler                    scaler;
        MockDxuiTextRenderer             text;



        auto  writeEntry = [&bytes] (uint32_t block, uint32_t first, const char * name, const char * type)
        {
            size_t  at = (size_t) block * kBlockBytes;

            bytes[at]      = 'P';
            bytes[at + 1]  = 'M';
            bytes[at + 7]  = 3;
            bytes[at + 10] = (Byte) (first >> 8);
            bytes[at + 11] = (Byte) first;
            bytes[at + 14] = (Byte) (kCount >> 8);
            bytes[at + 15] = (Byte) kCount;
            std::copy (name, name + strlen (name), bytes.begin() + (ptrdiff_t) (at + 16));
            std::copy (type, type + strlen (type), bytes.begin() + (ptrdiff_t) (at + 48));
        };

        bytes[0] = 'E';
        bytes[1] = 'R';
        bytes[2] = 0x02;

        writeEntry (1, 1, "Apple", "Apple_partition_map");
        writeEntry (2, kFirst, "PART_A", "Apple_PRODOS");
        writeEntry (3, kFirst + kCount, "PART_B", "Apple_PRODOS");

        AssertSucceeded (ProDosSkeleton::Write (volume, "VOL.A"));
        std::copy (volume.begin(), volume.end(), bytes.begin() + (ptrdiff_t) (kFirst * kBlockBytes));
        AssertSucceeded (ProDosSkeleton::Write (volume, "VOL.B"));
        std::copy (volume.begin(), volume.end(), bytes.begin() + (ptrdiff_t) ((kFirst + kCount) * kBlockBytes));

        io.files["apm.hdv"]  = bytes;
        io.stamps["apm.hdv"] = { bytes.size(), kTime };

        AssertSucceeded (BlockImageFile::Open (io, "apm.hdv", file, error));
        AssertSucceeded (model.Open (std::move (file)));

        panel.Init   (&model, nullptr, &theme, nullptr, &text);
        panel.Layout (RECT { 0, 0, 1400, 800 }, scaler);

        BlockContentsTree  & tree = panel.GetContents().GetTree();

        ExpandVolumes (tree);
        rows = DescribeRows (tree);

        Assert::AreEqual (std::wstring (L"apm.hdv\n  PART_A (Apple_PRODOS)\n    VOL.A\n  PART_B (Apple_PRODOS)\n    VOL.B\n"), rows, rows.c_str());

        panel.GetSelector().SelectItem (FindItem (tree, L"PART_A (Apple_PRODOS)"));
        Assert::IsTrue  (model.IsHighlighted (kFirst), L"the partition's first block");
        Assert::IsTrue  (model.IsHighlighted (kFirst + kCount - 1), L"and its last");
        Assert::IsFalse (model.IsHighlighted (kFirst + kCount), L"not the next partition's");
        Assert::AreEqual (kFirst, model.GetBlock(), L"the partition's first block is current");

        panel.GetSelector().SelectItem (FindItem (tree, L"VOL.A"));
        Assert::IsTrue  (model.IsHighlighted (kFirst + 2), L"the volume's blocks");
        Assert::IsFalse (model.IsHighlighted (1), L"not the partition map's");
        Assert::IsTrue  (panel.GetSelector().IsAtLevel (BlockLevel::Volume));
        Assert::AreEqual (kFirst, panel.GetMap().GetRangeFirst(), L"the map draws the one partition");
        Assert::AreEqual (kCount, panel.GetMap().GetRangeCount());

        //  A click on the second partition's segment changes the map to it.
        RECT  segment = panel.GetImageTabs().GetSegments().at (1);

        Click (panel, { (segment.left + segment.right) / 2, (segment.top + segment.bottom) / 2 });
        Assert::AreEqual (kFirst + kCount, panel.GetMap().GetRangeFirst());
        Assert::AreEqual (std::wstring (L"VOL.B"), tree.GetItem (panel.GetSelector().GetCurrentItem()).name, L"and selects its volume in Contents");
    }


    static void Click (BlockInspectorPanel & panel, POINT point)
    {
        DxuiMouseEvent  ev;



        ev.button      = DxuiMouseButton::Left;
        ev.positionDip = point;
        ev.kind        = DxuiMouseEventKind::Down;
        panel.OnMouse (ev);
        ev.kind        = DxuiMouseEventKind::Up;
        panel.OnMouse (ev);
    }


    TEST_METHOD (Tree_A2ImgHasItsHeaderAsTheFirstSystemArea)
    {
        static constexpr size_t  kHeader = 64;

        FakeDiskFileIo                   io;
        BlockInspectorModel              model;
        BlockContentsTree                tree (&model);
        vector<Byte>                     volume (k800KBlocks * kBlockBytes, 0);
        vector<Byte>                     bytes  (kHeader, 0);
        std::unique_ptr<BlockImageFile>  file;
        std::wstring                     error;
        int                              header = -1;



        AssertSucceeded (ProDosSkeleton::Write (volume, "TWOIMG"));

        memcpy (bytes.data(), "2IMG", 4);
        bytes[0x08] = (Byte) kHeader;
        bytes[0x0C] = 1;
        bytes[0x18] = (Byte) kHeader;
        bytes[0x1C] = (Byte) (volume.size() & 0xFF);
        bytes[0x1D] = (Byte) ((volume.size() >> 8) & 0xFF);
        bytes[0x1E] = (Byte) ((volume.size() >> 16) & 0xFF);
        bytes.insert (bytes.end(), volume.begin(), volume.end());

        io.files["vol.2mg"]  = bytes;
        io.stamps["vol.2mg"] = { bytes.size(), kTime };

        AssertSucceeded (BlockImageFile::Open (io, "vol.2mg", file, error));
        AssertSucceeded (model.Open (std::move (file)));

        tree.Build (L"vol.2mg");
        header = tree.GetRows().at (1);

        Assert::IsTrue   (tree.GetItem (header).kind == BlockContentsItem::Kind::Header);
        Assert::AreEqual (std::wstring (L"2IMG header"), tree.GetItem (header).name);
        Assert::AreEqual (std::wstring (L"64 bytes"), tree.BuildCells (header)[BlockContentsTree::kType]);
    }


    TEST_METHOD (Panel_AClickOnARowsArrowOpensItAndLeftAndRightOpenAndClose)
    {
        FakeDiskFileIo        io;
        BlockInspectorModel   model;
        BlockInspectorPanel   panel;
        DxuiDarkTheme         theme;
        DxuiDpiScaler         scaler;
        MockDxuiPainter       painter;
        MockDxuiTextRenderer  text;
        RECT                  cell   = {};
        RECT                  list   = {};
        int                   games  = -1;
        int                   row    = -1;
        float                 indent = 0.0f;
        float                 h      = 0.0f;
        DxuiKeyEvent          key;



        OpenModel (io, model);

        panel.Init   (&model, nullptr, &theme, nullptr, &text);
        panel.Layout (RECT { 0, 0, 1400, 800 }, scaler);
        panel.Paint  (painter, text, theme);

        BlockContentsView  & contents = panel.GetContents();
        BlockContentsTree  & tree     = contents.GetTree();

        games = FindItem (tree, L"GAMES");
        row   = tree.FindRow (games);
        list  = contents.GetList().GetBounds();

        Assert::IsTrue (contents.GetList().GetCellTextRectPx (row, BlockContentsTree::kName, cell));

        text.MeasureString (std::wstring ((size_t) tree.GetItem (games).depth * 4, L' ').c_str(), contents.GetList().GetFontDip(), DxuiTheme::GetUiFace(), indent, h);

        Click (panel, { list.left + cell.left + (LONG) indent + 2, list.top + (cell.top + cell.bottom) / 2 });
        Assert::IsTrue (tree.GetItem (games).isExpanded, L"a click on the arrow opens the row");

        contents.SelectItem (games);
        key.kind = DxuiKeyEventKind::Down;
        key.vk   = VK_LEFT;
        Assert::IsTrue  (contents.OnArrowKey (key));
        Assert::IsFalse (tree.GetItem (games).isExpanded, L"Left closes it");

        key.vk = VK_RIGHT;
        Assert::IsTrue (contents.OnArrowKey (key));
        Assert::IsTrue (tree.GetItem (games).isExpanded, L"Right opens it");
    }


    TEST_METHOD (Panel_APressOnAToolbarButtonRunsItsCommandAndNothingElse)
    {
        static constexpr int  kGoToId    = 4101;
        static constexpr int  kCompareId = 4102;

        FakeDiskFileIo        io;
        BlockInspectorModel   model;
        BlockInspectorPanel   panel;
        DxuiDarkTheme         theme;
        DxuiDpiScaler         scaler;
        MockDxuiPainter       painter;
        MockDxuiTextRenderer  text;
        InspectorCommands     commands;
        int                   goTo    = 0;
        int                   compare = 0;
        RECT                  button  = {};
        uint32_t              block   = 0;



        commands.goTo            = std::make_shared<DxuiCommand>();
        commands.goTo->id        = kGoToId;
        commands.goTo->label     = L"Go to";
        commands.goTo->isEnabled = [] () { return true; };
        commands.goTo->dispatch  = [&goTo] () { goTo++; };
        commands.compareWith            = std::make_shared<DxuiCommand>();
        commands.compareWith->id        = kCompareId;
        commands.compareWith->label     = L"Compare with...";
        commands.compareWith->isEnabled = [] () { return true; };
        commands.compareWith->dispatch  = [&compare] () { compare++; };

        OpenModel (io, model);

        panel.Init   (&model, nullptr, &theme, nullptr, &text, &commands);
        panel.Layout (RECT { 0, 0, 1400, 800 }, scaler);
        panel.Paint  (painter, text, theme);

        block = model.GetBlock();

        Assert::IsNotNull (panel.GetToolbar());
        Assert::IsTrue    (panel.GetToolbar()->TryGetEntryRect (kCompareId, button));

        Click (panel, { (button.left + button.right) / 2, (button.top + button.bottom) / 2 });

        Assert::AreEqual (1, compare, L"the button's command runs");
        Assert::AreEqual (0, goTo, L"no other command runs");

        Assert::IsTrue  (panel.GetToolbar()->TryGetEntryRect (kGoToId, button));
        Click (panel, { (button.left + button.right) / 2, (button.top + button.bottom) / 2 });

        Assert::IsTrue  (panel.GetToolbarRow().IsGoToFocused(), L"a click in the Go to box focuses it");
        Assert::AreEqual (0, goTo);
        Assert::AreEqual (block, model.GetBlock(), L"and the press went to no other control");
    }


    TEST_METHOD (Cells_HaveTheFilesTypeAndTheBootLoader)
    {
        FakeDiskFileIo       io;
        BlockInspectorModel  model;
        BlockContentsTree    tree (&model);



        OpenModel (io, model);
        tree.Build (L"vol.po");

        Assert::AreEqual (std::wstring (L"BIN"),  tree.BuildCells (FindItem (tree, L"SEED"))[BlockContentsTree::kType]);
        Assert::AreEqual (std::wstring (L"None"), tree.BuildCells (FindItem (tree, L"Boot blocks"))[BlockContentsTree::kType], L"the type is the loader, and a new volume's boot blocks are zeros");
        Assert::AreEqual (2u, tree.GetFirstBlock (FindItem (tree, L"Volume directory")));
    }


    TEST_METHOD (File_ExpandsToItsCatalogEntryIndexBlockAndRun)
    {
        FakeDiskFileIo       io;
        BlockInspectorModel  model;
        BlockContentsTree    tree (&model);
        int                  games = -1;
        int                  hello = -1;
        vector<std::wstring> parts;



        OpenModel (io, model);
        tree.Build (L"vol.po");

        games = FindItem (tree, L"GAMES");
        tree.SetExpanded (games, true);
        hello = FindItem (tree, L"HELLO");
        tree.SetExpanded (hello, true);

        for (int part : tree.GetItem (hello).children)
        {
            parts.push_back (tree.GetItem (part).name);
        }

        Assert::AreEqual ((size_t) 3, parts.size());
        Assert::AreEqual (std::wstring (L"Catalog entry"), parts[0]);
        Assert::AreEqual (std::wstring (L"Index block"),   parts[1]);
        Assert::AreEqual (std::wstring (L"Data run 1"),    parts[2]);
        Assert::AreEqual (std::wstring (L"3"), tree.BuildCells (tree.GetItem (hello).children[2])[BlockContentsTree::kBlocks]);
        Assert::AreEqual (tree.GetFirstBlock (games), tree.GetFirstBlock (tree.GetItem (hello).children[0]), L"HELLO's entry is in GAMES's key block");
    }


    TEST_METHOD (FindItemForBlock_FindsTheFileThenItsPartOnceItIsOpen)
    {
        FakeDiskFileIo       io;
        BlockInspectorModel  model;
        BlockContentsTree    tree (&model);
        int                  hello = 0;
        uint32_t             key   = 0;
        int                  item  = -1;



        OpenModel (io, model);
        tree.Build (L"vol.po");

        hello = FindEntry (model.GetVolumeMap (0), L"GAMES/HELLO");
        key   = model.GetVolumeMap (0).entries[hello].keyBlock;

        item = tree.FindItemForBlock (key);
        Assert::AreEqual (std::wstring (L"HELLO"), tree.GetItem (item).name, L"built though GAMES is closed");
        Assert::AreEqual (std::wstring (L"GAMES/HELLO"), tree.FormatItem (item));
        Assert::AreEqual ((size_t) 3, tree.GetPath (item).size(), L"BLOCKS, GAMES, HELLO");

        tree.SetExpanded (item, true);
        Assert::AreEqual (std::wstring (L"Index block"), tree.GetItem (tree.FindItemForBlock (key)).name);

        item = tree.FindItemForBlock (2);
        Assert::AreEqual (std::wstring (L"Volume directory, Blocks 2 to 5"), tree.FormatItem (item));
    }


    TEST_METHOD (Search_ShowsTheMatchWithTheItemsAboveIt)
    {
        FakeDiskFileIo       io;
        BlockInspectorModel  model;
        BlockContentsTree    tree (&model);
        std::wstring         rows;



        OpenModel (io, model);
        tree.Build (L"vol.po");
        tree.SetQuery (L"hel");
        rows = DescribeRows (tree);

        Assert::AreEqual (std::wstring (L"BLOCKS\n  GAMES\n    HELLO\n"), rows, rows.c_str());

        tree.SetQuery (std::wstring());
        Assert::AreEqual ((size_t) 6, tree.GetRows().size(), L"the tree as it was expanded");
    }


    TEST_METHOD (MapView_FilesOnGivesEachFileItsOwnColor)
    {
        FakeDiskFileIo             io;
        BlockInspectorModel        model;
        BlockMapView               view;
        DxuiDpiScaler              scaler;
        BlockMapGrid               grid (k800KBlocks, 400, 400);
        uint32_t                   a      = UINT32_MAX;
        uint32_t                   b      = UINT32_MAX;
        POINT                      at     = {};
        vector<DxuiTooltipSwatch>  first;
        vector<DxuiTooltipSwatch>  second;
        uint32_t                   block  = 0;



        OpenModel (io, model);

        for (block = 0; block < k800KBlocks; block++)
        {
            int64_t  key = model.GetOwnerKey (block);

            if (key >= 0 && a == UINT32_MAX && model.GetRole (block) == SectorRole::FileData)
            {
                a = block;
            }
            else if (key >= 0 && a != UINT32_MAX && b == UINT32_MAX && key != model.GetOwnerKey (a) && model.GetRole (block) == SectorRole::FileData)
            {
                b = block;
            }
        }

        Assert::IsTrue (b != UINT32_MAX, L"two files' data blocks");

        view.SetModel        (&model);
        view.SetFilesColored (true);
        view.Layout          (RECT { 0, 0, 400, 400 }, scaler);
        view.Refresh();

        at = grid.GetCellOrigin (grid.GetCellOf (a));
        Assert::IsTrue (view.GetTooltipSwatches ({ at.x, at.y }, first));
        at = grid.GetCellOrigin (grid.GetCellOf (b));
        Assert::IsTrue (view.GetTooltipSwatches ({ at.x, at.y }, second));

        Assert::AreNotEqual (first[0].argb, second[0].argb);
    }


    TEST_METHOD (Panel_SelectsRowsAndGoesBackAndForward)
    {
        FakeDiskFileIo        io;
        BlockInspectorModel   model;
        BlockInspectorPanel   panel;
        DxuiDarkTheme         theme;
        DxuiDpiScaler         scaler;
        MockDxuiTextRenderer  text;
        int                   games = -1;
        int                   hello = -1;



        OpenModel (io, model);

        panel.Init   (&model, nullptr, &theme, nullptr, &text);
        panel.Layout (RECT { 0, 0, 1400, 800 }, scaler);

        BlockContentsTree  & tree = panel.GetContents().GetTree();

        games = FindItem (tree, L"GAMES");
        panel.GetSelector().SelectItem (games);
        tree.SetExpanded (games, true);
        hello = FindItem (tree, L"HELLO");
        panel.GetSelector().SelectItem (hello);

        Assert::IsTrue (model.IsHighlighted (tree.GetFirstBlock (hello)), L"the file's blocks are highlighted");

        panel.GetSelector().SelectBlock (2);
        Assert::AreEqual (2u, model.GetBlock());
        Assert::AreEqual (std::wstring (L"Volume directory"), tree.GetItem (panel.GetSelector().GetCurrentItem()).name, L"the row of the block's system area is selected");
        Assert::AreEqual (panel.GetSelector().GetCurrentItem(), panel.GetContents().GetSelectedItem());

        panel.GetSelector().GoBack();
        Assert::AreEqual (hello, panel.GetSelector().GetCurrentItem());
        Assert::AreEqual (tree.GetFirstBlock (hello), model.GetBlock());
        panel.GetSelector().GoBack();
        Assert::AreEqual (games, panel.GetSelector().GetCurrentItem());
        panel.GetSelector().GoForward();
        Assert::AreEqual (hello, panel.GetSelector().GetCurrentItem());
    }


    TEST_METHOD (Panel_TypingInTheSearchBoxFiltersContents)
    {
        FakeDiskFileIo        io;
        BlockInspectorModel   model;
        BlockInspectorPanel   panel;
        DxuiDarkTheme         theme;
        DxuiDpiScaler         scaler;
        MockDxuiTextRenderer  text;



        OpenModel (io, model);

        panel.Init   (&model, nullptr, &theme, nullptr, &text);
        panel.Layout (RECT { 0, 0, 1400, 800 }, scaler);

        BlockContentsView  & contents = panel.GetContents();

        contents.GetSearch().SetFocused (true);
        Assert::IsTrue (contents.GetSearch().OnChar (L'h'));
        Assert::IsTrue (contents.GetSearch().OnChar (L'e'));

        Assert::IsTrue   (contents.IsTyping (&contents.GetSearch()), L"keys go to the search box first");
        Assert::AreEqual ((size_t) 3, contents.GetTree().GetRows().size());
        Assert::AreEqual (std::wstring (L"HELLO"), contents.GetTree().GetItem (contents.GetTree().GetRows()[2]).name);
        Assert::AreEqual (3, contents.GetList().GetRowCount());
    }


    TEST_METHOD (Panel_GoToBlockSelectsTheFileThatUsesTheBlock)
    {
        FakeDiskFileIo        io;
        BlockInspectorModel   model;
        BlockInspectorPanel   panel;
        DxuiDarkTheme         theme;
        DxuiDpiScaler         scaler;
        MockDxuiTextRenderer  text;
        int                   hello = 0;
        uint32_t              key   = 0;



        OpenModel (io, model);

        panel.Init   (&model, nullptr, &theme, nullptr, &text);
        panel.Layout (RECT { 0, 0, 1400, 800 }, scaler);

        hello = FindEntry (model.GetVolumeMap (0), L"GAMES/HELLO");
        key   = model.GetVolumeMap (0).entries[hello].keyBlock;

        panel.GetSelector().GoToBlock (key);
        Assert::AreEqual (key, model.GetBlock());
        Assert::AreEqual (std::wstring (L"Selected: GAMES/HELLO"), panel.GetSelectionLine());
        Assert::IsTrue   (panel.GetHeader().GetPath() == vector<std::wstring> { L"BLOCKS", L"GAMES", L"HELLO" }, L"the header line has the file's path");
        Assert::IsTrue   (panel.GetContents().GetTree().FindRow (panel.GetSelector().GetCurrentItem()) >= 0, L"the file's row is on screen");
    }


    TEST_METHOD (Panel_MapColumnIsWideForAFloppyAndNarrowForAHardDrive)
    {
        static constexpr size_t  kDriveBlocks = 8000;

        FakeDiskFileIo        floppyIo;
        FakeDiskFileIo        driveIo;
        BlockInspectorModel   floppy;
        BlockInspectorModel   drive;
        BlockInspectorPanel   floppyPanel;
        BlockInspectorPanel   drivePanel;
        DxuiDarkTheme         theme;
        DxuiDpiScaler         scaler;
        MockDxuiTextRenderer  text;
        RECT                  wide   = {};
        RECT                  narrow = {};



        OpenModel (floppyIo, floppy);
        OpenModel (driveIo, drive, kDriveBlocks);

        floppyPanel.Init   (&floppy, nullptr, &theme, nullptr, &text);
        floppyPanel.Layout (RECT { 0, 0, 1400, 800 }, scaler);
        drivePanel.Init    (&drive, nullptr, &theme, nullptr, &text);
        drivePanel.Layout  (RECT { 0, 0, 1400, 800 }, scaler);

        wide   = floppyPanel.GetFrames().mapColumn;
        narrow = drivePanel.GetFrames().mapColumn;

        Assert::IsTrue (wide.right - wide.left > 2 * (narrow.right - narrow.left) - 1, L"a floppy's map has about twice the width");
        Assert::IsTrue (narrow.right - narrow.left > 0);
    }
};
