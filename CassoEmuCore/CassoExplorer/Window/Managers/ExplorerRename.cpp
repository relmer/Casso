#include "Pch.h"

#include "CassoExplorer/Window/Managers/ExplorerRename.h"
#include "CassoExplorer/Window/ExplorerContext.h"
#include "CassoExplorer/Window/IExplorerWindow.h"
#include "CassoExplorer/CassoExplorerBrowser.h"
#include "CassoExplorer/CassoExplorerActions.h"
#include "CassoExplorer/Model/FolderWatchPause.h"
#include "CassoExplorer/Model/SearchQuery.h"
#include "CassoExplorer/Window/Managers/ExplorerCommandManager.h"
#include "CassoExplorer/Window/Managers/ExplorerVerbs.h"
#include "CassoExplorer/Window/Managers/ExplorerUndo.h"
#include "CassoExplorer/Window/Managers/ExplorerFolderSync.h"
#include "CassoExplorer/Window/Managers/ExplorerLayout.h"
#include "CassoExplorer/Window/Managers/ExplorerManifestSync.h"
#include "CassoExplorer/Window/Managers/ExplorerTips.h"
#include "CassoExplorer/Window/Managers/ExplorerPreviewManager.h"
#include "CassoExplorer/Window/Panes/Preview/PreviewDiskThumbnail.h"
#include "CassoExplorer/Window/Panes/ExplorerListPane.h"
#include "CassoExplorer/Window/Panes/ExplorerTreePane.h"
#include "Core/TextEncoding.h"
#include "Seams/IShellItemVerbs.h"
#include "CassoExplorer/Browser/BrowserRowPaths.h"





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerRename::ExplorerRename
//
////////////////////////////////////////////////////////////////////////////////

ExplorerRename::ExplorerRename (ExplorerContext & context)
    : m_context (context)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerRename::Create
