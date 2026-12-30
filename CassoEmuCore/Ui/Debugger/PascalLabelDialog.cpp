#include "Pch.h"

#include "Ui/Debugger/PascalLabelDialog.h"

#include "Core/TextEncoding.h"





////////////////////////////////////////////////////////////////////////////////
//
//  PascalLabelDialog::OnCreate
//
////////////////////////////////////////////////////////////////////////////////

void PascalLabelDialog::OnCreate()
{
    static constexpr int       kMaxIdentifier = 32;
    static constexpr int       kMaxType       = 128;
    std::vector<std::wstring>  items;
    DxuiButton               * ok             = nullptr;



    for (DxuiLabel * label : { &m_choiceLabel, &m_identifierLabel, &m_typeLabel, &m_error })
    {
        label->SetTextRole  (DxuiTextRole::Body);
        label->SetTextAlign (DxuiTextHAlign::Left, DxuiTextVAlign::Center);
    }

    m_error.SetTextRole       (DxuiTextRole::Error);
    m_choiceLabel.SetText     (L"Label");
    m_identifierLabel.SetText (L"Identifier");
    m_typeLabel.SetText       (L"Type");

    for (const PascalLabelChoice & choice : m_choices.GetAll())
    {
        items.push_back (PascalLabelChoices::GetText (choice));
    }

    m_choice.SetItems     (items);
    m_choice.SetPopupHost (GetPopupHost());
    m_choice.SetSelect    ([this] (int selected) { ShowChoice (selected); });

    for (DxuiTextInput * input : { &m_identifier, &m_type })
    {
        input->SetTheme        (m_theme);
        input->SetHwnd         (GetHwnd());
        input->SetTextRenderer (GetTextRenderer());
    }

    m_identifier.SetMaxLength (kMaxIdentifier);
    m_type.SetMaxLength       (kMaxType);

    m_body = CreateDialogContent<FieldDialogPanel>();
    m_body->Add      (m_choiceLabel,     m_choice);
    m_body->Add      (m_identifierLabel, m_identifier);
    m_body->Add      (m_typeLabel,       m_type);
    m_body->SetError (m_error);

    ok       = AddDialogButton (L"OK", IDOK);
    m_remove = AddDialogButton (L"Remove label", kRemoveId);
    AddDialogButton (L"Cancel", IDCANCEL);

    ok->SetOnClick       ([this] { Accept(); });
    m_remove->SetOnClick ([this]
    {
        m_result = m_choices.GetRemoval ((size_t) m_choice.GetSelectedIndex());
        EndDialog (IDOK);
    });

    m_choice.SetSelected ((int) m_choices.GetSelected());
    ShowChoice           ((int) m_choices.GetSelected());
    SetInitialFocus      (&m_identifier);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalLabelDialog::ShowChoice
//
//  A procedure has no type field.
//
////////////////////////////////////////////////////////////////////////////////

void PascalLabelDialog::ShowChoice (int choice)
{
    const PascalLabelChoice  & of      = m_choices.GetAll()[(size_t) choice];
    bool                       hasType = of.label.kind != UserLabel::Kind::Procedure;
    DxuiDpiScaler              scaler;



    m_identifier.SetText   (TextEncoding::NarrowToWide (of.identifier));
    m_type.SetText         (TextEncoding::NarrowToWide (of.type));
    m_type.SetVisible      (hasType);
    m_typeLabel.SetVisible (hasType);
    m_remove->SetEnabled   (of.hasLabel);
    m_error.SetText        (L"");

    scaler.SetDpi  (GetDpi());
    m_body->Layout (m_body->GetBounds(), scaler);
    Invalidate();
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalLabelDialog::Accept
//
////////////////////////////////////////////////////////////////////////////////

void PascalLabelDialog::Accept()
{
    size_t       choice     = (size_t) m_choice.GetSelectedIndex();
    std::string  identifier = TextEncoding::WideToNarrow (m_identifier.GetText());
    std::string  type       = TextEncoding::WideToNarrow (m_type.GetText());
    std::string  error;



    if (!m_choices.TryCheck (choice, identifier, type, error))
    {
        m_error.SetText (TextEncoding::NarrowToWide (error));
        Invalidate();
        return;
    }

    m_result = m_choices.GetCommands (choice, identifier, type);
    EndDialog (IDOK);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalLabelDialog::RunModal
//
////////////////////////////////////////////////////////////////////////////////

std::vector<std::string> PascalLabelDialog::RunModal (HWND owner, const IDxuiTheme * theme, const PascalLabelChoices & choices)
{
    HRESULT                   hr     = S_OK;
    PascalLabelDialog         dialog;
    DxuiWindow::CreateParams  params;



    dialog.m_theme = theme;
    dialog.SetChoices (choices);

    params.title                    = L"Pascal label";
    params.hInstance                = GetModuleHandleW (nullptr);
    params.ownerHwnd                = owner;
    params.initialSizeDip           = { 520, 270 };
    params.minSizeDip               = params.initialSizeDip;
    params.resizable                = false;
    params.insetContentBelowCaption = true;
    params.captionStyle             = DxuiCaptionStyle::CloseOnly;
    params.placement                = DxuiWindowPlacement::CenteredOnOwner;

    hr = dialog.Create (params);

    if (FAILED (hr))
    {
        return {};
    }

    dialog.SetTheme (theme);
    dialog.ShowModalDialog (IDOK);

    return dialog.m_result;
}
