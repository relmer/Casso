#include "Pch.h"
#include "CassoExplorer/Picker/FileMaskSet.h"
#include "CassoExplorer/Browser/BrowserRowPaths.h"

#include "CassoExplorer/CassoExplorerBrowser.h"
#include "CassoExplorer/Picker/PickerRequest.h"
#include "CassoExplorer/Window/ExplorerContext.h"
#include "CassoExplorer/Window/IExplorerWindow.h"
#include "CassoExplorer/Window/Managers/ExplorerCommandManager.h"
#include "CassoExplorer/Window/Managers/ExplorerImageTools.h"
#include "CassoExplorer/Window/Managers/ExplorerPickerMode.h"
#include "CassoExplorer/Window/Panes/ExplorerListPane.h"
#include "CassoExplorer/Window/Panes/ExplorerPickerBar.h"





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerPickerMode::ExplorerPickerMode
//
////////////////////////////////////////////////////////////////////////////////

ExplorerPickerMode::ExplorerPickerMode (ExplorerContext & context)
    : m_context (context)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerPickerMode::Start
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerPickerMode::Start()
{
    if (!m_context.IsPicker())
    {
        return;
    }

    m_scope = PickerScope (*m_context.app.picker);

    m_context.browser.SetRowScope ([this] (const CatalogRow & row) { return m_scope.Passes (row); });
    m_context.browser.SetMountedImages (m_context.app.picker->mounted);
    m_context.browser.SetStockDisks (m_context.app.picker->stockDisks);
    m_context.browser.GetTreeModel().SetStockDisksShown (!m_context.app.picker->stockDisks.empty());
    m_context.browser.SetDemoDisks (m_context.app.picker->demoDisks);
    m_context.browser.GetTreeModel().SetDemoDisksShown (!m_context.app.picker->demoDisks.empty());
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerPickerMode::TryGetRowFile
//
//  A file row of a folder on the disk, or of the Casso node's list, the
//  stock disks' list or the demo disks' list, where each row has its
//  file's path. A row inside a
//  disk image is no file to pick.
//
////////////////////////////////////////////////////////////////////////////////

bool ExplorerPickerMode::TryGetRowFile (int row, std::wstring & outPath) const
{
    const std::vector<CatalogRow> &  rows     = m_context.browser.GetRows();
    Location                         location = m_context.browser.GetLocation();
    bool                             inFolder = location.kind == Location::Kind::HostFolder && !location.path.empty();
    bool                             inCasso  = location.kind == Location::Kind::Root && (location.path == TreeModel::kCassoRootId || location.path == TreeModel::kStockDisksId || location.path == TreeModel::kDemoDisksId);



    outPath.clear();

    if (row < 0 || (size_t) row >= rows.size() || rows[(size_t) row].isDirectory || !(inFolder || inCasso))
    {
        return false;
    }

    outPath = !rows[(size_t) row].hostPath.empty() ? rows[(size_t) row].hostPath
            : inFolder                             ? BrowserRowPaths::JoinPath (location.path, rows[(size_t) row].name)
                                                   : std::wstring();

    return !outPath.empty();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerPickerMode::TryGetSelectedFile
//
////////////////////////////////////////////////////////////////////////////////

bool ExplorerPickerMode::TryGetSelectedFile (std::wstring & outPath) const
{
    const std::vector<int> &  selected = m_context.browser.GetSelectedRows();



    outPath.clear();

    return m_context.IsPicker() && selected.size() == 1 && TryGetRowFile (selected[0], outPath);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerPickerMode::CanConfirm
//
////////////////////////////////////////////////////////////////////////////////

bool ExplorerPickerMode::CanConfirm() const
{
    std::wstring  path;



    if (m_context.IsPicker() && m_context.app.picker->IsSave())
    {
        return TryGetSavePath (path);
    }

    return TryGetSelectedFile (path);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerPickerMode::TryGetSavePath
//
////////////////////////////////////////////////////////////////////////////////

bool ExplorerPickerMode::TryGetSavePath (std::wstring & outPath) const
{
    return m_context.IsPicker()
        && TryMakeSavePath (*m_context.app.picker, m_scope.GetActiveFilter(), m_context.browser.GetLocation(), m_context.pickerBar.GetNameText(), outPath);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerPickerMode::TryMakeSavePath
//
//  The path a save form returns: the name typed, in the folder listed. A
//  name typed without an extension gets the request's default extension,
//  or else the active filter entry's first one. False for an empty name, a
//  name with a character a file name can't have, and a list that is no
//  folder, such as the Casso node's.
//
////////////////////////////////////////////////////////////////////////////////

bool ExplorerPickerMode::TryMakeSavePath (const PickerRequest & request, size_t activeFilter, const Location & location, const std::wstring & typedName, std::wstring & outPath)
{
    static constexpr const wchar_t *  kInvalid = L"\\/:*?\"<>|";



    size_t        first     = typedName.find_first_not_of (L" \t");
    size_t        last      = typedName.find_last_not_of (L" \t.");
    std::wstring  name      = (first == std::wstring::npos || last == std::wstring::npos) ? std::wstring() : typedName.substr (first, last - first + 1);
    std::wstring  extension = request.defaultExtension;



    outPath.clear();

    if (name.empty() || name.find_first_of (kInvalid) != std::wstring::npos || location.kind != Location::Kind::HostFolder || location.path.empty())
    {
        return false;
    }

    if (extension.empty() && activeFilter < request.filters.size())
    {
        extension = FileMaskSet (request.filters[activeFilter].pattern).GetFirstExtension();
    }

    if (!extension.empty() && std::filesystem::path (name).extension().empty())
    {
        name += L"." + extension;
    }

    outPath = BrowserRowPaths::JoinPath (location.path, name);

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerPickerMode::Confirm
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerPickerMode::Confirm()
{
    const std::vector<int> &  selected = m_context.browser.GetSelectedRows();
    std::wstring              path;



    //  A save form returns the path typed. With askToReplace, a file already
    //  there is replaced only on a yes.
    if (m_context.IsPicker() && m_context.app.picker->IsSave())
    {
        bool  isTaken = TryGetSavePath (path) && m_context.app.fs != nullptr && m_context.app.fs->Exists (path);

        if (!path.empty() && (!isTaken || !m_context.app.picker->askToReplace || AskToReplace (path)))
        {
            ConfirmPath (path);
        }

        return;
    }

    if (!TryGetSelectedFile (path))
    {
        return;
    }

    //  A stock disk not yet on the disk is downloaded first. A download
    //  that fails is reported, and the picker stays open.
    if (IsStockDiskToFetch (selected[0]) && !FetchStockDisk (path))
    {
        return;
    }

    ConfirmPath (path);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerPickerMode::FetchStockDisk
//
//  The download blocks, under the wait cursor.
//
////////////////////////////////////////////////////////////////////////////////

bool ExplorerPickerMode::FetchStockDisk (const std::wstring & path)
{
    const PickerRequest *  request   = m_context.app.picker;
    std::wstring           error;
    bool                   isFetched = false;
    HCURSOR                previous  = nullptr;



    if (!request->onFetchStock)
    {
        return false;
    }

    previous  = SetCursor (LoadCursorW (nullptr, IDC_WAIT));
    isFetched = request->onFetchStock (path, error);
    SetCursor (previous);

    if (!isFetched)
    {
        m_context.window.ShowMessage (error.empty() ? std::wstring (L"The stock disk could not be downloaded.") : error, MB_ICONWARNING);
    }

    return isFetched;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerPickerMode::Skip
//
//  The request's skip button: confirmed, with no path.
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerPickerMode::Skip()
{
    if (!m_context.IsPicker() || m_context.app.picker->skipLabel.empty())
    {
        return;
    }

    if (m_context.app.outcome != nullptr)
    {
        m_context.app.outcome->isConfirmed = true;
        m_context.app.outcome->path.clear();
    }

    m_context.window.CloseWindow();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerPickerMode::AskToReplace
//
////////////////////////////////////////////////////////////////////////////////

bool ExplorerPickerMode::AskToReplace (const std::wstring & path)
{
    std::wstring  text = std::format (L"{} already exists. Replace it?", std::filesystem::path (path).filename().wstring());



    if (m_askToReplace)
    {
        return m_askToReplace (path);
    }

    return DxuiMessageBox (m_context.window.GetHwnd(), m_context.theme, text.c_str(), L"Confirm save", MB_YESNO | MB_DEFBUTTON2, { L"Replace", L"Cancel" }) == IDYES;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerPickerMode::IsStockDiskToFetch
//
////////////////////////////////////////////////////////////////////////////////

bool ExplorerPickerMode::IsStockDiskToFetch (int row) const
{
    const std::vector<CatalogRow> &  rows = m_context.browser.GetRows();



    return row >= 0 && (size_t) row < rows.size() && rows[(size_t) row].isStockDisk && !rows[(size_t) row].stockDownloaded;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerPickerMode::ConfirmPath
//
//  A drive's picker stays open when the request does not take the image.
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerPickerMode::ConfirmPath (const std::wstring & path)
{
    const PickerRequest *  request = m_context.app.picker;
    bool                   isTaken = true;



    if (request->form == PickerForm::DriveWindow && request->onConfirm)
    {
        isTaken = request->onConfirm (path);
    }

    if (!isTaken)
    {
        return;
    }

    if (m_context.app.outcome != nullptr)
    {
        m_context.app.outcome->isConfirmed = true;
        m_context.app.outcome->verified    = m_context.pickerBar.IsVerifyChecked();
        m_context.app.outcome->option      = m_context.pickerBar.GetOption();
        m_context.app.outcome->path        = path;
    }

    m_context.window.CloseWindow();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerPickerMode::CreateNew
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerPickerMode::CreateNew()
{
    const PickerRequest *  request   = m_context.app.picker;
    std::wstring           path;
    bool                   isCreated = false;



    if (!CanCreateNew())
    {
        return;
    }

    isCreated = request->onCreateNew ? request->onCreateNew (path) : m_context.imageTools.CreateDiskForPicker (path);

    if (isCreated && !path.empty())
    {
        ConfirmPath (path);
    }
    else if (isCreated)
    {
        //  The caller's flow inserted what it created.
        if (m_context.app.outcome != nullptr)
        {
            m_context.app.outcome->isConfirmed = true;
            m_context.app.outcome->verified    = m_context.pickerBar.IsVerifyChecked();
            m_context.app.outcome->option      = m_context.pickerBar.GetOption();
        }

        m_context.window.CloseWindow();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerPickerMode::CanCreateNew
//
//  A drive's picker creates what the drive takes: a disk through the New
//  disk image dialog, or what the request's create flow makes.
//
////////////////////////////////////////////////////////////////////////////////

bool ExplorerPickerMode::CanCreateNew() const
{
    const PickerRequest *  request = m_context.app.picker;



    if (request == nullptr || request->form != PickerForm::DriveWindow)
    {
        return false;
    }

    return request->onCreateNew || (request->IsForDrive() && request->receivingDrive->kind != ReceivingDriveKind::Recorder);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerPickerMode::Cancel
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerPickerMode::Cancel()
{
    if (m_context.IsPicker())
    {
        m_context.window.CloseWindow();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerPickerMode::HandleActivateRow
//
//  The row is selected by the click or the key that opened it.
//
////////////////////////////////////////////////////////////////////////////////

bool ExplorerPickerMode::HandleActivateRow (int row)
{
    std::wstring  path;



    if (!m_context.IsPicker() || !TryGetRowFile (row, path))
    {
        //  A file inside a disk image isn't opened from a picker either.
        return m_context.IsPicker() && m_context.browser.IsImageLocation();
    }

    m_context.browser.GetSelection().SetSelectedRows ({ row });

    //  In a save form the opened file's name is the name saved under.
    if (m_context.app.picker->IsSave())
    {
        m_context.pickerBar.SetNameText (std::filesystem::path (path).filename().wstring());
    }

    Confirm();

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerPickerMode::HandleKey
//
////////////////////////////////////////////////////////////////////////////////

bool ExplorerPickerMode::HandleKey (const DxuiKeyEvent & ev)
{
    bool  isEscape = m_context.IsPicker() && ev.kind == DxuiKeyEventKind::Down && ev.vk == VK_ESCAPE && !ev.ctrl && !ev.alt && !ev.shift;



    if (isEscape)
    {
        Cancel();
    }

    return isEscape;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerPickerMode::SetActiveFilter
//
//  The folder is listed again, by the new entry's masks.
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerPickerMode::SetActiveFilter (size_t index)
{
    HRESULT  hr = S_OK;



    if (!m_context.IsPicker() || index == m_scope.GetActiveFilter() || index >= m_scope.GetFilterCount())
    {
        return;
    }

    m_scope.SetActiveFilter (index);

    //  A save form's name takes the new type's extension.
    if (m_context.app.picker->IsSave() && m_context.pickerBar.HasNameBox())
    {
        std::vector<FileMaskSet>  all;



        for (const FileDialogFilter & filter : m_context.app.picker->filters)
        {
            all.emplace_back (filter.pattern);
        }

        m_context.pickerBar.SetNameText (FileMaskSet::ApplyToName (m_context.pickerBar.GetNameText(), all[index], all));
    }

    hr = m_context.browser.Refresh();
    IGNORE_RETURN_VALUE (hr, S_OK);

    m_context.listPane.FillList();
    m_context.pickerBar.Update();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerPickerMode::GetConfirmLabel
//
////////////////////////////////////////////////////////////////////////////////

std::wstring ExplorerPickerMode::GetConfirmLabel() const
{
    const PickerRequest *  request = m_context.app.picker;



    if (request == nullptr)
    {
        return std::wstring();
    }

    if (!request->confirmLabel.empty())
    {
        return request->confirmLabel;
    }

    return request->IsSave() ? L"Save" : (request->form == PickerForm::DriveWindow) ? L"Insert" : L"Open";
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerPickerMode::GetFilterLabel
//
//  An entry's label with its masks, as the Windows dialogs list them. A label
//  that already ends in a parenthesized list of masks is used as written.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring ExplorerPickerMode::GetFilterLabel (size_t index) const
{
    const PickerRequest *  request = m_context.app.picker;



    if (request == nullptr || index >= request->filters.size())
    {
        return std::wstring();
    }

    const FileDialogFilter &  filter = request->filters[index];

    if (filter.name.ends_with (L")") && filter.name.find (L"(*") != std::wstring::npos)
    {
        return filter.name;
    }

    return std::format (L"{} ({})", filter.name, filter.pattern);
}