//
//  The rename box, an edit box laid over a list row's name or a tree node's
//  label, as Explorer's F2 opens one.
//
//  The rename box, as a child of the window, and the pointer and keys while
//  a rename is open.
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerRename::Create()
{
    m_renameBox = m_context.window.CreateChild<DxuiTextInput>();

    m_context.window.SetMouseHandler     (m_renameBox, [this] (const DxuiMouseEvent & ev) { return HandleRenameMouse (ev); });
    m_context.window.SetCaptureCondition (m_renameBox, [this]() { return IsRenaming(); });

    m_renameBox->SetVisible      (false);
    m_renameBox->SetOverText     (true);
    m_renameBox->SetHwnd         (m_context.window.GetHwnd());
    m_renameBox->SetTextRenderer (m_context.window.GetTextRenderer());
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerRename::HandleRenameMouse
//
//  While a rename is open, the box has the events over it, and moves and
//  releases anywhere; a press or the wheel elsewhere commits the name.
//  Returns whether the event was over the box.
//
////////////////////////////////////////////////////////////////////////////////

bool ExplorerRename::HandleRenameMouse (const DxuiMouseEvent & ev)
{
    bool  over = ExplorerLayout::Contains (m_renameBox->GetBounds(), ev.positionDip);



    if (!IsRenaming())
    {
        return false;
    }

    if (!over && (ev.kind == DxuiMouseEventKind::Down || ev.kind == DxuiMouseEventKind::Wheel))
    {
        EndRename (true);
        return false;
    }

    m_stemSelected = m_stemSelected && ev.kind != DxuiMouseEventKind::Down;

    m_renameBox->OnMouse (ev);
    m_context.window.Invalidate();

    return over && !ev.IsRightRelease();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerRename::HandleRenameKey
//
//  A rename in place has every key: Enter commits the new name, and Escape
//  puts the old one back. Left or Right as the first key after the stem is
//  selected only clears the selection, leaving the caret before the
//  extension, where a name is usually typed.
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerRename::HandleRenameKey (const DxuiKeyEvent & ev)
{
    bool  isFirst = m_stemSelected && ev.kind == DxuiKeyEventKind::Down;



    m_stemSelected = m_stemSelected && !isFirst;

    if (ev.kind == DxuiKeyEventKind::Down)
    {
        m_context.tips.HideHoverTip (ExplorerTips::TipOwner::List);
    }

    if (ev.kind == DxuiKeyEventKind::Down && (ev.vk == VK_RETURN || ev.vk == VK_ESCAPE))
    {
        EndRename (ev.vk == VK_RETURN);
    }
    else if (isFirst && (ev.vk == VK_LEFT || ev.vk == VK_RIGHT) && !ev.shift && !ev.ctrl && !ev.alt)
    {
        m_renameBox->ClearSelection();
    }
    else
    {
        m_renameBox->OnKey (ev);
    }

    m_context.window.Invalidate();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerRename::BeginRename
//
//  Over the name, with the name selected up to its extension, as Explorer
//  selects it; an entry inside an image has no extension to leave out.
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerRename::BeginRename()
{
    RECT          cell = {};
    int           row  = -1;
    std::wstring  name;
    size_t        dot  = std::wstring::npos;
    bool          host = !m_context.browser.IsVolumeLocation();



    //  The focused item, as Explorer renames, even with others selected
    //  around it.
    row = m_context.listPane.GetFocusedRow();

    if (row < 0 || std::find (m_context.browser.GetSelectedRows().begin(), m_context.browser.GetSelectedRows().end(), row) == m_context.browser.GetSelectedRows().end())
    {
        row = m_context.browser.GetSelectedRows().empty() ? -1 : m_context.browser.GetSelectedRows()[0];
    }

    if (row < 0 || row >= (int) m_context.browser.GetRows().size())
    {
        return;
    }

    if (!m_context.listPane.TryGetRenameRect (row, cell))
    {
        return;
    }

    name = m_context.browser.GetRows()[(size_t) row].name;

    //  A shortcut's hidden extension stays out of the box and goes back on
    //  the new name, as in File Explorer.
    m_renameHiddenExtension.clear();

    if (host && !m_context.browser.GetRows()[(size_t) row].label.empty() && name.starts_with (m_context.browser.GetRows()[(size_t) row].label))
    {
        m_renameHiddenExtension = name.substr (m_context.browser.GetRows()[(size_t) row].label.size());
        name                    = m_context.browser.GetRows()[(size_t) row].label;
        host                    = false;   // the whole name is selected
    }

    m_renameBox->SetMaxLength (host ? MAX_PATH : kMaxCatalogName);
    SetHostNameRules          (!m_context.browser.IsVolumeLocation(), cell);
    m_renameBox->SetText      (name);
    m_renameBox->Layout       (cell, m_context.scaler);
    m_renameBox->SetVisible   (true);
    m_renameBox->SetFocused   (true);
    m_renameBox->SelectAll();

    dot            = host ? name.find_last_of (L'.') : std::wstring::npos;
    m_stemSelected = false;

    //  The stem only, so typing keeps the type.
    if (dot != std::wstring::npos && dot > 0 && !m_context.browser.GetRows()[(size_t) row].isDirectory)
    {
        m_renameBox->SetSelection (0, dot);
        m_stemSelected = true;
    }

    m_renameRow = row;
    m_context.window.Invalidate();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerRename::SetHostNameRules
//
//  A file or folder on the host can't take the characters Windows reserves.
//  As in File Explorer, an edit that adds one is undone, and a tip below
//  the box lists them.
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerRename::SetHostNameRules (bool host, const RECT & anchor)
{
    static constexpr const wchar_t *  s_kReserved = L"\\/:*?\"<>|";



    if (!host)
    {
        m_renameBox->SetValidator (nullptr);
        return;
    }

    m_renameBox->SetValidator ([this, anchor] (const std::wstring & text)
    {
        bool  isValid = text.find_first_of (s_kReserved) == std::wstring::npos;



        if (!isValid)
        {
            m_context.tips.ShowNoticeBelow (ExplorerTips::TipOwner::List, anchor,
                                            L"A file name can't contain any of the following characters:\n\\ / : * ? \" < > |");
        }

        return isValid;
    });
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerRename::BeginTreeRename
//
//  Over the node's label, to the tree's edge, with the whole name selected,
//  as File Explorer renames a folder in its navigation pane.
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerRename::BeginTreeRename (const std::wstring & id)
{
    RECT          label = {};
    std::wstring  path;



    if (!m_context.treePane.HasNode (id) || !m_context.browser.TryGetNodePath (id, path))
    {
        return;
    }

    if (IsRenaming())
    {
        EndRename (false);
    }

    if (!m_context.treePane.TryGetRenameRect (id, label))
    {
        return;
    }

    m_renameBox->SetMaxLength (MAX_PATH);
    SetHostNameRules          (true, label);
    m_renameBox->SetText      (std::filesystem::path (path).filename().wstring());
    m_renameBox->Layout       (label, m_context.scaler);
    m_renameBox->SetVisible   (true);
    m_renameBox->SetFocused   (true);
    m_renameBox->SelectAll();

    m_renameTreeId = id;
    m_context.window.Invalidate();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerRename::ResolveTakenName
//
//  When another file in the folder already uses the new name, offer the
//  first free "name (n)" instead, as File Explorer does. Returns false when
//  the rename is canceled. A change of case alone renames the same file.
//
////////////////////////////////////////////////////////////////////////////////

bool ExplorerRename::ResolveTakenName (const std::wstring & path, std::wstring & ioNewName)
{
    std::filesystem::path  source     = path;
    std::filesystem::path  target     = source.parent_path() / ioNewName;
    std::filesystem::path  free;
    std::error_code        ec;
    std::wstring           question;
    bool                   isRenaming = true;



    if (std::filesystem::exists (target, ec) && !std::filesystem::equivalent (source, target, ec))
    {
        for (int n = 2; free.empty() || std::filesystem::exists (free, ec); n++)
        {
            free = source.parent_path() / std::format (L"{} ({}){}", target.stem().wstring(), n, target.extension().wstring());
        }

        question   = std::format (L"Do you want to rename \"{}\" to \"{}\"?\n\nThere is already a file with the same name in this location.",
                                  source.filename().wstring(), free.filename().wstring());
        isRenaming = DxuiMessageBox (m_context.window.GetHwnd(), m_context.theme, question.c_str(), L"Rename File", MB_YESNO | MB_ICONQUESTION, { L"Yes", L"No" }) == IDYES;

        if (isRenaming)
        {
            ioNewName = free.filename().wstring();
        }
    }

    return isRenaming;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerRename::EndRename
//
//  A name left as it was, or emptied, changes nothing. A renamed row is
//  selected under its new name, as File Explorer selects it.
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerRename::EndRename (bool commit)
{
    HRESULT           hr      = S_OK;
    int               row     = m_renameRow;
    std::wstring      newName = m_renameBox->GetText() + ((m_renameRow >= 0) ? m_renameHiddenExtension : std::wstring());
    std::wstring      oldName;
    std::wstring      path;
    std::wstring      treeId  = m_renameTreeId;
    FolderWatchPause  pause;



    m_renameRow = -1;
    m_renameTreeId.clear();
    m_renameBox->SetFocused (false);
    m_renameBox->SetVisible (false);
    m_context.tips.HideHoverTip (ExplorerTips::TipOwner::List);
    m_context.window.Invalidate();

    //  A folder renamed from its node in the tree, as in File Explorer.
    if (!treeId.empty())
    {
        oldName = std::filesystem::path (m_context.browser.TryGetNodePath (treeId, path) ? path : std::wstring()).filename().wstring();

        if (commit && !path.empty() && !newName.empty() && newName != oldName && ResolveTakenName (path, newName))
        {
            pause.Start ({ path });

            hr = m_context.shellVerbs.RenameItem (m_context.window.GetHwnd(), path, newName);

            pause.Stop();

            if (SUCCEEDED (hr))
            {
                m_context.undo.Push (ExplorerUndoStep { ExplorerUndoStep::Kind::HostRename, Location(), { (std::filesystem::path (path).parent_path() / newName).wstring() }, oldName, newName });
                m_context.actions.GetA2retroNet().NoteMove (path, (std::filesystem::path (path).parent_path() / newName).wstring());
            }

            m_context.folderSync.RefreshAfterHostChange();
        }

        return;
    }

    if (!commit || row < 0 || row >= (int) m_context.browser.GetRows().size())
    {
        return;
    }

    oldName = m_context.browser.GetRows()[(size_t) row].name;

    if (newName.empty() || newName == oldName)
    {
        return;
    }

    if (!m_context.browser.IsVolumeLocation())
    {
        if (BrowserRowPaths::TryGetRowPath (m_context.browser.GetRowListing(), row, path) && !ResolveTakenName (path, newName))
        {
            return;
        }

        if (!path.empty())
        {
            pause.Start ({ path });

            hr = m_context.shellVerbs.RenameItem (m_context.window.GetHwnd(), path, newName);

            pause.Stop();

            if (SUCCEEDED (hr))
            {
                m_context.undo.Push (ExplorerUndoStep { ExplorerUndoStep::Kind::HostRename, Location(), { (std::filesystem::path (path).parent_path() / newName).wstring() }, oldName, newName });
                m_context.manifestSync.NoteRename (path, newName);
                m_context.actions.GetA2retroNet().NoteMove (path, (std::filesystem::path (path).parent_path() / newName).wstring());
                m_context.preview.GetThumbnail().MovePath (path, (std::filesystem::path (path).parent_path() / newName).wstring());

                if (m_context.browser.GetImageRecords() != nullptr)
                {
                    m_context.browser.GetImageRecords()->CopyRecord (path, (std::filesystem::path (path).parent_path() / newName).wstring(), true);
                }
            }
        }

        //  A search's row takes the new name at once, since searching again
        //  would find the old one until the index catches up.
        if (SUCCEEDED (hr) && SearchQuery::IsId (m_context.browser.GetLocation().path))
        {
            bool  kept = m_context.browser.RenameSearchRow (row, newName);

            m_context.listPane.FillList();

            if (kept)
            {
                m_context.listPane.SelectRowNamed (newName);
            }

            return;
        }

        m_context.folderSync.RefreshAfterHostChange (SUCCEEDED (hr) ? newName : std::wstring());

        if (SUCCEEDED (hr))
        {
            m_context.listPane.SelectRowNamed (newName);
        }

        return;
    }

    {
        CassoExplorerActions::Outcome  renamed;

        //  The row renamed is the one the box was over, whatever else is
        //  selected.
        m_context.browser.GetSelection().SetSelectedRows ({ row });
        renamed = m_context.actions.RenameSelected (newName);

        if (renamed.Succeeded())
        {
            m_context.undo.Push (ExplorerUndoStep { ExplorerUndoStep::Kind::ImageRename, m_context.browser.GetLocation(), {}, oldName, newName });
        }

        m_context.verbs.ReportOutcome (renamed, L"Rename");
        m_context.listPane.FillList();

        if (renamed.Succeeded())
        {
            m_context.listPane.SelectRowNamed (newName);
        }
    }
}
