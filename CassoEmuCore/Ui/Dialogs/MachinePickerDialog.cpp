#include "Pch.h"

#include "Ui/Dialogs/MachinePickerDialog.h"
#include "Config/MachinePickerModel.h"
#include "Ui/Chrome/CassoTheme.h"
#include "Ui/Dialogs/MachinePickerBody.h"





////////////////////////////////////////////////////////////////////////////////
//
//  MachinePickerDialog::Run
//
//  Runs before Casso's window exists, so the dialog is centered on the
//  screen and uses the theme from UserPrefs.json.
//
////////////////////////////////////////////////////////////////////////////////

bool MachinePickerDialog::Run (HINSTANCE hInstance, const std::string & themeName, const std::wstring & imageName, MachinePickerModel & model)
{
    constexpr int             kWidthDip     = 680;
    constexpr int             kMinHeightDip = 200;
    constexpr int             kHeightDip    = 400;
    HRESULT                   hr            = S_OK;
    CassoTheme                theme         = CassoTheme::MakeByName (themeName);
    MachinePickerDialog       dialog;
    DxuiWindow::CreateParams  params;
    int                       result        = IDCANCEL;



    dialog.Configure (&theme, model, imageName);

    params.title                    = L"Open in Casso";
    params.hInstance                = hInstance;
    params.initialSizeDip           = { kWidthDip, kHeightDip };
    params.minSizeDip               = { kWidthDip, kMinHeightDip };
    params.resizable                = false;
    params.insetContentBelowCaption = true;
    params.captionStyle             = DxuiCaptionStyle::CloseOnly;
    params.placement                = DxuiWindowPlacement::CenteredOnScreen;

    hr = dialog.Create (params);
    CHRA (hr);

    dialog.SetTheme (&theme);
    result = dialog.ShowModalDialog (IDOK);

Error:
    return SUCCEEDED (hr) && result == IDOK;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachinePickerDialog::Configure
//
////////////////////////////////////////////////////////////////////////////////

void MachinePickerDialog::Configure (const IDxuiTheme * theme, MachinePickerModel & model, const std::wstring & imageName)
{
    m_theme     = theme;
    m_model     = &model;
    m_imageName = imageName;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachinePickerDialog::OnCreate
//
////////////////////////////////////////////////////////////////////////////////

void MachinePickerDialog::OnCreate()
{
    m_body = CreateDialogContent<MachinePickerBody>();
    m_body->Init (*m_model, m_imageName, [this]() { Refresh(); });

    m_open = AddDialogButton (L"Open", IDOK);
    AddDialogButton (L"Cancel", IDCANCEL);

    Refresh();
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachinePickerDialog::Refresh
//
////////////////////////////////////////////////////////////////////////////////

void MachinePickerDialog::Refresh()
{
    m_body->Refresh();
    m_open->SetEnabled (m_model->CanOpen());
    Invalidate();
}
