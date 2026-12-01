#include "Pch.h"
#include "../EhmTestHelper.h"
#include "../Casso/FakeHostClipboard.h"
#include "../Dxui/MockDxuiPainter.h"
#include "../Dxui/MockDxuiTextRenderer.h"
#include "FakeBlockDialogs.h"
#include "FakeBlockFrame.h"
#include "FakeDiskFileIo.h"
#include "Devices/Disk/FilePath.h"
#include "Devices/Disk/Inspector/Blocks/BlockInspectorModel.h"
#include "Machines/Apple2/Common/ProDosSkeleton.h"
#include "Machines/Apple2/Common/ProDosVolume.h"
#include "Ui/DiskInspector/Blocks/BlockEditController.h"
#include "Ui/DiskInspector/Blocks/BlockFileSession.h"
#include "Ui/DiskInspector/Blocks/BlockHeaderText.h"
#include "Ui/DiskInspector/Blocks/BlockHexView.h"
#include "Ui/DiskInspector/Blocks/BlockInspectorPanel.h"
#include "Ui/DiskInspector/Blocks/BlockMapView.h"
#include "Ui/DiskInspector/Blocks/BlockStripView.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorEditingTests
//
//  Block mode's panel with its edits, without a window: typing in A's and
//  B's views and undoing it, before and after the images are compared
//  again; a double-click, the keys and a paste acting on the view they
//  happen in; the hex menus' "Copy block from" items; the buttons over the
//  fields and the hex views; and a click on an extent of the file strip.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (BlockInspectorEditingTests)
{
public:

    static constexpr size_t    kBlockBytes = 512;
    static constexpr size_t    k800KBlocks = 1600;
    static constexpr int64_t   kTime       = 1'700'000'000;
    static constexpr uint32_t  kBlock      = 300;
    static constexpr uint32_t  kOffset     = 6;
    static constexpr int64_t   kSettledMs  = 1000;   // later than the recompare's delay
    static constexpr Word      kLoad       = 0x2000;

    //  vol.po with a file SEED, compared with other.po, which differs in
    //  byte 4 of block 300, and the panel and the edits at block 300.
    struct Rig
    {
        FakeDiskFileIo                        io;
        BlockInspectorModel                   model;
        BlockInspectorPanel                   panel;
        DxuiDarkTheme                         theme;
        DxuiDpiScaler                         scaler;
        MockDxuiPainter                       painter;
        MockDxuiTextRenderer                  text;
        FakeBlockDialogs                      dialogs;
        FakeBlockFrame                        frame;
        FakeHostClipboard                     clipboard;
        BlockFileSession                      session { model, dialogs, frame };
        std::unique_ptr<BlockEditController>  edits;

        explicit Rig (bool isComparing)
        {
            vector<Byte>                     buffer (k800KBlocks * kBlockBytes, 0);
            vector<Byte>                     next;
            vector<Byte>                     bytes;
            FilePayload                      payload;
            std::unique_ptr<BlockImageFile>  file;
            std::unique_ptr<BlockImageFile>  other;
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

            if (isComparing)
            {
                bytes = next;
                bytes[kBlock * kBlockBytes + 4] ^= 0xFF;
                io.files["other.po"]  = bytes;
                io.stamps["other.po"] = { bytes.size(), kTime };

                AssertSucceeded (BlockImageFile::Open (io, "other.po", other, error));
                AssertSucceeded (model.CompareWith (std::move (other)));
            }

            panel.Init   (&model, nullptr, &theme, nullptr, &text);
            panel.Layout (RECT { 0, 0, 1180, 700 }, scaler);
            panel.GetSelector().SelectBlock (kBlock);
            panel.Paint  (painter, text, theme);
            panel.Paint  (painter, text, theme);

            edits = std::make_unique<BlockEditController> (BlockEditController::Parts { model, panel.GetJobs(), panel, dialogs, frame, session, session, clipboard });
        }

        BlockHexView & GetViewA() { return *panel.GetHexView(); }
        BlockHexView & GetViewB() { return panel.GetHexPane().GetHexViewB(); }

        //  Two hex digits typed in a view at block 300's byte 6, as a window
        //  delivers each keystroke: the key-down, then the character.
        void Type (BlockHexView & view)
        {
            view.GoToOffset (panel.GetHexPane().ToViewOffset (kBlock, kOffset));

            for (wchar_t ch : { L'C', L'3' })
            {
                (void) view.OnKey (DxuiKeyEvent { DxuiKeyEventKind::Down, (WPARAM) ch });
                (void) view.OnKey (DxuiKeyEvent { DxuiKeyEventKind::Char, (WPARAM) ch });
            }
        }

        Byte ReadShown (BlockHexView & view)
        {
            uint8_t  byte = 0;



            view.GetSource()->ReadBytes (panel.GetHexPane().ToViewOffset (kBlock, kOffset), std::span<uint8_t> (&byte, 1));

            return byte;
        }

        Byte ReadFile (const char * name) { return io.files[name][kBlock * kBlockBytes + kOffset]; }

        //  The images compared again, as the window's frames do once the
        //  edits have settled.
        void Recompare()
        {
            edits->RecompareAfterEdits (0);
            edits->RecompareAfterEdits (kSettledMs);
        }

        //  Two presses and releases on a view's byte, a double-click.
        void DoubleClick (BlockHexView & view, uint32_t offset)
        {
            RECT            byte = view.GetByteRect (panel.GetHexPane().ToViewOffset (kBlock, offset), DxuiHexView::Column::Hex);
            DxuiMouseEvent  ev;



            ev.button      = DxuiMouseButton::Left;
            ev.positionDip = { (byte.left + byte.right) / 2, (byte.top + byte.bottom) / 2 };

            for (int click = 0; click < 2; click++)
            {
                ev.kind = DxuiMouseEventKind::Down;
                panel.OnMouse (ev);
                ev.kind = DxuiMouseEventKind::Up;
                panel.OnMouse (ev);
            }
        }
    };


    static DxuiKeyEvent MakeCtrlKey (WPARAM vk)
    {
        DxuiKeyEvent  ev;



        ev.vk   = vk;
        ev.ctrl = true;

        return ev;
    }


    static void AssertUndone (Rig & rig, BlockHexView & view, BlockInspectorModel & image, const char * file)
    {
        rig.edits->Undo();

        Assert::IsTrue   (image.GetEdits().IsEmpty(), L"the edit is undone");
        Assert::AreEqual ((size_t) 0, rig.model.CountUnsavedBlocks(), L"no block is unsaved");
        Assert::AreEqual (rig.ReadFile (file), rig.ReadShown (view), L"the view has the byte as it was");
    }


    TEST_METHOD (Undo_RevertsTypingInA)
    {
        Rig  rig (true);



        rig.panel.SetEditing (true);
        rig.Type (rig.GetViewA());

        Assert::AreEqual ((Byte) 0xC3, rig.ReadShown (rig.GetViewA()));
        Assert::AreEqual ((size_t) 1, rig.model.CountUnsavedBlocks());

        AssertUndone (rig, rig.GetViewA(), rig.model, "vol.po");
    }


    TEST_METHOD (Undo_RevertsTypingInAAfterTheRecompare)
    {
        Rig  rig (true);



        rig.panel.SetEditing (true);
        rig.Type (rig.GetViewA());
        rig.Recompare();

        Assert::IsTrue (rig.model.IsDifferent (kBlock));

        AssertUndone (rig, rig.GetViewA(), rig.model, "vol.po");

        rig.Recompare();
        Assert::AreEqual (0, rig.model.GetEdits().CountChangedBytes(), L"no edit is pending after the recompare");
    }


    TEST_METHOD (Undo_RevertsTypingInB)
    {
        Rig  rig (true);



        rig.panel.SetEditing (true);
        rig.Type (rig.GetViewB());

        Assert::AreEqual ((Byte) 0xC3, rig.ReadShown (rig.GetViewB()));
        Assert::IsTrue   (rig.panel.IsEditingB());

        AssertUndone (rig, rig.GetViewB(), *rig.model.GetOtherModel(), "other.po");
    }


    TEST_METHOD (Undo_RevertsTypingInBAfterTheRecompare)
    {
        Rig  rig (true);



        rig.panel.SetEditing (true);
        rig.Type (rig.GetViewB());
        rig.Recompare();

        AssertUndone (rig, rig.GetViewB(), *rig.model.GetOtherModel(), "other.po");
    }


    TEST_METHOD (Undo_CtrlZInBsViewUndoesBsEdit)
    {
        Rig  rig (true);



        rig.panel.SetEditing (true);
        rig.Type (rig.GetViewA());
        rig.Type (rig.GetViewB());

        //  The keys go to A's view, then to B's, as the window routes them.
        Assert::IsTrue (rig.panel.SelectEditView (&rig.GetViewA()));
        Assert::IsTrue (rig.panel.SelectEditView (&rig.GetViewB()));
        Assert::IsTrue (rig.edits->HandleKey (MakeCtrlKey ('Z')));

        Assert::IsTrue  (rig.model.GetOtherModel()->GetEdits().IsEmpty(), L"Ctrl+Z in B's view undoes B's edit");
        Assert::IsFalse (rig.model.GetEdits().IsEmpty(), L"A's edit is pending");
    }


    TEST_METHOD (DoubleClick_InBsViewEditsB)
    {
        Rig  rig (true);



        rig.DoubleClick (rig.GetViewB(), kOffset);

        Assert::IsTrue   (rig.panel.IsEditing(), L"a double-click starts editing");
        Assert::IsTrue   (rig.panel.IsEditingB(), L"in B's view");
        Assert::IsTrue   (rig.panel.GetEditHexView() == &rig.GetViewB());
        Assert::AreEqual (rig.panel.GetHexPane().ToViewOffset (kBlock, kOffset), rig.GetViewB().GetCaret());

        for (wchar_t ch : { L'C', L'3' })
        {
            (void) rig.GetViewB().OnKey (DxuiKeyEvent { DxuiKeyEventKind::Down, (WPARAM) ch });
            (void) rig.GetViewB().OnKey (DxuiKeyEvent { DxuiKeyEventKind::Char, (WPARAM) ch });
        }

        Assert::IsTrue  (rig.model.GetOtherModel()->GetEdits().IsChanged (kBlock, (int) kOffset), L"the typing edits B");
        Assert::IsTrue  (rig.model.GetEdits().IsEmpty(), L"and not A");
    }


    TEST_METHOD (DoubleClick_WhileEditingMovesTheEditsToTheViewClicked)
    {
        Rig  rig (true);



        rig.DoubleClick (rig.GetViewA(), kOffset);
        Assert::IsFalse (rig.panel.IsEditingB());

        rig.DoubleClick (rig.GetViewB(), kOffset);
        Assert::IsTrue   (rig.panel.IsEditingB(), L"a double-click in B's view while editing A moves the edits to B");
        Assert::AreEqual (rig.panel.GetHexPane().ToViewOffset (kBlock, kOffset), rig.GetViewB().GetCaret());

        rig.DoubleClick (rig.GetViewA(), kOffset);
        Assert::IsFalse (rig.panel.IsEditingB(), L"and back to A");
    }


    TEST_METHOD (Paste_GoesIntoTheViewTheKeysAreIn)
    {
        Rig       rig (true);
        uint32_t  block  = 0;
        int       offset = 0;



        rig.clipboard.hasText     = true;
        rig.clipboard.textToPaste = L"AA BB";

        rig.DoubleClick (rig.GetViewB(), kOffset);

        Assert::IsTrue   (rig.panel.TryGetCaretByte (block, offset));
        Assert::AreEqual (kBlock, block);
        Assert::AreEqual ((int) kOffset, offset);

        Assert::IsTrue (rig.edits->HandleKey (MakeCtrlKey ('V')));

        Assert::IsTrue (rig.model.GetOtherModel()->GetEdits().IsChanged (kBlock, (int) kOffset + 1), L"B's block has the paste");
        Assert::IsTrue (rig.model.GetEdits().IsEmpty(), L"A's doesn't");
    }


    static const DxuiCommand * FindCopyItem (const std::vector<DxuiPopupMenuItem> & items)
    {
        for (const DxuiPopupMenuItem & item : items)
        {
            if (item.command != nullptr && item.command->label.starts_with (L"Copy block from"))
            {
                return item.command.get();
            }
        }

        return nullptr;
    }


    TEST_METHOD (HexMenu_EachViewCopiesTheOtherImagesBlock)
    {
        Rig                             rig (true);
        SideNames                       names = BlockHeaderText::GetSideNames (rig.model);
        std::vector<DxuiPopupMenuItem>  itemsA;
        std::vector<DxuiPopupMenuItem>  itemsB;
        const DxuiCommand             * copyA = nullptr;
        const DxuiCommand             * copyB = nullptr;



        rig.panel.BuildHexMenu (false, itemsA);
        rig.panel.BuildHexMenu (true,  itemsB);

        copyA = FindCopyItem (itemsA);
        copyB = FindCopyItem (itemsB);

        Assert::IsNotNull (copyA);
        Assert::IsNotNull (copyB, L"B's menu has the item too");
        Assert::AreEqual  (L"Copy block from \"" + names.b + L"\"", copyA->label);
        Assert::AreEqual  (L"Copy block from \"" + names.a + L"\"", copyB->label);
        Assert::IsTrue    (copyB->IsEnabled(), L"the block differs");

        copyB->dispatch();

        Assert::IsTrue (rig.model.GetOtherModel()->GetEdits().HasChanges (kBlock), L"B's block has A's bytes as an edit");
        Assert::IsTrue (rig.model.GetEdits().IsEmpty(), L"A is as it was");
    }

    TEST_METHOD (AreaButtons_MoveTheFieldsAndTheImagesViews)
    {
        Rig             rig (true);
        RECT                       button   = {};
        DxuiMouseEvent             ev;
        bool                       wasSide  = false;
        std::wstring               tip;
        RECT                       anchor   = {};
        vector<DxuiTooltipSwatch>  swatches;



        Assert::IsTrue (rig.panel.GetFrames().isFieldsBeside, L"the fields are beside the hex views");

        button         = rig.panel.GetAreaButtons().GetFieldsButton().GetRect();
        ev.button      = DxuiMouseButton::Left;
        ev.kind        = DxuiMouseEventKind::Down;
        ev.positionDip = { (button.left + button.right) / 2, (button.top + button.bottom) / 2 };

        Assert::IsTrue  (rig.panel.GetHexTooltip (ev.positionDip, tip, anchor, swatches));
        Assert::AreEqual (std::wstring (L"Move the fields below the hex view"), tip);

        Assert::IsTrue  (rig.panel.OnMouse (ev));
        Assert::IsFalse (rig.panel.GetFrames().isFieldsBeside, L"the button moves them below");
        Assert::IsTrue  (rig.panel.GetFieldsPlace() == BlockInspectorLayout::FieldsPlace::Below, L"and the place chosen is saved");

        button         = rig.panel.GetAreaButtons().GetImagesButton().GetRect();
        ev.positionDip = { (button.left + button.right) / 2, (button.top + button.bottom) / 2 };
        wasSide        = rig.panel.GetHexPane().GetPairFrames().isSide;

        Assert::IsTrue   (rig.panel.GetHexTooltip (ev.positionDip, tip, anchor, swatches));
        Assert::AreEqual (std::wstring (wasSide ? L"Show the images stacked" : L"Show the images side by side"), tip);

        Assert::IsTrue  (rig.panel.OnMouse (ev));
        Assert::AreNotEqual (wasSide, rig.panel.GetHexPane().GetPairFrames().isSide, L"the button switches the views");
        Assert::IsTrue  (rig.panel.GetHexPane().GetArrangement() != HexPairLayout::Arrangement::Auto, L"as the menu's Second image items set it");
    }


    TEST_METHOD (AreaButtons_TheImagesButtonIsThereOnlyWhileComparing)
    {
        Rig  rig (false);



        Assert::IsTrue  (rig.panel.GetAreaButtons().GetFieldsButton().IsShown());
        Assert::IsFalse (rig.panel.GetAreaButtons().GetImagesButton().IsShown());
    }


    TEST_METHOD (Strip_AClickOnAnExtentGoesToItsFirstBlockAndZoomsTheMap)
    {
        Rig             rig (false);
        vector<RECT>    rects;
        DxuiMouseEvent  ev;
        uint32_t        first = 0;



        //  The volume directory's blocks 2 to 5 are one extent.
        rig.panel.GetSelector().SelectBlock (4);
        rig.panel.Paint (rig.painter, rig.text, rig.theme);

        Assert::IsFalse (rig.panel.GetStrip().GetExtents().empty());
        Assert::IsFalse (rig.panel.GetStrip().GetExtents()[0].empty());

        rects = rig.panel.GetStrip().GetExtentRects (0);
        first = rig.panel.GetStrip().GetExtents()[0].back().first;

        ev.button      = DxuiMouseButton::Left;
        ev.positionDip = { (rects.back().left + rects.back().right) / 2, (rects.back().top + rects.back().bottom) / 2 };
        ev.kind        = DxuiMouseEventKind::Down;
        rig.panel.OnMouse (ev);
        ev.kind        = DxuiMouseEventKind::Up;
        rig.panel.OnMouse (ev);

        Assert::AreEqual (first, rig.model.GetBlock(), L"the extent's first block is current");
        Assert::IsTrue   (rig.panel.GetMap().IsFlying(), L"the map flies to the extent");
    }
};
