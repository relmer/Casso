#include "Pch.h"

#include "CassoExplorer/Window/Managers/ExplorerClipboard.h"
#include "CassoExplorer/Window/Managers/ExplorerBusyWork.h"
#include "CassoExplorer/Window/ExplorerContext.h"
#include "CassoExplorer/Window/IExplorerWindow.h"
#include "CassoExplorer/CassoExplorerBrowser.h"
#include "CassoExplorer/CassoExplorerDragOut.h"
#include "CassoExplorer/Model/HostFileNaming.h"
#include "CassoExplorer/Window/Managers/ExplorerCommandManager.h"
#include "CassoExplorer/Window/Managers/ExplorerManifestSync.h"
#include "CassoExplorer/Window/Managers/ExplorerVerbs.h"
#include "CassoExplorer/Window/Managers/ExplorerDragDrop.h"
#include "CassoExplorer/Window/Managers/ExplorerFolderSync.h"
#include "CassoExplorer/Window/Managers/ExplorerTransferPrompts.h"
#include "CassoExplorer/Window/Managers/ExplorerUndo.h"
#include "CassoExplorer/Window/Panes/ExplorerListPane.h"
#include "Core/AppMessages.h"
#include "Core/TextEncoding.h"
#include "Seams/IShellItemVerbs.h"
#include "CassoExplorer/Browser/BrowserRowPaths.h"





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerClipboard::ExplorerClipboard
//
////////////////////////////////////////////////////////////////////////////////

ExplorerClipboard::ExplorerClipboard (ExplorerContext & context)
    : m_context (context)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerClipboard::GetPasteFolder
