#include "Pch.h"
#include "../EhmTestHelper.h"
#include "../Casso/FakeHostClipboard.h"
#include "FakeBlockDialogs.h"
#include "FakeBlockFrame.h"
#include "FakeBlockJobs.h"
#include "FakeBlockView.h"
#include "FakeDiskFileIo.h"
#include "Devices/Disk/Inspector/Blocks/BlockInspectorModel.h"
#include "Machines/Apple2/Common/ProDosSkeleton.h"
#include "Ui/DiskInspector/Blocks/BlockEditController.h"
#include "Ui/DiskInspector/Blocks/BlockFileSession.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  BlockEditControllerTests
//
//  Block mode's edits with fakes for the window and the panel: saving and
//  undoing a save, the keys while editing, copying a block, and the
//  question when the window closes with unsaved edits.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (BlockEditControllerTests)
{
public:

    static constexpr size_t    kBlockBytes = 512;
    static constexpr size_t    kBlocks     = 1600;
    static constexpr int64_t   kTime       = 1'700'000'000;
    static constexpr uint32_t  kEdited     = 2;
    static constexpr Byte      kValue      = 0xA5;

    //  The edits and the parts they call, over vol.po in a fake file system.
    struct Rig
    {
        FakeDiskFileIo       io;
        BlockInspectorModel  model;
        FakeBlockDialogs     dialogs;
        FakeBlockFrame       frame;
        FakeBlockJobs        jobs;
        FakeBlockView        view;
        FakeHostClipboard    clipboard;
        BlockFileSession     session { model, dialogs, frame };
        BlockEditController  edits   { { model, jobs, view, dialogs, frame, session, session, clipboard } };

        Rig()
        {
            vector<Byte>  buffer (kBlocks * kBlockBytes, 0);

            AssertSucceeded (ProDosSkeleton::Write (buffer, "EDITS"));
            io.files["vol.po"]  = buffer;
            io.stamps["vol.po"] = { buffer.size(), kTime };

            session.SetFile (io, L"vol.po");
            session.Attach (jobs, view);
            session.Open();
        }

        void EditOneByte()
        {
            int  overflow = 0;

            model.SelectBlock (kEdited);
            Assert::AreEqual (1, model.Paste (0, L"A5", false, overflow));
        }

        Byte GetFileByte (const char * file = "vol.po") { return io.files[file][kEdited * kBlockBytes]; }

        //  vol.po compared with a copy of it, b.po.
        void Compare()
        {
            io.files["b.po"]  = io.files["vol.po"];
            io.stamps["b.po"] = io.stamps["vol.po"];

            session.CompareWithFile (L"b.po");
            Assert::IsTrue (model.IsComparing());
        }

        void EditB() { Assert::IsTrue (model.GetOtherModel()->TypeAt (kEdited, 0, true, true, L'C')); }
    };


    static DxuiKeyEvent MakeKey (WPARAM vk, bool isCtrl)
    {
        DxuiKeyEvent  ev;



        ev.vk   = vk;
        ev.ctrl = isCtrl;

        return ev;
    }


    TEST_METHOD (Save_WritesTheEditToTheFile)
    {
        Rig  rig;



        rig.EditOneByte();
        rig.edits.Save();
        rig.edits.UpdateEditControls();

        Assert::AreEqual (kValue, rig.GetFileByte());
        Assert::IsTrue (rig.model.GetEdits().IsEmpty());
        Assert::AreEqual (std::wstring (L"Saved to vol.po"), rig.view.lastState.note);
    }


    TEST_METHOD (Save_ThatFailsShowsAnError)
    {
        Rig  rig;



        rig.EditOneByte();
        rig.io.files["vol.po"].resize (kBlockBytes);
        rig.edits.Save();

        Assert::AreEqual ((size_t) 1, rig.dialogs.errors.size());
        Assert::IsTrue (rig.dialogs.errors[0].starts_with (L"The edits to vol.po weren't saved."));
        Assert::IsFalse (rig.model.GetEdits().IsEmpty());
    }


    TEST_METHOD (Save_WhileBusyWritesNothing)
    {
        Rig  rig;



        rig.EditOneByte();
        rig.jobs.isBusy = true;
        rig.edits.Save();

        Assert::AreEqual ((Byte) 0, rig.GetFileByte());
        Assert::IsFalse (rig.model.GetEdits().IsEmpty());
    }


    TEST_METHOD (UndoApplied_RestoresTheFile)
    {
        Rig  rig;



        rig.EditOneByte();
        rig.edits.Save();
        rig.edits.UndoApplied();
        rig.edits.UpdateEditControls();

        Assert::AreEqual ((Byte) 0, rig.GetFileByte());
        Assert::AreEqual (std::wstring (L"Undid the save to vol.po"), rig.view.lastState.note);
    }


    TEST_METHOD (Discard_DropsTheEdits)
    {
        Rig  rig;



        rig.EditOneByte();
        rig.edits.Discard();

        Assert::IsTrue (rig.model.GetEdits().IsEmpty());
    }


    TEST_METHOD (HandleKey_CtrlZUndoesAndEscapeStopsEditing)
    {
        Rig  rig;



        rig.EditOneByte();
        rig.view.isEditing = true;

        Assert::IsTrue (rig.edits.HandleKey (MakeKey ('Z', true)));
        Assert::IsTrue (rig.model.GetEdits().IsEmpty());

        Assert::IsTrue (rig.edits.HandleKey (MakeKey (VK_ESCAPE, false)));
        Assert::IsFalse (rig.view.isEditing);

        Assert::IsFalse (rig.edits.HandleKey (MakeKey ('Q', false)));
    }


    TEST_METHOD (Undo_OutsideEditingUndoesAndRedoesTheUnsavedEdit)
    {
        Rig  rig;



        rig.EditOneByte();
        rig.view.isEditing = false;

        rig.edits.Undo();
        Assert::IsTrue (rig.model.GetEdits().IsEmpty());

        rig.edits.Redo();
        Assert::IsFalse (rig.model.GetEdits().IsEmpty());
        Assert::AreEqual ((Byte) 0, rig.GetFileByte(), L"the edit is unsaved");
    }


    TEST_METHOD (HandleKey_CtrlShiftZRedoes)
    {
        Rig           rig;
        DxuiKeyEvent  redo = MakeKey ('Z', true);



        redo.shift = true;
        rig.EditOneByte();
        rig.view.isEditing = true;

        Assert::IsTrue (rig.edits.HandleKey (MakeKey ('Z', true)));
        Assert::IsTrue (rig.edits.HandleKey (redo));
        Assert::IsFalse (rig.model.GetEdits().IsEmpty());
    }


    TEST_METHOD (CopyBlock_PutsTheBlockTextOnTheClipboard)
    {
        Rig  rig;



        rig.view.blockText = L"0000: A5";
        rig.edits.CopyBlock();

        Assert::AreEqual (std::wstring (L"0000: A5"), rig.clipboard.placedText);
    }


    TEST_METHOD (ConfirmUnsaved_WithNoEditsCloses)
    {
        Rig  rig;



        Assert::IsTrue (rig.edits.ConfirmUnsaved());
        Assert::IsTrue (rig.dialogs.questions.empty());
    }


    TEST_METHOD (ConfirmUnsaved_CancelKeepsTheEdits)
    {
        Rig  rig;



        rig.EditOneByte();
        rig.dialogs.unsavedAnswer = BlockUnsavedChoice::Cancel;

        Assert::IsFalse (rig.edits.ConfirmUnsaved());
        Assert::AreEqual ((size_t) 1, rig.dialogs.questions.size());
        Assert::IsFalse (rig.model.GetEdits().IsEmpty());
    }


    TEST_METHOD (ConfirmUnsaved_DiscardClosesWithoutSaving)
    {
        Rig  rig;



        rig.EditOneByte();
        rig.dialogs.unsavedAnswer = BlockUnsavedChoice::Discard;

        Assert::IsTrue (rig.edits.ConfirmUnsaved());
        Assert::AreEqual ((Byte) 0, rig.GetFileByte());
    }


    TEST_METHOD (ConfirmUnsaved_SaveClosesOnceTheSaveSucceeds)
    {
        Rig  rig;



        rig.EditOneByte();
        rig.dialogs.unsavedAnswer = BlockUnsavedChoice::Save;

        Assert::IsFalse (rig.edits.ConfirmUnsaved(), L"the window stays open until the save finishes");
        Assert::AreEqual (kValue, rig.GetFileByte());
        Assert::AreEqual (1, rig.frame.closes);
    }


    TEST_METHOD (ConfirmUnsaved_EditsInBOnlyAskOnceAboutB)
    {
        Rig  rig;



        rig.Compare();
        rig.EditB();

        Assert::IsFalse (rig.edits.ConfirmUnsaved());
        Assert::AreEqual ((size_t) 1, rig.dialogs.questions.size());
        Assert::AreEqual (std::wstring (L"There are unsaved changes to 1 block in b.po."), rig.dialogs.questions[0]);
    }


    TEST_METHOD (ConfirmUnsaved_EditsInAOnlyAskOnceAboutA)
    {
        Rig  rig;



        rig.Compare();
        rig.EditOneByte();

        Assert::IsFalse (rig.edits.ConfirmUnsaved());
        Assert::AreEqual ((size_t) 1, rig.dialogs.questions.size());
        Assert::AreEqual (std::wstring (L"There are unsaved changes to 1 block in vol.po."), rig.dialogs.questions[0]);
    }


    TEST_METHOD (ConfirmUnsaved_EditsInBothAskOnceAboutBoth)
    {
        Rig  rig;



        rig.Compare();
        rig.EditOneByte();
        rig.EditB();

        Assert::IsFalse (rig.edits.ConfirmUnsaved());
        Assert::AreEqual ((size_t) 1, rig.dialogs.questions.size());
        Assert::AreEqual (std::wstring (L"There are unsaved changes to 1 block in vol.po.\nThere are unsaved changes to 1 block in b.po."), rig.dialogs.questions[0]);
    }


    TEST_METHOD (ConfirmUnsaved_CloseWhileThePromptIsOpenAsksNothing)
    {
        Rig   rig;
        bool  isInnerClosing = true;



        rig.Compare();
        rig.EditB();
        rig.dialogs.unsavedAnswer = BlockUnsavedChoice::Discard;
        rig.dialogs.onAsk         = [&rig, &isInnerClosing] () { isInnerClosing = rig.edits.ConfirmUnsaved(); };

        Assert::IsTrue  (rig.edits.ConfirmUnsaved(), L"Discard closes the window");
        Assert::IsFalse (isInnerClosing, L"a second close returns false while the prompt is open");
        Assert::AreEqual ((size_t) 1, rig.dialogs.questions.size());
        Assert::IsFalse (rig.edits.IsAsking());
    }


    TEST_METHOD (ConfirmUnsaved_DiscardWithBEditsCloses)
    {
        Rig  rig;



        rig.Compare();
        rig.EditB();
        rig.dialogs.unsavedAnswer = BlockUnsavedChoice::Discard;

        Assert::IsTrue (rig.edits.ConfirmUnsaved());
        Assert::AreEqual ((Byte) 0, rig.GetFileByte ("b.po"));
    }


    TEST_METHOD (ConfirmUnsaved_SaveWritesBToItsFileAndCloses)
    {
        Rig  rig;



        rig.Compare();
        rig.EditOneByte();
        rig.EditB();
        rig.dialogs.unsavedAnswer = BlockUnsavedChoice::Save;

        Assert::IsFalse (rig.edits.ConfirmUnsaved());
        Assert::AreEqual (kValue, rig.GetFileByte());
        Assert::AreNotEqual ((Byte) 0, rig.GetFileByte ("b.po"), L"B's edit is written to b.po");
        Assert::AreEqual (1, rig.frame.closes, L"the window closes once, after both writes");
    }


    //  Two edits in B, then two in A, the first over the same byte as B's
    //  first, then a save of both: Undo goes back through the save as one
    //  step and then each edit, newest first, whichever image it was in, and
    //  Redo comes forward the same way.
    TEST_METHOD (Undo_EditsAndASaveOfBothImagesAreOneOrder)
    {
        Rig                    rig;
        BlockInspectorModel  * b        = nullptr;
        int                    overflow = 0;
        auto                   byteAt   = [&rig] (const char * file, int offset) { return rig.io.files[file][kEdited * kBlockBytes + offset]; };



        rig.Compare();
        b = rig.model.GetOtherModel();

        b->SelectBlock (kEdited);
        rig.model.SelectBlock (kEdited);

        Assert::AreEqual (1, b->Paste (0, L"BB", false, overflow));
        Assert::AreEqual (1, b->Paste (1, L"BB", false, overflow));
        Assert::AreEqual (1, rig.model.Paste (0, L"AA", false, overflow));
        Assert::AreEqual (1, rig.model.Paste (2, L"AA", false, overflow));

        rig.edits.Save();

        Assert::AreEqual ((Byte) 0xAA, byteAt ("vol.po", 0));
        Assert::AreEqual ((Byte) 0xBB, byteAt ("b.po", 1));

        //  The save, both images in one step.
        Assert::IsTrue (rig.edits.IsUndoSave());
        rig.edits.Undo();
        Assert::AreEqual ((Byte) 0, byteAt ("vol.po", 0), L"A's save is undone");
        Assert::AreEqual ((Byte) 0, byteAt ("b.po", 1),   L"and B's, in the same step");

        //  Then the edits, newest first, across both images.
        rig.edits.Undo();
        Assert::IsFalse (rig.model.GetEdits().IsChanged (kEdited, 2), L"A's second edit");
        Assert::IsTrue  (rig.model.GetEdits().IsChanged (kEdited, 0));

        rig.edits.Undo();
        Assert::IsTrue  (rig.model.GetEdits().IsEmpty(), L"A's first edit");
        Assert::IsFalse (b->GetEdits().IsEmpty());

        rig.edits.Undo();
        Assert::IsFalse (b->GetEdits().IsChanged (kEdited, 1), L"B's second edit");

        rig.edits.Undo();
        Assert::IsTrue  (b->GetEdits().IsEmpty(), L"B's first edit");
        Assert::IsFalse (rig.edits.CanUndo(), L"the start of the order");

        //  Redo comes forward through the same steps to the save.
        for (int step = 0; step < 5; step++)
        {
            Assert::IsTrue (rig.edits.CanRedo(), std::format (L"redo step {}", step + 1).c_str());
            rig.edits.Redo();
        }

        Assert::IsFalse  (rig.edits.CanRedo());
        Assert::AreEqual ((Byte) 0xAA, byteAt ("vol.po", 2), L"A's save is written again");
        Assert::AreEqual ((Byte) 0xBB, byteAt ("b.po", 1),   L"and B's");
    }
};
