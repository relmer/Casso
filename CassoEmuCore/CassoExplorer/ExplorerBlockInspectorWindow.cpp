#include "Pch.h"

#include "CassoExplorer/ExplorerBlockInspectorWindow.h"
#include "Ui/DiskInspector/Blocks/BlockInspectorWindow.h"
#include "Ui/DiskInspector/InspectorPlacement.h"
#include "Ui/DiskInspector/IDiskInspectorHost.h"





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerBlockInspectorWindow::ExplorerBlockInspectorWindow
//
////////////////////////////////////////////////////////////////////////////////

ExplorerBlockInspectorWindow::ExplorerBlockInspectorWindow (const std::wstring & path, IDiskFileIo & fileIo, const std::wstring & displayName, IBlockMapCache * maps, IHostDialogs * dialogs) :
    m_path   (path),
    m_fileIo (fileIo),
    m_window (std::make_unique<BlockInspectorWindow>())
{
    m_window->GetFileSession().SetDisplayName (displayName);
    m_window->SetMapCache    (maps);
    m_window->SetHostDialogs (dialogs);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerBlockInspectorWindow::~ExplorerBlockInspectorWindow
//
////////////////////////////////////////////////////////////////////////////////

ExplorerBlockInspectorWindow::~ExplorerBlockInspectorWindow() = default;





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerBlockInspectorWindow::Create
//
//  A file that doesn't open is reported in a message over the Explorer
//  window, and the window set closes the entry.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT ExplorerBlockInspectorWindow::Create (HINSTANCE hInstance, HWND anchor, const DxuiTheme * theme, IDiskInspectorHost * host)
{
    HRESULT       hr    = S_OK;
    HICON         icon  = nullptr;
    std::wstring  error;
    int           shown = 0;



    m_window->SetOnClosed ([host]()
    {
        if (host != nullptr)
        {
            host->OnInspectorClosed();
        }
    });

    if (host != nullptr && host->CanTransferRaw())
    {
        m_window->SetOnTransferRaw ([host] (const InspectorRawTransfer & transfer) { host->TransferRaw (transfer); });
    }

    hr = m_window->Open (hInstance, anchor, theme, m_fileIo, m_path, error);

    if (FAILED (hr))
    {
        shown = DxuiMessageBox (anchor, theme, (error.empty() ? std::wstring (L"The image can't be opened in the block inspector.") : error).c_str(), L"Block inspector", MB_OK | MB_ICONWARNING);
        IGNORE_RETURN_VALUE (shown, 0);
    }

    CHR (hr);

    //  Casso Explorer's icon, in the caption as well as on the taskbar.
    icon = (anchor != nullptr) ? reinterpret_cast<HICON> (SendMessageW (anchor, WM_GETICON, ICON_BIG, 0)) : nullptr;
    m_window->SetAppIcon (icon);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerBlockInspectorWindow::ApplyPrefs
//
//  The placement, which the inspector windows share, where the block
//  fields go, and the layouts on one image and while comparing. The window
//  opens on one image, so it is maximized as that layout has it.
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerBlockInspectorWindow::ApplyPrefs (const DiskInspectorPrefs & prefs, bool isPositioned)
{
    DiskInspectorPrefs  placement = prefs;



    placement.isMaximized = prefs.blockSingle.isMaximized;

    InspectorPlacement::Apply (GetHwnd(), placement, isPositioned);
    m_window->SetFieldsPlace (prefs.blockFields);
    m_window->SetFilesOn     (prefs.isBlockFiles);
    m_window->SetPanes       (prefs.blockSingle, prefs.blockCompare);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerBlockInspectorWindow::GetPrefs
//
//  The window's maximized state is its layout's, so the disk inspector's
//  is left as it was.
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerBlockInspectorWindow::GetPrefs (DiskInspectorPrefs & inOut) const
{
    bool  isMaximized = inOut.isMaximized;



    InspectorPlacement::Get (GetHwnd(), inOut);

    inOut.isMaximized  = isMaximized;
    inOut.blockFields  = m_window->GetFieldsPlace();
    inOut.isBlockFiles = m_window->IsFilesOn();

    m_window->GetPanes (inOut.blockSingle, inOut.blockCompare);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerBlockInspectorWindow::ConfirmExit
//
//  A minimized window with unsaved edits is restored first, so its prompt
//  opens over it.
//
////////////////////////////////////////////////////////////////////////////////

bool ExplorerBlockInspectorWindow::ConfirmExit()
{
    BOOL  isShown = FALSE;



    if (!m_window->HasUnsavedEdits())
    {
        return true;
    }

    if (IsIconic (m_window->GetHwnd()))
    {
        isShown = ShowWindow (m_window->GetHwnd(), SW_RESTORE);
        IGNORE_RETURN_VALUE (isShown, TRUE);
    }

    Front();

    return m_window->ConfirmClose();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerBlockInspectorWindow::Front
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerBlockInspectorWindow::Front()
{
    BOOL  isFront = FALSE;



    m_window->Show (true);
    isFront = SetForegroundWindow (m_window->GetHwnd());
    IGNORE_RETURN_VALUE (isFront, TRUE);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerBlockInspectorWindow::RenderFrame
//
////////////////////////////////////////////////////////////////////////////////

HRESULT ExplorerBlockInspectorWindow::RenderFrame()
{
    m_window->RenderIfChanged();

    return S_OK;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerBlockInspectorWindow::ReloadDisk
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerBlockInspectorWindow::ReloadDisk()
{
    m_window->GetFileSession().Reload();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerBlockInspectorWindow::NoteFileGone
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerBlockInspectorWindow::NoteFileGone()
{
    m_window->GetFileSession().NoteFileGone();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerBlockInspectorWindow::ChangeTheme
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerBlockInspectorWindow::ChangeTheme (const DxuiTheme * theme)
{
    m_window->ChangeTheme (theme);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerBlockInspectorWindow::GetHwnd
//
////////////////////////////////////////////////////////////////////////////////

HWND ExplorerBlockInspectorWindow::GetHwnd() const
{
    return m_window->GetHwnd();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerBlockInspectorWindow::CompareWith
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerBlockInspectorWindow::CompareWith (const std::wstring & pathB)
{
    m_window->GetFileSession().CompareWithFile (pathB);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerBlockInspectorWindow::Close
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerBlockInspectorWindow::Close()
{
    m_window->CloseWindow();
}