//
//  A single folder row takes the paste; otherwise the folder being shown.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring ExplorerClipboard::GetPasteFolder() const
{
    Location  location;



    if (m_context.browser.GetSelectedRows().size() == 1
     && BrowserRowPaths::TryGetRowLocation (m_context.browser.GetRowListing(), m_context.browser.GetSelectedRows()[0], location)
     && location.kind == Location::Kind::HostFolder)
    {
        return location.path;
    }

    return m_context.browser.GetLocation().path;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerClipboard::CopyEntriesToClipboard
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerClipboard::CopyEntriesToClipboard (HostFileNaming::Style style, bool raw)
{
    std::wstring  failure;
    HRESULT       hr      = CassoExplorerDragOut::CopyToClipboard (m_context.browser, style, failure, false, nullptr, raw);



    //  A file that could not be read has a message with the file's name, as
    //  has one left out of the copy; for any other failure, as the clipboard
    //  in use, the text comes from its code.
    if (!failure.empty())
    {
        m_context.window.ShowMessage (failure.ends_with (L'.') ? failure : failure + L".", MB_ICONWARNING);
    }
    else if (FAILED (hr))
    {
        m_context.window.ShowMessage (L"The files could not be copied: " + CassoExplorerDragOut::DescribeCopyFailure (hr), MB_ICONWARNING);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerClipboard::CutEntriesToClipboard
//
//  What is deleted is read now, while the entries are on display: the
//  paste may come after the window has moved elsewhere.
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerClipboard::CutEntriesToClipboard (HostFileNaming::Style style)
{
    std::wstring            failure;
    HRESULT                 hr      = S_OK;
    CutSource               cut;
    std::vector<FileEntry>  entries;
    HWND                    hwnd    = m_context.window.GetHwnd();



    if (m_context.browser.IsAppleDriveLocation())
    {
        cut.onDrive = true;

        if (!m_context.actions.GetAppleDrive().TryPlanDeletion ({}, cut.drive))
        {
            return;
        }
    }
    else
    {
        cut.image = TextEncoding::WideToNarrow (m_context.browser.GetLocation().path);
        m_context.browser.GetSelection().GetSelectedEntries (entries);

        for (const FileEntry & entry : entries)
        {
            cut.catalogPaths.push_back (BrowserRowPaths::GetEntryPath (m_context.browser.GetLocation(), entry));
        }
    }

    hr = CassoExplorerDragOut::CopyToClipboard (m_context.browser, style, failure, true, [hwnd]()
    {
        BOOL  posted = PostMessageW (hwnd, (UINT) AppMessage::ExplorerCutPasted, 0, 0);

        IGNORE_RETURN_VALUE (posted, TRUE);
    });

    if (FAILED (hr))
    {
        m_context.window.ShowMessage ((failure.empty() ? L"The files could not be cut: " + CassoExplorerDragOut::DescribeCopyFailure (hr) : failure + L"."), MB_ICONWARNING);
        return;
    }

    cut.valid = true;
    m_cut     = std::move (cut);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerClipboard::FinishCut
//
//  The cut entries deleted, now that a target has pasted them. A drive's
//  deletions go over the link and are reported as they finish.
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerClipboard::FinishCut()
{
    CassoExplorerActions::Outcome  outcome;
    CutSource                      cut     = std::move (m_cut);



    m_cut = CutSource();

    if (!cut.valid)
    {
        return;
    }

    outcome = cut.onDrive ? m_context.actions.GetAppleDrive().RunDeletion (cut.drive)
                          : ExplorerBusyWork::Run (m_context, L"Deleting files", [&] () { return m_context.actions.DeleteEntries (cut.image, cut.catalogPaths); });

    m_context.verbs.ReportOutcome (outcome, L"Move");
    m_context.folderSync.RefreshAfterHostChange();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerClipboard::CopySelectedPaths
//
//  Each path in quotes on its own line, as Explorer's Copy as path gives them.
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerClipboard::CopySelectedPaths()
{
    std::wstring  text;
    std::wstring  path;



    for (int row : m_context.browser.GetSelectedRows())
    {
        if (!BrowserRowPaths::TryGetRowPath (m_context.browser.GetRowListing(), row, path))
        {
            continue;
        }

        if (!text.empty())
        {
            text += L"\r\n";
        }

        text += L"\"" + path + L"\"";
    }

    if (!text.empty())
    {
        DxuiClipboard::SetText (m_context.window.GetHwnd(), text);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerClipboard::PasteHere
//
//  The clipboard's files into the folder, with an undo that takes back what
//  the paste made: a copy goes to the Recycle Bin, a move goes back.
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerClipboard::PasteHere (const std::wstring & folder)
{
    std::unique_ptr<PendingPaste>  pending = std::make_unique<PendingPaste>();
    ComPtr<IDataObject>            data;
    HRESULT                        hr      = OleGetClipboard (&data);
    HWND                           hwnd    = m_context.window.GetHwnd();
    IShellItemVerbs              & verbs   = m_context.shellVerbs;
    std::vector<std::wstring>      sources;



    pending->folder = folder;

    //  An image's or a linked Apple's files are written here rather than by
    //  the folder's drop target, whose name clash prompt has no Keep both and
    //  gives the files a folder they never came from.
    if (SUCCEEDED (hr) && ActionsCopy::IsCassoCopy (data.Get()))
    {
        CassoExplorerActions::Outcome  outcome = m_context.actions.PasteVirtualFiles (data.Get(), folder, m_context.prompts.MakeCollisionPrompt(), pending->pasted.created);

        m_context.verbs.ReportOutcome (outcome, L"Copy");
        pending->pasted.sources.assign (pending->pasted.created.size(), std::wstring());

        //  A cut's files are deleted where they were, now they are here.
        ReportPasted (data.Get(), outcome);

        pending->hr = hr;
        FinishPaste (std::move (pending));
        return;
    }

    if (SUCCEEDED (hr) && IsCut (data.Get()))
    {
        hr = DxuiDragDropTarget::ExtractHDropPaths (data.Get(), sources);
        IGNORE_RETURN_VALUE (hr, S_OK);

        pending->pause.Start (sources);
    }

    //  The shell's copy blocks its thread until the last byte is written,
    //  which from a slow memory card takes minutes, so it runs on a separate
    //  thread. The shell's progress dialog is accurate only with an owner,
    //  and an owner on another thread would block this window's input, so
    //  the owner is a hidden window of the copy's thread over this window.
    std::thread ([hwnd, &verbs, pending = std::move (pending)] () mutable
    {
        HRESULT  hrOle  = OleInitialize (nullptr);
        BOOL     posted = FALSE;
        RECT     area   = {};
        HWND     owner  = nullptr;

        GetWindowRect (hwnd, &area);
        owner = CreateWindowExW (WS_EX_TOOLWINDOW, L"STATIC", L"", WS_POPUP, area.left, area.top, area.right - area.left, area.bottom - area.top, nullptr, nullptr, nullptr, nullptr);

        pending->hr = verbs.PasteInto (owner != nullptr ? owner : hwnd, pending->folder, pending->pasted);

        if (owner != nullptr)
        {
            DestroyWindow (owner);
        }

        if (SUCCEEDED (hrOle))
        {
            OleUninitialize();
        }

        posted = PostMessageW (hwnd, (UINT) AppMessage::ExplorerPasteDone, 0, (LPARAM) pending.get());

        if (posted)
        {
            pending.release();
        }
    }).detach();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerClipboard::FinishPaste
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerClipboard::FinishPaste (std::unique_ptr<PendingPaste> pending)
{
    const std::wstring            & folder   = pending->folder;
    IShellItemVerbs::PasteResult  & pasted   = pending->pasted;
    IShellItemVerbs::PasteResult    undoable = pasted;
    HRESULT                         hr       = pending->hr;
    std::vector<std::wstring>       manifests;



    //  After a paste that failed or was canceled, the cut files remain cut,
    //  as in File Explorer. Any error is in the shell's dialog.
    if (SUCCEEDED (hr))
    {
        m_context.listPane.ClearCutPaths();
    }

    //  A file cut from an A2Pico card is a drive's image there no longer.
    for (size_t i = 0; pasted.moved && i < pasted.sources.size() && i < pasted.created.size(); i++)
    {
        m_context.actions.GetA2retroNet().NoteMove (pasted.sources[i], pasted.created[i]);
    }

    //  A large image's record follows it, so the copy isn't read again.
    for (size_t i = 0; m_context.browser.GetImageRecords() != nullptr && i < pasted.sources.size() && i < pasted.created.size(); i++)
    {
        if (!pasted.sources[i].empty())
        {
            m_context.browser.GetImageRecords()->CopyRecord (pasted.sources[i], pasted.created[i], pasted.moved);
        }
    }

    //  An image pasted onto an A2Pico card is set as a drive once Windows
    //  has written it.
    m_context.actions.GetA2retroNet().ExpectArrivals (pasted.created);

    //  After a paste that was canceled, for the files it had finished.
    manifests = m_context.manifestSync.NoteTransfers (undoable);

    if (!undoable.created.empty())
    {
        ExplorerUndoStep  step;

        step.kind      = undoable.moved ? ExplorerUndoStep::Kind::HostMove : ExplorerUndoStep::Kind::HostCopy;
        step.paths     = undoable.created;
        step.sources   = undoable.sources;
        step.manifests = std::move (manifests);

        m_context.undo.Push (std::move (step));
    }

    //  What was pasted is selected once it is listed, as in File Explorer.
    if (!pasted.created.empty())
    {
        std::vector<std::wstring>  names;

        for (const std::wstring & path : pasted.created)
        {
            names.push_back (std::filesystem::path (path).filename().wstring());
        }

        m_context.listPane.SelectWhenListed (folder, std::move (names));
    }

    m_context.folderSync.RefreshAfterHostChange();
    m_context.folderSync.RefreshTreeFolder (folder);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerClipboard::PasteIntoVolume
//
//  The clipboard's files into the disk image or the linked Apple's drive
//  open in the list, by the rules a drop there follows: another image's
//  entries are copied byte for byte, and host files go in by Put's rules.
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerClipboard::PasteIntoVolume()
{
    HRESULT                        hr         = S_OK;
    ComPtr<IDataObject>            data;
    ExplorerDragDrop::DropSource   source;
    Location                       location   = m_context.browser.GetLocation();
    VolumeKind                     targetKind = VolumeKind::Unknown;
    std::string                    inner;
    VolumeListing                  listing;
    CassoExplorerActions::Outcome  outcome;



    hr = OleGetClipboard (&data);

    if (FAILED (hr) || !m_context.dragDrop.ReadDropSource (data.Get(), source))
    {
        return;
    }

    //  Files with no path, as a ZIP member copied in File Explorer, are
    //  written to a temporary folder first, as a drop writes them.
    m_context.dragDrop.RemoveVirtualFiles();

    if (source.isVirtual && !m_context.dragDrop.WriteVirtualFiles (data.Get(), source))
    {
        return;
    }

    if (m_context.browser.IsAppleDriveLocation())
    {
        outcome = source.fromImage ? m_context.actions.GetAppleDrive().CopyEntriesToAppleDrive (source.image, source.kind, source.catalogPaths)
                                   : m_context.actions.PutFiles (source.hostPaths, m_context.prompts.MakeAddressPrompt());

        m_context.verbs.ReportOutcome (outcome, L"Put");
        ReportPasted (data.Get(), outcome);
        m_context.dragDrop.RemoveVirtualFiles();
        return;
    }

    inner = (location.kind == Location::Kind::DiskDirectory) ? location.innerPath : std::string();

    if (!m_context.browser.GetOperations().List (TextEncoding::WideToNarrow (location.path), inner, listing, targetKind).Succeeded())
    {
        m_context.window.ShowMessage (L"The disk image could not be read.", MB_ICONWARNING);
        m_context.dragDrop.RemoveVirtualFiles();
        return;
    }

    outcome = ExplorerBusyWork::Run (m_context, L"Copying files", [&] ()
    {
        return source.fromImage ? m_context.actions.CopyEntriesInto (source.image, source.kind, source.catalogPaths, location.path, targetKind, inner)
                                : m_context.actions.PutInto (location.path, targetKind, inner, source.hostPaths, m_context.prompts.MakeAddressPrompt());
    });

    m_context.undo.PushPut (outcome, location.path, inner);
    m_context.verbs.ReportOutcome (outcome, L"Put");

    //  Pasted back where it was cut from, nothing moved.
    if (!(source.fromImage && _wcsicmp (TextEncoding::NarrowToWide (source.image).c_str(), location.path.c_str()) == 0 && IsCutFrom (inner)))
    {
        ReportPasted (data.Get(), outcome);
    }

    m_context.dragDrop.RemoveVirtualFiles();
    m_context.folderSync.RefreshAfterHostChange();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerClipboard::IsCut
//
//  Whether the clipboard's items were cut, to be moved by a paste.
//
////////////////////////////////////////////////////////////////////////////////

bool ExplorerClipboard::IsCut (IDataObject * data)
{
    HRESULT    hr        = S_OK;
    FORMATETC  preferred = { (CLIPFORMAT) RegisterClipboardFormatW (CFSTR_PREFERREDDROPEFFECT), nullptr, DVASPECT_CONTENT, -1, TYMED_HGLOBAL };
    STGMEDIUM  medium    = {};
    DWORD      effect    = DROPEFFECT_NONE;
    DWORD    * locked    = nullptr;



    hr = data->GetData (&preferred, &medium);

    if (SUCCEEDED (hr))
    {
        locked = (DWORD *) GlobalLock (medium.hGlobal);

        if (locked != nullptr)
        {
            effect = *locked;
            GlobalUnlock (medium.hGlobal);
        }

        ReleaseStgMedium (&medium);
    }

    return effect == DROPEFFECT_MOVE;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerClipboard::ReportPasted
//
//  As File Explorer reports a paste of a cut, so the source deletes what it
//  cut: only when every file landed whole.
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerClipboard::ReportPasted (IDataObject * data, const CassoExplorerActions::Outcome & outcome)
{
    HRESULT    hr     = S_OK;
    FORMATETC  pasted = { (CLIPFORMAT) RegisterClipboardFormatW (CFSTR_PASTESUCCEEDED), nullptr, DVASPECT_CONTENT, -1, TYMED_HGLOBAL };
    STGMEDIUM  medium = {};
    DWORD    * locked = nullptr;



    if (data == nullptr || !outcome.IsWhole() || outcome.written == 0 || !IsCut (data))
    {
        return;
    }

    medium.tymed   = TYMED_HGLOBAL;
    medium.hGlobal = GlobalAlloc (GMEM_MOVEABLE, sizeof (DWORD));

    if (medium.hGlobal == nullptr)
    {
        return;
    }

    locked = (DWORD *) GlobalLock (medium.hGlobal);

    if (locked != nullptr)
    {
        *locked = DROPEFFECT_MOVE;
        GlobalUnlock (medium.hGlobal);
    }

    hr = data->SetData (&pasted, &medium, TRUE);

    if (FAILED (hr))
    {
        ReleaseStgMedium (&medium);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerClipboard::IsCutFrom
//
//  Whether the last cut's entries came from the image directory `inner`.
//
////////////////////////////////////////////////////////////////////////////////

bool ExplorerClipboard::IsCutFrom (const std::string & inner) const
{
    if (!m_cut.valid || m_cut.onDrive || m_cut.catalogPaths.empty())
    {
        return false;
    }

    const std::string &  first = m_cut.catalogPaths[0];
    size_t               slash = first.find_last_of ('/');

    return ((slash == std::string::npos) ? std::string() : first.substr (0, slash)) == inner;
}
