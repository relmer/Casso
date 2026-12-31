#include "Pch.h"

#include "CassoExplorer/Window/DiskChoiceDialog.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DiskChoicePanel::Init
//
////////////////////////////////////////////////////////////////////////////////

void DiskChoicePanel::Init (DiskChoiceForm & form, DxuiLabel & note, bool hasNote)
{
    m_form = &form;
    m_note = &note;

    Adopt (note);

    note.SetVisible (hasNote);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskChoicePanel::Layout
//
////////////////////////////////////////////////////////////////////////////////

void DiskChoicePanel::Layout (const RECT & boundsPx, const DxuiDpiScaler & scaler)
{
    DiskChoiceForm::Flow  flow;
    int                   top  = 0;



    SetBounds (boundsPx);
    m_scaler = scaler;

    if (m_form == nullptr)
    {
        return;
    }

    flow = m_form->Place ([&scaler] (IDxuiControl & control, const RECT & rect) { control.Layout (rect, scaler); }, scaler, boundsPx.left, boundsPx.right, boundsPx.top);
    top  = flow.top + flow.rowH + scaler.ToPx (kNoteGapDip);

    m_note->Layout (RECT { boundsPx.left, top, boundsPx.right, top + scaler.ToPx (kNoteDip) }, scaler);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskChoicePanel::TryMeasureHeightPx
//
//  The height has room for every row, so that the dialog has one size when the
//  name's field is hidden.
//
////////////////////////////////////////////////////////////////////////////////

bool DiskChoicePanel::TryMeasureHeightPx (IDxuiTextRenderer &, const IDxuiTheme &, int, int & heightPx)
{
    heightPx = m_scaler.ToPx (kMostRowsDip + (m_note->IsVisible() ? kNoteGapDip + kNoteDip : 0));

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskChoiceDialog::Configure
//
////////////////////////////////////////////////////////////////////////////////

void DiskChoiceDialog::Configure (const IDxuiTheme * theme, const DiagnosticCatalogData & catalog, NoteFn getNote, const std::string & diskId, const std::wstring & newName)
{
    m_theme   = theme;
    m_catalog = &catalog;
    m_getNote = std::move (getNote);
    m_diskId  = diskId;
    m_newName = newName;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskChoiceDialog::OnCreate
//
////////////////////////////////////////////////////////////////////////////////

void DiskChoiceDialog::OnCreate()
{
    DiskChoiceForm::Setup  setup = { m_theme, GetHwnd(), GetTextRenderer(), GetPopupHost() };



    m_body = CreateDialogContent<DiskChoicePanel>();

    m_form.Create (*m_body, setup, *m_catalog, m_diskId, [this]()
    {
        m_body->Layout (m_body->GetBounds(), *GetScaler());
        Update();
    });

    m_form.GetName()->SetText (m_newName);
    m_form.GetName()->SelectAll();

    m_body->Init (m_form, m_note, m_getNote != nullptr);

    m_ok = AddDialogButton (L"OK", IDOK);
    AddDialogButton (L"Cancel", IDCANCEL);
    m_ok->SetOnClick ([this]() { Accept(); });

    Update();

    SetInitialFocus (m_diskId.empty() ? (IDxuiControl *) m_form.GetName() : (IDxuiControl *) m_form.GetPick());
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskChoiceDialog::Update
//
////////////////////////////////////////////////////////////////////////////////

void DiskChoiceDialog::Update()
{
    DiskChoice  choice;



    if (m_ok != nullptr)
    {
        m_ok->SetEnabled (m_form.TryGetChoice (choice));
        m_note.SetText   (m_getNote != nullptr ? m_getNote (choice) : std::wstring());
        Invalidate();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskChoiceDialog::Accept
//
////////////////////////////////////////////////////////////////////////////////

void DiskChoiceDialog::Accept()
{
    if (m_form.TryGetChoice (m_choice))
    {
        m_isConfirmed = true;

        EndDialog (IDOK);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskChoiceDialog::Ask
//
////////////////////////////////////////////////////////////////////////////////

bool DiskChoiceDialog::Ask (HWND owner, const IDxuiTheme * theme, const DiagnosticCatalogData & catalog, NoteFn getNote, const std::string & diskId, const std::wstring & newName, DiskChoice & outChoice)
{
    HRESULT                   hr = S_OK;
    DiskChoiceDialog          dialog;
    DxuiWindow::CreateParams  params;



    dialog.Configure (theme, catalog, std::move (getNote), diskId, newName);

    params.title                    = L"Which disk is this?";
    params.hInstance                = GetModuleHandleW (nullptr);
    params.ownerHwnd                = owner;
    params.initialSizeDip           = { 500, 260 };
    params.minSizeDip               = { 360, 160 };
    params.resizable                = false;
    params.insetContentBelowCaption = true;
    params.captionStyle             = DxuiCaptionStyle::CloseOnly;
    params.placement                = DxuiWindowPlacement::CenteredOnOwner;

    hr = dialog.Create (params);

    if (FAILED (hr))
    {
        return false;
    }

    dialog.SetTheme (theme);
    dialog.ShowModalDialog (IDOK);

    outChoice = dialog.GetChoice();

    return dialog.IsConfirmed();
}
