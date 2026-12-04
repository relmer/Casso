#include "Pch.h"

#include "Core/TextEncoding.h"
#include "Devices/Disk/Inspector/Blocks/BlockInspectorModel.h"
#include "Devices/Disk/Inspector/InspectorClipboard.h"
#include "Devices/Disk/PreservedCopy.h"
#include "Seams/IHostClipboard.h"
#include "Seams/IHostDialogs.h"
#include "Ui/DiskInspector/Blocks/BlockEditController.h"
#include "Ui/DiskInspector/Blocks/BlockHeaderText.h"
#include "Ui/DiskInspector/Blocks/BlockHeaderView.h"
#include "Ui/DiskInspector/Blocks/BlockHexView.h"
#include "Ui/DiskInspector/Blocks/BlockInspectorState.h"
#include "Ui/DiskInspector/InspectorText.h"





////////////////////////////////////////////////////////////////////////////////
//
//  BlockEditController::BlockEditController
//
////////////////////////////////////////////////////////////////////////////////

BlockEditController::BlockEditController (const Parts & parts) :
    m_parts (parts)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockEditController::ConnectEditControls
//
//  The block pane's edit buttons: Edit and Done, and Undo block changes.
//  Saving and discarding every edit are in the File and Edit menus.
//
////////////////////////////////////////////////////////////////////////////////

