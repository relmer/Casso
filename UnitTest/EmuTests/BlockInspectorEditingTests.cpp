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
#include "Ui/DiskInspector/Blocks/BlockFieldsView.h"
#include "Ui/DiskInspector/Blocks/BlockFileSession.h"
#include "Ui/DiskInspector/Blocks/BlockHeaderText.h"
#include "Ui/DiskInspector/Blocks/BlockHexView.h"
#include "Ui/DiskInspector/Blocks/BlockInspectorPanel.h"
#include "Ui/DiskInspector/Blocks/BlockMapView.h"
#include "Ui/DiskInspector/Blocks/BlockStripView.h"
#include "Ui/DiskInspector/InspectorHexLook.h"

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
        void DoubleClick (BlockHexView & view, uint32_t offset, uint32_t block = kBlock)
        {
            for (int click = 0; click < 2; click++)
            {
                Click (view, offset, block);
            }
        }

        //  A press and a release on a view's byte, at the byte's place when
        //  the press starts.
        void Click (BlockHexView & view, uint32_t offset, uint32_t block = kBlock)
        {
            RECT            byte   = view.GetByteRect (panel.GetHexPane().ToViewOffset (block, offset), DxuiHexView::Column::Hex);
            RECT            bounds = view.GetBounds();
            DxuiMouseEvent  ev;



            ev.button      = DxuiMouseButton::Left;
            ev.positionDip = { (byte.left + byte.right) / 2, (byte.top + byte.bottom) / 2 };

            Assert::IsTrue (PtInRect (&bounds, ev.positionDip) != FALSE, L"the byte is in the view");

            ev.kind = DxuiMouseEventKind::Down;
            panel.OnMouse (ev);
            ev.kind = DxuiMouseEventKind::Up;
            panel.OnMouse (ev);
        }

        //  The panel at `boundsPx` with B's view beside A's or below it, as
        //  the button over the views sets it, painted so the views measure
        //  their text.
        void Arrange (const RECT & boundsPx, bool isSide)
        {
            RECT            button = {};
            DxuiMouseEvent  ev;



            panel.Layout (boundsPx, scaler);
            panel.Paint  (painter, text, theme);

            if (panel.GetHexPane().GetPairFrames().isSide != isSide)
            {
                button         = panel.GetAreaButtons().GetImagesButton().GetRect();
                ev.button      = DxuiMouseButton::Left;
                ev.kind        = DxuiMouseEventKind::Down;
                ev.positionDip = { (button.left + button.right) / 2, (button.top + button.bottom) / 2 };

                Assert::IsTrue (panel.OnMouse (ev), L"the images button switches the views");
            }

            panel.Paint (painter, text, theme);
            panel.Paint (painter, text, theme);

            Assert::AreEqual (isSide, panel.GetHexPane().GetPairFrames().isSide, L"the views are arranged");
        }

        //  Two hex digits typed in the control the keyboard was last moved
        //  to, as the window routes keys to it.
        void TypeInFocused()
        {
            Assert::IsNotNull (focused, L"a view has the keyboard");

            for (wchar_t ch : { L'C', L'3' })
            {
                (void) focused->OnKey (DxuiKeyEvent { DxuiKeyEventKind::Down, (WPARAM) ch });
                (void) focused->OnKey (DxuiKeyEvent { DxuiKeyEventKind::Char, (WPARAM) ch });
            }
        }

        //  Two hex digits typed as the window sends them: each key to the
        //  focused hex view alone.
        void TypeAsTheWindowDoes()
        {
            bool  isHandled = false;



            Assert::IsNotNull (focused, L"a view has the keyboard");

            for (wchar_t ch : { L'C', L'3' })
            {
                for (DxuiKeyEventKind kind : { DxuiKeyEventKind::Down, DxuiKeyEventKind::Char })
                {
                    Assert::IsTrue (panel.SendKeyToHexView (focused, DxuiKeyEvent { kind, (WPARAM) ch }, isHandled), L"the focused control is a hex view");
                }
            }
        }

        IDxuiControl  * focused = nullptr;
    };


    //  A double-click on a byte of one view, then typing routed as the
    //  window routes it, edits that view's image. Both views are in edit
    //  mode while comparing, so a key fanned out to every child would
    //  reach the first view in the list, whichever was clicked.
    static void AssertTypingThroughTheWindowEdits (bool isSide, bool isB)
    {
        Rig                   rig (true);
        BlockInspectorModel & image = isB ? *rig.model.GetOtherModel() : rig.model;
        BlockInspectorModel & other = isB ? rig.model : *rig.model.GetOtherModel();



        rig.panel.SetOnChildPressed ([&rig] (IDxuiControl * child) { rig.focused = child; });
        rig.Arrange (RECT { 0, 0, 2000, 2000 }, isSide);

        rig.DoubleClick (isB ? rig.GetViewB() : rig.GetViewA(), kOffset);
        rig.TypeAsTheWindowDoes();

        Assert::IsTrue (image.GetEdits().IsChanged (kBlock, (int) kOffset), L"the typing edits the image clicked");
        Assert::IsTrue (other.GetEdits().IsEmpty(), L"and not the other image");
    }


    TEST_METHOD (Typing_AfterADoubleClickInAsViewEditsA_Stacked)    { AssertTypingThroughTheWindowEdits (false, false); }
    TEST_METHOD (Typing_AfterADoubleClickInAsViewEditsA_SideBySide) { AssertTypingThroughTheWindowEdits (true,  false); }
    TEST_METHOD (Typing_AfterADoubleClickInBsViewEditsB_Stacked)    { AssertTypingThroughTheWindowEdits (false, true); }
    TEST_METHOD (Typing_AfterADoubleClickInBsViewEditsB_SideBySide) { AssertTypingThroughTheWindowEdits (true,  true); }


    //  A double-click on a byte of one view, at each arrangement, edits
    //  that view's image and moves the keys to it.
    static void AssertDoubleClickEdits (bool isSide, bool isB, uint32_t block)
    {
        Rig               rig (true);
        BlockInspectorModel & image = isB ? *rig.model.GetOtherModel() : rig.model;
        BlockInspectorModel & other = isB ? rig.model : *rig.model.GetOtherModel();



        rig.panel.SetOnChildPressed ([&rig] (IDxuiControl * child) { rig.focused = child; });
        rig.Arrange (RECT { 0, 0, 2000, 2000 }, isSide);

        rig.DoubleClick (isB ? rig.GetViewB() : rig.GetViewA(), kOffset, block);

        Assert::IsTrue   (rig.panel.IsEditing(), L"a double-click starts editing");
        Assert::AreEqual (isB, rig.panel.IsEditingB(), L"in the view clicked");
        Assert::IsTrue   (rig.focused == (isB ? (IDxuiControl *) &rig.GetViewB() : (IDxuiControl *) &rig.GetViewA()), L"the view clicked has the keys");

        rig.TypeInFocused();

        Assert::IsTrue (image.GetEdits().IsChanged (block, (int) kOffset), L"the typing edits the image clicked");
        Assert::IsTrue (other.GetEdits().IsEmpty(), L"and not the other image");
    }


    TEST_METHOD (DoubleClick_InAsViewEditsA_Stacked)                  { AssertDoubleClickEdits (false, false, kBlock); }
    TEST_METHOD (DoubleClick_InAsViewEditsA_SideBySide)               { AssertDoubleClickEdits (true,  false, kBlock); }
    TEST_METHOD (DoubleClick_InBsViewEditsB_Stacked)                  { AssertDoubleClickEdits (false, true,  kBlock); }
    TEST_METHOD (DoubleClick_InBsViewEditsB_SideBySide)               { AssertDoubleClickEdits (true,  true,  kBlock); }
    TEST_METHOD (DoubleClick_InAsViewOnTheNextBlockEditsA_Stacked)    { AssertDoubleClickEdits (false, false, kBlock + 1); }
    TEST_METHOD (DoubleClick_InAsViewOnTheNextBlockEditsA_SideBySide) { AssertDoubleClickEdits (true,  false, kBlock + 1); }
    TEST_METHOD (DoubleClick_InBsViewOnTheNextBlockEditsB_Stacked)    { AssertDoubleClickEdits (false, true,  kBlock + 1); }
    TEST_METHOD (DoubleClick_InBsViewOnTheNextBlockEditsB_SideBySide) { AssertDoubleClickEdits (true,  true,  kBlock + 1); }


    //  A click on a byte of A's view in another block makes that block
    //  current; the views stay where they are, with the same bytes across.
    static void AssertClickKeepsTheLayout (bool isSide)
    {
        Rig                    rig (true);
        HexPairLayout::Frames  before;
        int                    perRow = 0;



        rig.panel.SetOnChildPressed ([&rig] (IDxuiControl * child) { rig.focused = child; });
        rig.Arrange (RECT { 0, 0, 2000, 2000 }, isSide);

        before = rig.panel.GetHexPane().GetPairFrames();
        perRow = rig.GetViewA().GetBytesPerRow();

        rig.Click (rig.GetViewA(), kOffset, kBlock + 1);
        rig.panel.Paint (rig.painter, rig.text, rig.theme);
        rig.panel.Paint (rig.painter, rig.text, rig.theme);

        Assert::AreEqual (kBlock + 1, rig.model.GetBlock(), L"the block clicked is current");
        Assert::AreEqual (before.isSide, rig.panel.GetHexPane().GetPairFrames().isSide, L"the arrangement is the same");
        Assert::IsTrue   (EqualRect (&before.a, &rig.panel.GetHexPane().GetPairFrames().a) != FALSE, L"A's view is where it was");
        Assert::IsTrue   (EqualRect (&before.b, &rig.panel.GetHexPane().GetPairFrames().b) != FALSE, L"B's view is where it was");
        Assert::AreEqual (perRow, rig.GetViewA().GetBytesPerRow(), L"with the same bytes across");
    }


    TEST_METHOD (Fields_HoverMarksTheFieldInBothViews)
    {
        Rig                 rig (true);
        RECT                bounds = {};
        DxuiMouseEvent      ev;
        const BlockField  * field  = nullptr;
        uint8_t             markA  = 0;
        uint8_t             markB  = 0;
        uint64_t            at     = 0;



        //  The volume directory's key block has fields.
        rig.panel.GetSelector().SelectBlock (2);
        rig.panel.Paint (rig.painter, rig.text, rig.theme);

        Assert::IsFalse (rig.panel.GetHexPane().GetFields().GetFields().empty(), L"the block has fields");

        bounds  = rig.panel.GetHexPane().GetFields().GetBounds();
        ev.kind = DxuiMouseEventKind::Move;

        for (LONG y = bounds.top; y < bounds.bottom && rig.panel.GetHexPane().GetFields().FindRowAt (ev.positionDip) != 0; y++)
        {
            ev.positionDip = { (bounds.left + bounds.right) / 2, y };
        }

        Assert::AreEqual (0, rig.panel.GetHexPane().GetFields().FindRowAt (ev.positionDip), L"the pointer is on the first field");

        rig.panel.OnMouse (ev);

        field = &rig.panel.GetHexPane().GetFields().GetFields()[0];
        at    = rig.panel.GetHexPane().ToViewOffset (2, field->offset);

        rig.GetViewA().GetSource()->ReadMarks (at, std::span<uint8_t> (&markA, 1));
        rig.GetViewB().GetSource()->ReadMarks (at, std::span<uint8_t> (&markB, 1));

        Assert::AreEqual ((int) InspectorHexLook::kMarkField, (int) markA, L"A's byte is marked");
        Assert::AreEqual ((int) InspectorHexLook::kMarkField, (int) markB, L"and B's");
    }


    TEST_METHOD (Click_InAsViewKeepsTheLayout_Stacked)     { AssertClickKeepsTheLayout (false); }
    TEST_METHOD (Click_InAsViewKeepsTheLayout_SideBySide)   { AssertClickKeepsTheLayout (true); }


    //  A window wide enough for a hex area of about 840 px: the views side by
    //  side, each filled with as many bytes across as fit.
    TEST_METHOD (Layout_AWideWindowPutsTheViewsSideBySideAndFillsThem)
    {
        Rig    rig (true);
        RECT   a      = {};
        int    perRow = 0;



        rig.panel.Layout (RECT { 0, 0, 2870, 1100 }, rig.scaler);
        rig.panel.Paint  (rig.painter, rig.text, rig.theme);
        rig.panel.Paint  (rig.painter, rig.text, rig.theme);

        a      = rig.GetViewA().GetBounds();
        perRow = rig.GetViewA().GetBytesPerRow();

        Assert::IsTrue (rig.panel.GetFrames().hex.right - rig.panel.GetFrames().hex.left >= 800, L"the hex area is about 840 px wide");
        Assert::IsTrue (rig.panel.GetHexPane().GetPairFrames().isSide, L"side by side");
        Assert::IsTrue (perRow >= 8, L"at least 8 bytes across");
        Assert::IsTrue (rig.GetViewA().GetContentWidthPxFor (perRow + 1) > a.right - a.left - 30, L"no more bytes fit");
    }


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


    //  Both images' edits are one undo order: Ctrl+Z undoes the newest edit
    //  wherever it was made, whichever view has the keys.
    TEST_METHOD (Undo_BothImagesShareOneUndoOrder)
    {
        Rig                   rig (true);
        BlockInspectorModel & b = *rig.model.GetOtherModel();



        rig.panel.SetEditing (true);
        rig.Type (rig.GetViewA());
        rig.Type (rig.GetViewB());

        //  The keys are in A's view, but B's edit is the newest.
        Assert::IsTrue (rig.panel.SelectEditView (&rig.GetViewA()));
        Assert::IsTrue (rig.edits->HandleKey (MakeCtrlKey ('Z')));

        Assert::IsTrue  (b.GetEdits().IsEmpty(), L"the first Ctrl+Z undoes B's edit, the newest");
        Assert::IsFalse (rig.model.GetEdits().IsEmpty(), L"A's edit is pending");

        Assert::IsTrue (rig.edits->HandleKey (MakeCtrlKey ('Z')));
        Assert::IsTrue (rig.model.GetEdits().IsEmpty(), L"the second undoes A's");

        Assert::IsTrue  (rig.edits->HandleKey (MakeCtrlKey ('Y')));
        Assert::IsFalse (rig.model.GetEdits().IsEmpty(), L"the first Ctrl+Y redoes A's edit, the older");
        Assert::IsTrue  (b.GetEdits().IsEmpty());

        Assert::IsTrue  (rig.edits->HandleKey (MakeCtrlKey ('Y')));
        Assert::IsFalse (b.GetEdits().IsEmpty(), L"the second redoes B's");
    }


    //  A new edit in one image ends the redo of an edit undone in the other.
    TEST_METHOD (Undo_ANewEditInEitherImageEndsTheRedo)
    {
        Rig                   rig (true);
        BlockInspectorModel & b = *rig.model.GetOtherModel();



        rig.panel.SetEditing (true);
        rig.Type (rig.GetViewB());
        rig.edits->Undo();

        Assert::IsTrue (b.GetEdits().IsEmpty());

        rig.Type (rig.GetViewA());
        rig.edits->Redo();

        Assert::IsTrue (b.GetEdits().IsEmpty(), L"B's undone edit isn't redone after A's new edit");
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



        rig.panel.GetHexPane().GetHexView().BuildContextMenu  (itemsA);
        rig.panel.GetHexPane().GetHexViewB().BuildContextMenu (itemsB);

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



        Assert::IsFalse (rig.panel.GetFrames().isFieldsBeside, L"the fields are under the hex views by default");

        button         = rig.panel.GetAreaButtons().GetFieldsButton().GetRect();
        ev.button      = DxuiMouseButton::Left;
        ev.kind        = DxuiMouseEventKind::Down;
        ev.positionDip = { (button.left + button.right) / 2, (button.top + button.bottom) / 2 };

        Assert::IsTrue  (rig.panel.GetHexTooltip (ev.positionDip, tip, anchor, swatches));
        Assert::AreEqual (std::wstring (L"Move the fields beside the hex view"), tip);

        Assert::IsTrue  (rig.panel.OnMouse (ev));
        Assert::IsTrue  (rig.panel.GetFrames().isFieldsBeside, L"the button moves them beside");
        Assert::IsTrue  (rig.panel.GetFieldsPlace() == BlockInspectorLayout::FieldsPlace::Beside, L"and the place chosen is saved");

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


    TEST_METHOD (Strip_AClickOnAnExtentGoesToTheBlockClickedAndZoomsTheMap)
    {
        Rig             rig (false);
        vector<RECT>    rects;
        DxuiMouseEvent  ev;
        uint32_t        block = 0;



        //  The volume directory's blocks 2 to 5 are one extent.
        rig.panel.GetSelector().SelectBlock (4);
        rig.panel.Paint (rig.painter, rig.text, rig.theme);

        Assert::IsFalse (rig.panel.GetStrip().GetExtents().empty());
        Assert::IsFalse (rig.panel.GetStrip().GetExtents()[0].empty());

        rects = rig.panel.GetStrip().GetExtentRects (0);
        ev.button      = DxuiMouseButton::Left;
        ev.positionDip = { (rects.back().left + rects.back().right) / 2, (rects.back().top + rects.back().bottom) / 2 };
        block          = BlockStripExtents::GetBlockAt (rig.panel.GetStrip().GetExtents()[0].back(), rects.back(), ev.positionDip.x);
        ev.kind        = DxuiMouseEventKind::Down;
        rig.panel.OnMouse (ev);
        ev.kind        = DxuiMouseEventKind::Up;
        rig.panel.OnMouse (ev);

        Assert::AreEqual (block, rig.model.GetBlock(), L"the block clicked is current");
        Assert::IsTrue   (rig.panel.GetMap().IsFlying(), L"the map flies to the extent");
    }
};
