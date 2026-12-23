#include "Pch.h"

#include "Shell/StateSaveProgress.h"
#include "Ui/Debugger/ReplayProgressDialog.h"
#include "Ui/StateSaveProgressDialog.h"





////////////////////////////////////////////////////////////////////////////////
//
//  StateSaveProgressDialog::GetText
//
////////////////////////////////////////////////////////////////////////////////

std::wstring StateSaveProgressDialog::GetText (float fraction)
{
    static constexpr float  kPercent = 100.0f;



    return std::format (L"Saving the machine's state: {}%", std::lround (std::clamp (fraction, 0.0f, 1.0f) * kPercent));
}





////////////////////////////////////////////////////////////////////////////////
//
//  StateSaveProgressDialog::OnCreate
//
////////////////////////////////////////////////////////////////////////////////

void StateSaveProgressDialog::OnCreate()
{
    m_panel = CreateDialogContent<ReplayProgressPanel>();
    AddDialogButton (L"Hide", IDCANCEL);

    SetDialogTickIntervalMs (kTickMs);
    Refresh();
}





////////////////////////////////////////////////////////////////////////////////
//
//  StateSaveProgressDialog::OnDialogTick
//
////////////////////////////////////////////////////////////////////////////////

void StateSaveProgressDialog::OnDialogTick()
{
    if (!m_progress->IsSaving() || m_progress->GetSaveId() != m_saveId)
    {
        EndDialog (IDOK);
        return;
    }

    Refresh();
}





////////////////////////////////////////////////////////////////////////////////
//
//  StateSaveProgressDialog::Refresh
//
////////////////////////////////////////////////////////////////////////////////

void StateSaveProgressDialog::Refresh()
{
    float  fraction = m_progress->GetFraction();



    m_panel->SetProgress (GetText (fraction), fraction);
    Invalidate();
}





////////////////////////////////////////////////////////////////////////////////
//
//  StateSaveProgressDialog::GetCenteredRect
//
//  The dialog's rectangle on screen, centered on the window. A minimized window
//  is placed where it would be restored.
//
////////////////////////////////////////////////////////////////////////////////

RECT StateSaveProgressDialog::GetCenteredRect (HWND window)
{
    WINDOWPLACEMENT  placement = { sizeof (WINDOWPLACEMENT) };
    DxuiDpiScaler    scaler;
    RECT             bounds    = {};
    LONG             width     = 0;
    LONG             height    = 0;



    scaler.SetDpi (GetDpiForWindow (window));

    width  = scaler.ToPx (kWidthDip);
    height = scaler.ToPx (kHeightDip);

    if (IsIconic (window) && GetWindowPlacement (window, &placement))
    {
        bounds = placement.rcNormalPosition;
    }
    else
    {
        GetWindowRect (window, &bounds);
    }

    bounds.left   = (bounds.left + bounds.right  - width)  / 2;
    bounds.top    = (bounds.top  + bounds.bottom - height) / 2;
    bounds.right  = bounds.left + width;
    bounds.bottom = bounds.top  + height;

    return bounds;
}





////////////////////////////////////////////////////////////////////////////////
//
//  StateSaveProgressDialog::Open
//
////////////////////////////////////////////////////////////////////////////////

std::unique_ptr<StateSaveProgressDialog> StateSaveProgressDialog::Open (HWND owner, bool isOwnerClosing, const IDxuiTheme * theme, const StateSaveProgress & progress)
{
    HRESULT                                   hr     = S_OK;
    std::unique_ptr<StateSaveProgressDialog>  dialog = std::make_unique<StateSaveProgressDialog>();
    DxuiWindow::CreateParams                  params;



    dialog->m_progress = &progress;
    dialog->m_saveId   = progress.GetSaveId();

    params.title                    = L"Saving state";
    params.hInstance                = (HINSTANCE) GetWindowLongPtrW (owner, GWLP_HINSTANCE);
    params.ownerHwnd                = isOwnerClosing ? nullptr : owner;
    params.initialSizeDip           = { kWidthDip, kHeightDip };
    params.minSizeDip               = { kWidthDip, kHeightDip };
    params.resizable                = false;
    params.insetContentBelowCaption = true;
    params.captionStyle             = DxuiCaptionStyle::CloseOnly;
    params.placement                = DxuiWindowPlacement::CenteredOnOwner;

    if (isOwnerClosing)
    {
        params.useInitialWindowRectPx = true;
        params.initialWindowRectPx    = GetCenteredRect (owner);
        params.placement              = DxuiWindowPlacement::Default;
    }

    hr = dialog->Create (params);
    CHRA (hr);

    dialog->SetTheme (theme);
    dialog->ShowModelessDialog (IDCANCEL);

Error:
    return SUCCEEDED (hr) ? std::move (dialog) : nullptr;
}