void BlockEditController::ConnectEditControls()
{
    BlockHeaderView  & header = m_parts.view.GetHeader();



    header.SetOnEdit ([this] () { if (!m_parts.jobs.IsBusy()) { m_parts.view.SetEditing (!m_parts.view.IsEditing()); } });
    header.SetOnUndo ([this] () { UndoBlock(); });
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockEditController::GetEditModel
//
//  The image the edit commands act on: B's while comparing, once B's view
//  was clicked or typed in last, and A's otherwise.
//
////////////////////////////////////////////////////////////////////////////////

BlockInspectorModel & BlockEditController::GetEditModel() const
{
    BlockInspectorModel  * other = m_parts.model.GetOtherModel();



    return (m_parts.view.IsEditingB() && other != nullptr) ? *other : m_parts.model;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockEditController::RecompareAfterEdits
//
//  While comparing, the images are compared again once either image's
//  pending edits have stayed the same for kRecompareDelayMs, so the map,
//  the Differences list and the counts follow the edits. Each keystroke
//  restarts the delay, so no comparison runs while the user types.
//
////////////////////////////////////////////////////////////////////////////////

void BlockEditController::RecompareAfterEdits (int64_t nowMs)
{
    BlockInspectorModel  * model  = &m_parts.model;
    BlockInspectorModel  * other  = m_parts.model.GetOtherModel();
    bool                   isSeen = false;



    if (!m_parts.model.IsOpen() || other == nullptr)
    {
        m_comparedA = BlockEditBuffer();
        m_comparedB = BlockEditBuffer();
        m_seenA     = BlockEditBuffer();
        m_seenB     = BlockEditBuffer();
        return;
    }

    isSeen = m_parts.model.GetEdits().HasSameChanges (m_seenA) && other->GetEdits().HasSameChanges (m_seenB);

    if (!isSeen)
    {
        m_seenA     = m_parts.model.GetEdits();
        m_seenB     = other->GetEdits();
        m_changedMs = nowMs;
    }

    if ((m_seenA.HasSameChanges (m_comparedA) && m_seenB.HasSameChanges (m_comparedB)) || nowMs - m_changedMs < kRecompareDelayMs || m_parts.jobs.IsBusy())
    {
        return;
    }

    m_comparedA = m_seenA;
    m_comparedB = m_seenB;

    m_parts.jobs.QueueJob ({ L"", false,
                             [model] (BlockJobProgress & progress)
                             {
                                 HRESULT  hr = model->Recompare (&progress);

                                 IGNORE_RETURN_VALUE (hr, S_OK);
                             },
                             [this] () { m_parts.view.Refresh(); } });
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockEditController::UndoBlock
//
//  The current block's pending edits are dropped.
//
////////////////////////////////////////////////////////////////////////////////

void BlockEditController::UndoBlock()
{
    if (!m_parts.jobs.IsBusy() && m_parts.model.IsOpen())
    {
        GetEditModel().DiscardBlock (m_parts.model.GetBlock());
        m_parts.view.Refresh();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockEditController::UpdateEditControls
//
//  The edit controls from the pending edits, once a frame: Undo block
//  changes counts the edited image's changes.
//
////////////////////////////////////////////////////////////////////////////////

void BlockEditController::UpdateEditControls()
{
    BlockEditState  state = BlockInspectorState::BuildEditState (m_parts.model, m_parts.jobs.IsBusy(), m_parts.view.IsEditing(), m_note);
    uint32_t        block = m_parts.model.IsOpen() ? m_parts.model.GetBlock() : 0;



    if (&GetEditModel() != &m_parts.model)
    {
        state.blockBytes = 0;

        for (int offset = 0; offset < (int) BlockEditBuffer::kBlockBytes; offset++)
        {
            state.blockBytes += GetEditModel().GetEdits().IsChanged (block, offset) ? 1 : 0;
        }

        state.canUndo = state.canEdit && state.blockBytes > 0;
    }

    m_parts.view.SetEditState (state);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockEditController::HandleKey
//
//  While editing in the hex view: Ctrl+Z and Ctrl+Y for the pending edits,
//  Ctrl+V to paste, and Escape to stop editing, as the Sector data tab has.
//
////////////////////////////////////////////////////////////////////////////////

bool BlockEditController::HandleKey (const DxuiKeyEvent & ev)
{
    bool  isHandled = true;



    if (ev.ctrl && !ev.alt && !ev.shift && ev.vk == 'Z')
    {
        Undo();
    }
    else if (ev.ctrl && !ev.alt && (ev.vk == 'Y' || (ev.shift && ev.vk == 'Z')))
    {
        Redo();
    }
    else if (ev.ctrl && !ev.alt && ev.vk == 'V')
    {
        PasteIntoBlock();
    }
    else if (!ev.ctrl && !ev.alt && ev.vk == VK_ESCAPE)
    {
        m_parts.view.SetEditing (false);
    }
    else
    {
        isHandled = false;
    }

    return isHandled;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockEditController::ConfirmUnsaved
//
//  With unsaved changes in A, B or both, one prompt offers Save, Discard
//  or Cancel. True when the window closes now; after Save, it closes once
//  both images are saved. A close that arrives while the prompt is open
//  returns false without a second prompt.
//
////////////////////////////////////////////////////////////////////////////////

bool BlockEditController::ConfirmUnsaved()
{
    std::wstring        text;
    BlockUnsavedChoice  choice = BlockUnsavedChoice::Cancel;



    if (m_isAsking)
    {
        return false;
    }

    text = BuildUnsavedText();

    if (text.empty())
    {
        return true;
    }

    m_isAsking = true;
    choice     = m_parts.dialogs.AskUnsaved (text);
    m_isAsking = false;

    if (choice == BlockUnsavedChoice::Save)
    {
        m_isCloseAfterSave = true;
        Save();
    }

    return choice == BlockUnsavedChoice::Discard;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockEditController::BuildUnsavedText
//
//  A line for each image with unsaved edits, or empty when neither has any.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring BlockEditController::BuildUnsavedText() const
{
    BlockInspectorModel  * other   = m_parts.model.IsOpen() ? m_parts.model.GetOtherModel() : nullptr;
    size_t                 blocksA = m_parts.model.IsOpen() ? m_parts.model.GetEdits().GetChangedBlocks().size() : 0;
    size_t                 blocksB = other != nullptr ? other->GetEdits().GetChangedBlocks().size() : 0;
    std::wstring           text;



    if (blocksA > 0)
    {
        text = InspectorText::FormatUnsavedChanges ((int) blocksA, L"block", L"blocks", m_parts.file.GetFileName());
    }

    if (blocksB > 0)
    {
        text += (text.empty() ? L"" : L"\n") + InspectorText::FormatUnsavedChanges ((int) blocksB, L"block", L"blocks", BlockHeaderText::GetSideNames (m_parts.model).b);
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockEditController::Save
//
//  The unsaved changes are counted in the status bar and marked in the
//  title, so a save writes them without a question. While comparing, B's
//  changes are saved to B's file. The two saves have one number in the
//  undo order, so Undo puts both back in one step.
//
////////////////////////////////////////////////////////////////////////////////

void BlockEditController::Save()
{
    BlockInspectorModel  * other    = m_parts.model.GetOtherModel();
    uint64_t               sequence = BlockEditBuffer::TakeSequence();



    if (m_parts.jobs.IsBusy() || !m_parts.model.IsOpen())
    {
        return;
    }

    if (!m_parts.model.GetEdits().IsEmpty())
    {
        StartSave (sequence);
    }

    if (other != nullptr && !other->GetEdits().IsEmpty())
    {
        QueueWrite (other, BlockHeaderText::GetSideNames (m_parts.model).b, L"Saving the edits", L"Saved to", [sequence] (BlockInspectorModel & model, std::wstring & outError, BlockJobProgress & progress)
                    { return model.ApplyEdits (outError, &progress, sequence); });
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockEditController::StartSave
//
//  When an image file changed outside Casso after it was opened, the edits
//  go to a preserved copy beside it, as the disk inspector saves them, and
//  the file is left as it is.
//
////////////////////////////////////////////////////////////////////////////////

void BlockEditController::StartSave (uint64_t sequence)
{
    if (!m_parts.file.IsOnCard() && !m_parts.model.GetFile().IsFileUnchanged())
    {
        SaveToPreservedCopy();
        return;
    }

    QueueWrite (&m_parts.model, m_parts.file.GetFileName(), L"Saving the edits", L"Saved to", [sequence] (BlockInspectorModel & model, std::wstring & outError, BlockJobProgress & progress)
                { return model.ApplyEdits (outError, &progress, sequence); });
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockEditController::SaveToPreservedCopy
//
//  A copy of the file as it is now, with the edited blocks written into it.
//  The edits are then saved, so the window reads the changed file again.
//
////////////////////////////////////////////////////////////////////////////////

void BlockEditController::SaveToPreservedCopy()
{
    auto                   result = std::make_shared<BlockJobResult>();
    BlockInspectorModel  * model  = &m_parts.model;
    IDiskFileIo          * fileIo = &m_parts.file.GetFileIo();
    fs::path               image  = m_parts.file.GetPath();
    std::string            stamp  = PreservedCopy::MakeStamp (time (nullptr));
    fs::path               target;
    fs::path               candidate;
    std::error_code        error;



    for (int attempt = 0; attempt < PreservedCopy::kMaxAttempts && target.empty(); attempt++)
    {
        candidate = TextEncoding::Utf8ToWide (PreservedCopy::MakePath (TextEncoding::WideToUtf8 (image.wstring()), stamp, attempt));
        target    = fs::exists (candidate, error) ? fs::path() : candidate;
    }

    if (target.empty())
    {
        m_isCloseAfterSave = false;
        m_note             = L"Not saved: the file changed outside Casso, and a preserved copy can't be named.";
        m_parts.view.Refresh();
        return;
    }

    m_note = L"Saving...";
    m_parts.view.SetEditing (false);

    m_parts.jobs.QueueJob ({ L"Saving a preserved copy", false,
                             [result, model, fileIo, image, target] (BlockJobProgress & progress)
                             {
                                 (void) progress;

                                 if (!CopyFileW (image.c_str(), target.c_str(), TRUE))
                                 {
                                     result->hr = HRESULT_FROM_WIN32 (GetLastError());
                                     return;
                                 }

                                 result->hr = model->WriteEditsTo (*fileIo, TextEncoding::WideToUtf8 (target.wstring()), result->message);
                             },
                             [this, result, target] ()
                             {
                                 BlockInspectorModel  * other     = m_parts.model.GetOtherModel();
                                 bool                   isSaved   = SUCCEEDED (result->hr);
                                 bool                   isClosing = m_isCloseAfterSave && isSaved && (other == nullptr || other->GetEdits().IsEmpty());

                                 m_isCloseAfterSave = m_isCloseAfterSave && isSaved && !isClosing;
                                 m_note             = isSaved ? L"Saved to a preserved copy, since the file changed outside Casso: " + target.filename().wstring()
                                                              : L"Not saved: the copy could not be written to " + target.filename().wstring();

                                 if (SUCCEEDED (result->hr))
                                 {
                                     m_parts.model.ClearEdits();
                                     m_parts.session.Reload();
                                 }

                                 m_parts.view.Refresh();

                                 if (!isSaved)
                                 {
                                     m_parts.dialogs.ShowError (m_note);
                                 }

                                 if (isClosing)
                                 {
                                     m_parts.frame.CloseWindow();
                                 }
                             } });
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockEditController::Undo
//
//  Undoes the newest step of the undo order both images share, in or out
//  of editing: an unsaved edit in whichever image it was made, or a save,
//  which puts back the blocks it wrote and makes its edits unsaved again.
//  A save of both images is one step.
//
////////////////////////////////////////////////////////////////////////////////

void BlockEditController::Undo()
{
    UndoStep  step   = FindUndoStep();
    uint32_t  block  = 0;
    int       offset = 0;



    if (m_parts.jobs.IsBusy() || step.models[0] == nullptr)
    {
        return;
    }

    m_note.clear();

    if (step.isSave)
    {
        for (BlockInspectorModel * model : step.models)
        {
            if (model != nullptr)
            {
                QueueWrite (model, GetFileName (*model), L"Undoing the last save", L"Undid the save to", [] (BlockInspectorModel & written, std::wstring & outError, BlockJobProgress & progress)
                            { return written.UndoApplied (outError, &progress); });
            }
        }

        return;
    }

    if (step.models[0]->GetEdits().GetUndoAt (block, offset) && step.models[0]->Undo())
    {
        m_parts.view.ShowBlockByte (block, offset);
    }

    m_parts.view.Refresh();
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockEditController::Redo
//
//  Redoes the oldest undone step of the shared undo order: an edit, or a
//  save, written again.
//
////////////////////////////////////////////////////////////////////////////////

void BlockEditController::Redo()
{
    UndoStep  step   = FindRedoStep();
    uint32_t  block  = 0;
    int       offset = 0;



    if (m_parts.jobs.IsBusy() || step.models[0] == nullptr)
    {
        return;
    }

    m_note.clear();

    if (step.isSave)
    {
        for (BlockInspectorModel * model : step.models)
        {
            if (model != nullptr)
            {
                QueueWrite (model, GetFileName (*model), L"Saving the edits", L"Saved to", [] (BlockInspectorModel & written, std::wstring & outError, BlockJobProgress & progress)
                            { return written.RedoApplied (outError, &progress); });
            }
        }

        return;
    }

    if (step.models[0]->GetEdits().GetRedoAt (block, offset) && step.models[0]->Redo())
    {
        m_parts.view.ShowBlockByte (block, offset);
    }

    m_parts.view.Refresh();
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockEditController::UndoApplied
//
//  The menu's Undo save runs the same step as Undo, whose next step is a
//  save whenever neither image has an unsaved edit to undo.
//
////////////////////////////////////////////////////////////////////////////////

void BlockEditController::UndoApplied()
{
    Undo();
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockEditController::RedoApplied
//
////////////////////////////////////////////////////////////////////////////////

void BlockEditController::RedoApplied()
{
    Redo();
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockEditController::GetUndoSequence
//
//  An image's next step to undo: its newest unsaved edit, or with none,
//  its last save. 0 for neither.
//
////////////////////////////////////////////////////////////////////////////////

uint64_t BlockEditController::GetUndoSequence (const BlockInspectorModel & model, bool & outIsSave)
{
    outIsSave = !model.GetEdits().CanUndo();

    return outIsSave ? model.GetUndoAppliedSequence() : model.GetEdits().GetUndoSequence();
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockEditController::GetRedoSequence
//
////////////////////////////////////////////////////////////////////////////////

uint64_t BlockEditController::GetRedoSequence (const BlockInspectorModel & model, bool & outIsSave)
{
    outIsSave = !model.GetEdits().CanRedo();

    return outIsSave ? model.GetRedoAppliedSequence() : model.GetEdits().GetRedoSequence();
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockEditController::FindUndoStep
//
//  The image whose next step to undo is newest, or both images for a save
//  of both, which has one number.
//
////////////////////////////////////////////////////////////////////////////////

BlockEditController::UndoStep BlockEditController::FindUndoStep() const
{
    UndoStep                                 step;
    std::array<BlockInspectorModel *, 2>     models  = { &m_parts.model, m_parts.model.GetOtherModel() };
    std::array<uint64_t, 2>                  numbers = {};
    std::array<bool, 2>                      isSave  = {};
    uint64_t                                 newest  = 0;
    size_t                                   found   = 0;



    for (size_t i = 0; i < models.size(); i++)
    {
        numbers[i] = models[i] != nullptr ? GetUndoSequence (*models[i], isSave[i]) : 0;
        newest     = std::max (newest, numbers[i]);
    }

    for (size_t i = 0; newest != 0 && i < models.size(); i++)
    {
        if (numbers[i] == newest && found < step.models.size())
        {
            step.models[found++] = models[i];
            step.isSave          = isSave[i];
        }
    }

    return step;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockEditController::FindRedoStep
//
//  The image whose next step to redo is oldest, or both images for a save
//  of both. A step to redo is stale once a newer step was taken in either
//  image, as a new step empties the redo of a single undo order.
//
////////////////////////////////////////////////////////////////////////////////

BlockEditController::UndoStep BlockEditController::FindRedoStep() const
{
    UndoStep                                 step;
    std::array<BlockInspectorModel *, 2>     models  = { &m_parts.model, m_parts.model.GetOtherModel() };
    std::array<uint64_t, 2>                  numbers = {};
    std::array<bool, 2>                      isSave  = {};
    bool                                     ignored = false;
    uint64_t                                 done    = 0;
    uint64_t                                 oldest  = UINT64_MAX;
    size_t                                   found   = 0;



    for (size_t i = 0; i < models.size(); i++)
    {
        done       = std::max (done, models[i] != nullptr ? GetUndoSequence (*models[i], ignored) : 0);
        numbers[i] = models[i] != nullptr ? GetRedoSequence (*models[i], isSave[i]) : 0;
    }

    for (size_t i = 0; i < models.size(); i++)
    {
        if (numbers[i] > done)
        {
            oldest = std::min (oldest, numbers[i]);
        }
    }

    for (size_t i = 0; oldest != UINT64_MAX && i < models.size(); i++)
    {
        if (numbers[i] == oldest)
        {
            step.models[found++] = models[i];
            step.isSave          = isSave[i];
        }
    }

    return step;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockEditController::CanUndo
//
////////////////////////////////////////////////////////////////////////////////

bool BlockEditController::CanUndo() const
{
    return FindUndoStep().models[0] != nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockEditController::CanRedo
//
////////////////////////////////////////////////////////////////////////////////

bool BlockEditController::CanRedo() const
{
    return FindRedoStep().models[0] != nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockEditController::IsUndoSave
//
////////////////////////////////////////////////////////////////////////////////

bool BlockEditController::IsUndoSave() const
{
    UndoStep  step = FindUndoStep();



    return step.models[0] != nullptr && step.isSave;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockEditController::IsRedoSave
//
////////////////////////////////////////////////////////////////////////////////

bool BlockEditController::IsRedoSave() const
{
    UndoStep  step = FindRedoStep();



    return step.models[0] != nullptr && step.isSave;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockEditController::GetFileName
//
//  A's file name, or B's while comparing.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring BlockEditController::GetFileName (const BlockInspectorModel & model) const
{
    return (&model == &m_parts.model) ? m_parts.file.GetFileName() : BlockHeaderText::GetSideNames (m_parts.model).b;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockEditController::GetEditFileName
//
////////////////////////////////////////////////////////////////////////////////

std::wstring BlockEditController::GetEditFileName() const
{
    BlockInspectorModel  & model = GetEditModel();



    return (&model == &m_parts.model) ? m_parts.file.GetFileName() : BlockHeaderText::GetSideNames (m_parts.model).b;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockEditController::QueueWrite
//
//  A save, undo or redo of `model`, A's or B's, on the worker's thread. Its
//  result goes in the edit controls' note, as "Saved to" the file. A save
//  chosen when closing the window closes it once the save succeeds. A's
//  write compares the images again itself.
//
////////////////////////////////////////////////////////////////////////////////

void BlockEditController::QueueWrite (BlockInspectorModel * model, const std::wstring & fileName, const std::wstring & label, const std::wstring & done, WriteFn write)
{
    auto  result = std::make_shared<BlockJobResult>();
    bool  isA    = model == &m_parts.model;



    m_note.clear();
    m_parts.view.SetEditing (false);

    m_parts.jobs.QueueJob ({ label, false,
                             [result, model, write] (BlockJobProgress & progress) { result->hr = write (*model, result->message, progress); },
                             [this, result, done, fileName, isA] ()
                             {
                                 bool  isSaved   = SUCCEEDED (result->hr);
                                 bool  isClosing = m_isCloseAfterSave && isSaved && !m_parts.model.HasUnsavedEdits();

                                 //  A close after Save waits for the other image's write.
                                 m_isCloseAfterSave = m_isCloseAfterSave && isSaved && !isClosing;
                                 m_note             = isSaved ? done + L" " + fileName
                                                              : L"The edits to " + fileName + L" weren't saved." + (result->message.empty() ? std::wstring() : L" " + result->message);

                                 if (isA && m_parts.model.GetOtherModel() != nullptr)
                                 {
                                     m_comparedA = m_parts.model.GetEdits();
                                     m_comparedB = m_parts.model.GetOtherModel()->GetEdits();
                                 }

                                 m_parts.view.Refresh();

                                 if (!isSaved)
                                 {
                                     m_parts.dialogs.ShowError (m_note);
                                 }

                                 if (isClosing)
                                 {
                                     m_parts.frame.CloseWindow();
                                 }
                             } });
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockEditController::SaveEditedCopy
//
//  The image with the pending edits saved to a new file the user chooses,
//  never the image's file. The pending edits stay pending, and the image's
//  file is left as it was.
//
////////////////////////////////////////////////////////////////////////////////

void BlockEditController::SaveEditedCopy()
{
    auto                   result    = std::make_shared<BlockJobResult>();
    BlockInspectorModel  * model     = &m_parts.model;
    IDiskFileIo          * fileIo    = &m_parts.file.GetFileIo();
    fs::path               image     = m_parts.file.GetPath();
    std::wstring           extension = image.has_extension() ? image.extension().wstring().substr (1) : std::wstring (L"po");
    FileDialogSpec         spec;
    fs::path               target;
    bool                   isPicked  = false;
    bool                   isTaken   = true;
    std::error_code        error;
    HRESULT                hr        = S_OK;



    BAIL_OUT_IF (m_parts.jobs.IsBusy() || !m_parts.model.IsOpen() || m_parts.model.GetEdits().IsEmpty() || m_parts.file.IsOnCard(), S_OK);

    spec.filters          = { { L"Disk images", L"*." + extension } };
    spec.defaultExtension = extension;
    spec.defaultFileName  = image.stem().wstring() + L" edited." + extension;
    spec.initialFolder    = image.parent_path();

    //  The Save dialog opens again until the file isn't the image's.
    while (isTaken)
    {
        hr = m_parts.dialogs.GetHostDialogs().PickFileToSave (m_parts.dialogs.GetDialogOwner(), spec, target, isPicked);
        CHR (hr);
        BAIL_OUT_IF (!isPicked, S_OK);

        isTaken = fs::equivalent (target, image, error) || _wcsicmp (fs::absolute (target, error).wstring().c_str(), fs::absolute (image, error).wstring().c_str()) == 0;

        if (isTaken)
        {
            m_parts.dialogs.ShowWarning (L"That file is the image this window opened. Choose another file for the copy.");
        }
    }

    m_note = L"Preparing the copy...";

    m_parts.jobs.QueueJob ({ L"Saving the edited copy", false,
                             [result, model, fileIo, image, target] (BlockJobProgress & progress)
                             {
                                 (void) progress;

                                 if (!CopyFileW (image.c_str(), target.c_str(), FALSE))
                                 {
                                     result->hr = HRESULT_FROM_WIN32 (GetLastError());
                                     return;
                                 }

                                 result->hr = model->WriteEditsTo (*fileIo, TextEncoding::WideToUtf8 (target.wstring()), result->message);
                             },
                             [this, result, target] ()
                             {
                                 m_note = SUCCEEDED (result->hr) ? L"Saved a copy with the pending edits to " + target.filename().wstring()
                                                                 : L"Not saved: the copy could not be written to " + target.filename().wstring();
                                 m_parts.view.Refresh();

                                 if (FAILED (result->hr))
                                 {
                                     m_parts.dialogs.ShowError (m_note);
                                 }
                             } });

Error:
    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockEditController::Discard
//
////////////////////////////////////////////////////////////////////////////////

void BlockEditController::Discard()
{
    if (!m_parts.jobs.IsBusy() && m_parts.model.IsOpen())
    {
        m_parts.model.DiscardEdits();

        if (m_parts.model.GetOtherModel() != nullptr)
        {
            m_parts.model.GetOtherModel()->DiscardEdits();
        }

        m_parts.view.Refresh();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockEditController::CopyBlock
//
////////////////////////////////////////////////////////////////////////////////

void BlockEditController::CopyBlock()
{
    std::wstring  text = m_parts.jobs.IsBusy() ? std::wstring() : m_parts.view.BuildBlockText();



    if (!text.empty())
    {
        (void) m_parts.clipboard.SetText (m_parts.dialogs.GetDialogOwner(), text);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockEditController::PasteIntoBlock
//
//  Ctrl+V while editing: the clipboard's hex digits, or its text in the
//  text column, over the block from the caret of the view the keys are in,
//  into that view's image, as the sector editor pastes. Only the current
//  block is pasted into.
//
////////////////////////////////////////////////////////////////////////////////

void BlockEditController::PasteIntoBlock()
{
    BlockHexView         * hex      = m_parts.view.GetEditHexView();
    BlockInspectorModel  & model    = GetEditModel();
    bool                   isText   = hex != nullptr && hex->GetActiveColumn() == DxuiHexView::Column::Text;
    std::wstring           text;
    vector<Byte>           values;
    uint32_t               block    = 0;
    int                    offset   = 0;
    int                    overflow = 0;
    int                    written  = 0;



    if (hex == nullptr || m_parts.jobs.IsBusy() || !model.IsOpen() || !m_parts.model.IsLoaded (m_parts.model.GetBlock()) || !m_parts.view.TryGetCaretByte (block, offset) ||
        block != m_parts.model.GetBlock() || !m_parts.clipboard.GetText (m_parts.dialogs.GetDialogOwner(), text))
    {
        return;
    }

    if (&model != &m_parts.model)
    {
        model.ReplaceBlock (block);
    }

    written = model.Paste (offset, text, isText, overflow);
    m_note  = (written == 0) ? (isText ? std::wstring (L"Nothing to paste: the clipboard has no printable text") : InspectorClipboard::GetHexPasteNote (InspectorClipboard::ParseHex (text, values)))
            : (overflow > 0) ? InspectorText::FormatCount (overflow, L"byte", L"bytes") + L" did not fit before the end of the block"
                             : std::wstring();

    hex->GetHostEdit().ResetNibble();
    m_parts.view.Refresh();
}
