#include "Pch.h"

#include "CassoExplorer/Window/Managers/ExplorerUndo.h"
#include "CassoExplorer/Window/ExplorerContext.h"
#include "CassoExplorer/Window/IExplorerWindow.h"
#include "CassoExplorer/CassoExplorerBrowser.h"
#include "CassoExplorer/Window/Managers/ExplorerCommandManager.h"
#include "CassoExplorer/Window/Managers/ExplorerVerbs.h"
#include "CassoExplorer/Window/Managers/ExplorerTransferPrompts.h"
#include "CassoExplorer/Window/Managers/ExplorerFolderSync.h"
#include "CassoExplorer/Window/Managers/ExplorerManifestSync.h"
#include "CassoExplorer/Window/Panes/ExplorerListPane.h"
#include "Core/AppTimerIds.h"
#include "Core/TextEncoding.h"
#include "Seams/IShellItemVerbs.h"





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerUndo::ExplorerUndo
//
////////////////////////////////////////////////////////////////////////////////

ExplorerUndo::ExplorerUndo (ExplorerContext & context)
    : m_context (context)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerUndo::Push
//
//  Kept to a few dozen steps, as an image deletion's copy is a folder on disk.
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerUndo::Push (ExplorerUndoStep step)
{
    static constexpr size_t  s_kMaxSteps = 50;



    m_undo.push_back (std::move (step));

    if (m_undo.size() > s_kMaxSteps)
    {
        std::error_code  ignored;

        if (!m_undo.front().savedDir.empty())
        {
            std::filesystem::remove_all (m_undo.front().savedDir, ignored);
        }

        m_undo.erase (m_undo.begin());
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerUndo::ReplacePathIn
//
//  A moved file goes back under the replacement's extension, since the
//  file there now is the replacement.
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerUndo::ReplacePathIn (std::vector<ExplorerUndoStep> & ioSteps, const std::wstring & from, const std::wstring & to)
{
    std::wstring  extension = std::filesystem::path (to).extension().wstring();



    for (ExplorerUndoStep & step : ioSteps)
    {
        for (size_t i = 0; i < step.paths.size(); i++)
        {
            if (_wcsicmp (step.paths[i].c_str(), from.c_str()) != 0)
            {
                continue;
            }

            step.paths[i] = to;

            if (step.kind == ExplorerUndoStep::Kind::HostMove && i < step.sources.size() && !step.sources[i].empty())
            {
                step.sources[i] = std::filesystem::path (step.sources[i]).replace_extension (extension).wstring();
            }
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerUndo::GetLabel
//
////////////////////////////////////////////////////////////////////////////////

const wchar_t * ExplorerUndo::GetLabel (ExplorerUndoStep::Kind kind)
{
    switch (kind)
    {
        case ExplorerUndoStep::Kind::Recycle:
        case ExplorerUndoStep::Kind::ImageDelete:    return L"&Undo Delete";
        case ExplorerUndoStep::Kind::HostRename:
        case ExplorerUndoStep::Kind::ImageRename:    return L"&Undo Rename";
        case ExplorerUndoStep::Kind::HostNewFolder:
        case ExplorerUndoStep::Kind::ImageNewFolder: return L"&Undo New Folder";
        case ExplorerUndoStep::Kind::HostNewItem:    return L"&Undo New";
        case ExplorerUndoStep::Kind::HostCopy:
        case ExplorerUndoStep::Kind::ImagePut:       return L"&Undo Copy";
        case ExplorerUndoStep::Kind::HostMove:       return L"&Undo Move";
        default:                             return L"&Undo";
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerUndo::UndoLast
//
//  The newest step is taken off and undone by its kind. A step the shell's
//  prompt canceled, or an image deletion not every file of which came back,
//  goes back on, to be undone later.
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerUndo::UndoLast()
{
    HRESULT           hr       = S_OK;
    ExplorerUndoStep  step;
    bool              finished = true;



    if (m_undo.empty())
    {
        MessageBeep (MB_OK);
        return;
    }

    step = std::move (m_undo.back());
    m_undo.pop_back();

    switch (step.kind)
    {
        case ExplorerUndoStep::Kind::Recycle:       hr = UndoRecycle (step);    break;
        case ExplorerUndoStep::Kind::HostRename:    hr = UndoHostRename (step); break;
        case ExplorerUndoStep::Kind::HostNewFolder:
        case ExplorerUndoStep::Kind::HostNewItem:
        case ExplorerUndoStep::Kind::HostCopy:      hr = UndoHostCreate (step); break;
        case ExplorerUndoStep::Kind::HostMove:      hr = UndoHostMove (step);   break;

        default:
            finished = UndoInImage (step);

            if (!finished)
            {
                m_undo.push_back (std::move (step));
            }

            return;
    }

    if (hr == HRESULT_FROM_WIN32 (ERROR_CANCELLED))
    {
        m_undo.push_back (std::move (step));
    }
    else if (FAILED (hr))
    {
        m_context.window.ShowMessage (L"That could not be undone.", MB_ICONWARNING);
    }

    m_context.folderSync.RefreshAfterHostChange();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerUndo::UndoRecycle
//
//  The shell restores the files a moment later, so the folder is listed again
//  on a timer until they appear.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT ExplorerUndo::UndoRecycle (const ExplorerUndoStep & step)
{
    HRESULT  hr = m_context.shellVerbs.RestoreRecycled (m_context.window.GetHwnd(), step.paths);



    m_context.manifestSync.NoteRestores (step.paths);
    m_restoreTicks = kRestoreRetries;
    SetTimer (m_context.window.GetHwnd(), (UINT_PTR) AppTimerId::ExplorerRestore, 1000, nullptr);

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerUndo::UndoHostRename
//
////////////////////////////////////////////////////////////////////////////////

HRESULT ExplorerUndo::UndoHostRename (const ExplorerUndoStep & step)
{
    HRESULT  hr = m_context.shellVerbs.RenameItem (m_context.window.GetHwnd(), step.paths[0], step.oldName);



    if (SUCCEEDED (hr))
    {
        m_context.manifestSync.NoteRename (step.paths[0], step.oldName);
        m_context.actions.GetA2retroNet().NoteMove (step.paths[0], (std::filesystem::path (step.paths[0]).parent_path() / step.oldName).wstring());
    }

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerUndo::UndoHostCreate
//
//  A new folder, a new item or a copy goes to the Recycle Bin with no prompt,
//  as File Explorer's undo of a copy removes it.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT ExplorerUndo::UndoHostCreate (const ExplorerUndoStep & step)
{
    HRESULT  hr = m_context.shellVerbs.RecycleCopies (m_context.window.GetHwnd(), step.paths);



    m_context.manifestSync.NoteDeletes (step.paths);
    RecycleEmptyManifests (step);

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerUndo::UndoHostMove
//
////////////////////////////////////////////////////////////////////////////////

HRESULT ExplorerUndo::UndoHostMove (const ExplorerUndoStep & step)
{
    IShellItemVerbs::PasteResult  moved;
    HRESULT                       hr    = m_context.shellVerbs.MoveItemsTo (m_context.window.GetHwnd(), step.paths, step.sources, moved);



    for (size_t i = 0; SUCCEEDED (hr) && i < step.paths.size() && i < step.sources.size(); i++)
    {
        m_context.actions.GetA2retroNet().NoteMove (step.paths[i], step.sources[i]);
    }

    m_context.manifestSync.NoteTransfers (moved);
    RecycleEmptyManifests (step);

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerUndo::RecycleEmptyManifests
//
//  A manifest that a copy or a move created goes to the Recycle Bin when its
//  undo has removed the last row. A failure is ignored, since the files are
//  back already.
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerUndo::RecycleEmptyManifests (const ExplorerUndoStep & step)
{
    HRESULT                    hr    = S_OK;
    std::vector<std::wstring>  empty = m_context.manifestSync.FindEmptyManifests (step.manifests);



    if (!empty.empty())
    {
        hr = m_context.shellVerbs.RecycleCopies (m_context.window.GetHwnd(), empty);
        IGNORE_RETURN_VALUE (hr, S_OK);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerUndo::UndoInImage
//
//  A rename and a new folder are undone through the selection, so the list
//  goes back to where the step was made, with the entry in it; otherwise the
//  undo would act on whatever is selected. False when the step stays to be
//  undone again: an image deletion whose saved files didn't all go back, as
//  the saved copies are the only ones.
//
////////////////////////////////////////////////////////////////////////////////

bool ExplorerUndo::UndoInImage (const ExplorerUndoStep & step)
{
    std::vector<std::wstring>      saved;
    std::error_code                ignored;
    CassoExplorerActions::Outcome  restored;
    bool                           finished = true;
    bool                           selects  = step.kind == ExplorerUndoStep::Kind::ImageRename || step.kind == ExplorerUndoStep::Kind::ImageNewFolder;



    if (m_context.browser.GetLocation() != step.location)
    {
        m_context.browser.GetNavigator().NavigateToLocation (step.location);
        m_context.listPane.FillList();
    }

    if (m_context.browser.GetLocation() != step.location || (selects && !m_context.listPane.SelectRowNamed (step.newName)))
    {
        m_context.window.ShowMessage (L"That could not be undone.", MB_ICONWARNING);
        return true;
    }

    switch (step.kind)
    {
        case ExplorerUndoStep::Kind::ImageRename:
            m_context.verbs.ReportOutcome (m_context.actions.RenameSelected (step.oldName), L"Undo rename");
            break;

        case ExplorerUndoStep::Kind::ImageNewFolder:
            m_context.verbs.ReportOutcome (m_context.actions.DeleteSelected(), L"Undo new folder");
            break;

        case ExplorerUndoStep::Kind::ImagePut:
            m_context.verbs.ReportOutcome (m_context.actions.DeleteEntries (TextEncoding::WideToNarrow (step.location.path), step.entries), L"Undo copy");
            break;

        default:
            for (const std::filesystem::directory_entry & entry : std::filesystem::directory_iterator (step.savedDir, ignored))
            {
                saved.push_back (entry.path().wstring());
            }

            restored = m_context.actions.PutFiles (saved, m_context.prompts.MakeAddressPrompt());
            m_context.verbs.ReportOutcome (restored, L"Undo delete");
            finished = restored.IsWhole();

            if (finished)
            {
                std::filesystem::remove_all (step.savedDir, ignored);
            }

            break;
    }

    m_context.listPane.FillList();

    return finished;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerUndo::PushPut
//
//  A put or a copy into an image is undone by deleting what it made, in the
//  directory it went into.
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerUndo::PushPut (const CassoExplorerActions::Outcome & outcome, const std::wstring & image, const std::string & inner)
{
    ExplorerUndoStep  step;



    if (outcome.created.empty())
    {
        return;
    }

    step.kind     = ExplorerUndoStep::Kind::ImagePut;
    step.location = inner.empty() ? Location::MakeDiskImage (image) : Location::MakeDiskDirectory (image, inner);
    step.entries  = outcome.created;

    Push (std::move (step));
}
