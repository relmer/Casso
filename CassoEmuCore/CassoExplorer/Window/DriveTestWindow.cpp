#include "Pch.h"

#include "CassoExplorer/Window/DriveTestWindow.h"
#include "CassoExplorer/Model/TreeModel.h"
#include "CassoExplorer/Window/ExplorerContext.h"
#include "Core/TextEncoding.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestWindow::DriveTestWindow
//
////////////////////////////////////////////////////////////////////////////////

DriveTestWindow::DriveTestWindow (ExplorerContext & context, const std::string & link)
    : m_context (context),
      m_link    (link),
      m_page    (context, m_host)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestWindow::~DriveTestWindow
//
//  The backend is torn down first, so no paint or message is sent to the
//  page while it is destroyed.
//
////////////////////////////////////////////////////////////////////////////////

DriveTestWindow::~DriveTestWindow()
{
    DestroyBackend();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestWindow::Open
//
////////////////////////////////////////////////////////////////////////////////

std::unique_ptr<DriveTestWindow> DriveTestWindow::Open (ExplorerContext & context, HWND owner, const std::string & link)
{
    HRESULT                           hr     = S_OK;
    std::unique_ptr<DriveTestWindow>  window = std::make_unique<DriveTestWindow> (context, link);
    DxuiWindow::CreateParams          params;



    params.title                    = L"Drive test - " + TextEncoding::NarrowToWide (link);
    params.hInstance                = (owner != nullptr) ? (HINSTANCE) GetWindowLongPtrW (owner, GWLP_HINSTANCE) : GetModuleHandleW (nullptr);
    params.ownerHwnd                = owner;
    params.initialSizeDip           = { kWidthDip, kHeightDip };
    params.minSizeDip               = { kWidthDip / 2, kHeightDip / 2 };
    params.resizable                = true;
    params.insetContentBelowCaption = true;
    params.placement                = DxuiWindowPlacement::CenteredOnOwner;

    hr = window->Create (params);
    CHRA (hr);

    window->SetTheme (context.theme);

Error:
    return SUCCEEDED (hr) ? std::move (window) : nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestWindow::OnCreate
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestWindow::OnCreate()
{
    m_page.Create();
    m_page.Update (TreeModel::MakeLinkId (TextEncoding::NarrowToWide (m_link)), true);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestWindow::ShowFor
//
//  The drive map is read again, so the picker lists a drive added since the
//  window last appeared.
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestWindow::ShowFor (int drive)
{
    m_page.Update (TreeModel::MakeLinkId (TextEncoding::NarrowToWide (m_link)), true);

    if (drive > 0)
    {
        m_page.SelectDrive (drive);
    }

    Show (true);
    SetForegroundWindow (GetHwnd());

    if (!m_page.HasFocus())
    {
        m_page.HandleFocusEntered (true);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestWindow::Layout
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestWindow::Layout (const RECT & boundsPx, const DxuiDpiScaler & scaler)
{
    DxuiWindow::Layout (boundsPx, scaler);
    m_page.Layout (boundsPx);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestWindow::OnKey
//
//  The page takes its keys first. Tab past the last control starts again at
//  the first, and Shift+Tab before the first at the last.
//
////////////////////////////////////////////////////////////////////////////////

bool DriveTestWindow::OnKey (const DxuiKeyEvent & ev)
{
    bool  isDown = ev.kind == DxuiKeyEventKind::Down;



    if (isDown && ev.vk == VK_ESCAPE)
    {
        Hide();
        return true;
    }

    if (isDown && ev.vk == VK_TAB && !ev.ctrl && !ev.alt)
    {
        if (!m_page.HandleTabKey (ev))
        {
            m_page.HandleFocusEntered (!ev.shift);
        }

        return true;
    }

    return m_page.HandleKey (ev) || DxuiWindow::OnKey (ev);
}
