#pragma once

#include "Pch.h"

#include "Devices/Disk/Inspector/Blocks/BlockEditBuffer.h"
#include "Ui/DiskInspector/Blocks/BlockInspectorInterfaces.h"

class BlockInspectorModel;
class IHostClipboard;
struct BlockJobProgress;





////////////////////////////////////////////////////////////////////////////////
//
//  BlockEditController
//
//  Block mode's edits: the edit bar, the keys while editing, copy and
//  paste, and saving the edits, undoing and redoing a save, and saving an
//  edited copy, each on the worker's thread.
//
////////////////////////////////////////////////////////////////////////////////

class BlockEditController : public IBlockEditing, public IBlockEditNote
{
public:
    //  The parts of block mode that the edits call.
    struct Parts
    {
        BlockInspectorModel  & model;
        IBlockJobs           & jobs;
        IBlockView           & view;
        IBlockDialogs        & dialogs;
        IBlockFrame          & frame;
        IBlockFileInfo       & file;
        IBlockFileSession    & session;
        IHostClipboard       & clipboard;
    };

    explicit BlockEditController (const Parts & parts);

    void  ConnectEditControls ();
    void  UpdateEditControls  ();
    void  UndoBlock           ();
    bool  HandleKey           (const DxuiKeyEvent & ev);
    bool  ConfirmUnsaved      ();
    bool  IsAsking            () const { return m_isAsking; }

    //  A line for each image with unsaved edits, or empty when neither has
    //  any.
    std::wstring  BuildUnsavedText () const;

    //  Called once a frame: while comparing, the images are compared again
    //  once the pending edits stop changing.
    void  RecompareAfterEdits (int64_t nowMs);

    void  Save           () override;
    void  SaveEditedCopy () override;
    void  Undo           () override;
    void  Redo           () override;
    void  UndoApplied    () override;
    void  RedoApplied    () override;
    void  Discard        () override;
    void  CopyBlock      () override;
    bool  CanUndo        () const override;
    bool  CanRedo        () const override;
    bool  IsUndoSave     () const override;
    bool  IsRedoSave     () const override;

    void  SetNote (const std::wstring & note) override { m_note = note; }

private:
    using WriteFn = std::function<HRESULT (BlockInspectorModel & model, std::wstring & outError, BlockJobProgress & progress)>;

    //  The next step of the undo order both images share: one image's edit
    //  or save, or a save of both images.
    struct UndoStep
    {
        std::array<BlockInspectorModel *, 2>  models = {};
        bool                                  isSave = false;
    };

    UndoStep  FindUndoStep () const;
    UndoStep  FindRedoStep () const;

    static uint64_t  GetUndoSequence (const BlockInspectorModel & model, bool & outIsSave);
    static uint64_t  GetRedoSequence (const BlockInspectorModel & model, bool & outIsSave);

    void  StartSave           (uint64_t sequence);
    void  SaveToPreservedCopy ();
    void  QueueWrite          (BlockInspectorModel * model, const std::wstring & fileName, const std::wstring & label, const std::wstring & done, WriteFn write);
    void  PasteIntoBlock      ();

    BlockInspectorModel  & GetEditModel     () const;
    std::wstring           GetEditFileName  () const;
    std::wstring           GetFileName      (const BlockInspectorModel & model) const;

    static constexpr int64_t  kRecompareDelayMs = 400;

    Parts            m_parts;
    std::wstring     m_note;                       // the edit controls' note: the last save's result, or why it failed
    bool             m_isCloseAfterSave = false;
    bool             m_isAsking         = false;   // the unsaved prompt is open
    BlockEditBuffer  m_seenA;                  // the pending edits at the last frame, for finding a change
    BlockEditBuffer  m_seenB;
    BlockEditBuffer  m_comparedA;              // and as they were when the images were last compared
    BlockEditBuffer  m_comparedB;
    int64_t          m_changedMs        = 0;   // when the pending edits last changed
};
