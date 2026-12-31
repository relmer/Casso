#include "Pch.h"

#include "CassoExplorer/Window/LeaveFormatView.h"
#include "CassoExplorer/Window/DriveTestAreaPane.h"





////////////////////////////////////////////////////////////////////////////////
//
//  LeaveFormatView::Create
//
////////////////////////////////////////////////////////////////////////////////

void LeaveFormatView::Create (std::function<DriveTestPageModel & ()> getModel, std::function<void()> onChanged)
{
    IDriveTestHost  & host = m_pane.GetHost();



    m_label = m_pane.CreateLabel (L"Leave the disk formatted as");

    m_format = m_pane.GetPanel().CreateChild<DxuiComboBox>();
    m_format->SetPopupHost (host.GetPopupHost());
    m_format->SetItems     (DriveTestPageModel::GetLeaveLabels());
    m_format->SetSelect    ([this, getModel, onChanged] (int index)
    {
        getModel().SelectLeaveFormat (m_kind, index);
        onChanged();
    });

    m_fieldLabel = m_pane.CreateLabel (L"");

    m_field = m_pane.GetPanel().CreateChild<DxuiTextInput>();
    m_field->SetTheme        (host.GetTheme());
    m_field->SetHwnd         (host.GetHwnd());
    m_field->SetTextRenderer (host.GetTextRenderer());
    m_field->SetFont         (DxuiTheme::GetUiFace(), kFieldFontDip);
    m_field->SetVisible      (false);
    m_field->SetOnChange     ([this, getModel, onChanged] (const std::wstring & text)
    {
        getModel().SetLeaveText (m_kind, text);
        onChanged();
    });

    m_error = m_pane.CreateLabel (L"", DxuiTextRole::Error);

    m_pane.AddStop (*m_format);
    m_pane.AddStop (*m_field);
}





////////////////////////////////////////////////////////////////////////////////
//
//  LeaveFormatView::Place
//
//  A disk left unformatted has no volume, so the second row isn't there.
//
////////////////////////////////////////////////////////////////////////////////

int LeaveFormatView::Place (int left, int right, int top)
{
    int  width    = m_pane.ToPx (kComboWidthDip);
    int  controlL = left + m_pane.ToPx (DriveTestAreaPane::kSettingLabelDip);



    top = m_pane.PlaceSetting (m_label, *m_format, width, left, top);

    if (m_field->IsVisible())
    {
        top = m_pane.PlaceSetting (m_fieldLabel, *m_field, width, left, top);
    }

    return m_pane.PlaceText (*m_error, controlL, right, top);
}





////////////////////////////////////////////////////////////////////////////////
//
//  LeaveFormatView::Apply
//
//  The field's text is set only when it doesn't have the focus, so typing
//  doesn't move its caret.
//
////////////////////////////////////////////////////////////////////////////////

bool LeaveFormatView::Apply (const DriveTestPageModel & model, bool canChange)
{
    VerifyLeaveFormat  format    = model.GetLeaveOptions (m_kind).format;
    bool               hasField  = model.HasLeaveField (m_kind);
    std::wstring       error     = hasField ? model.GetLeaveError (m_kind) : std::wstring();
    bool               isChanged = hasField != m_field->IsVisible() || error != m_error->GetText();
    bool               isFocused = m_pane.GetFocusedControl() == m_field;



    m_format->SetSelected ((int) format);
    m_format->SetEnabled  (canChange);

    m_fieldLabel->SetText    (model.GetLeaveFieldLabel (m_kind));
    m_fieldLabel->SetVisible (hasField);

    m_field->SetMaxLength (format == VerifyLeaveFormat::Dos33 ? DriveTestPageModel::kVolumeDigits : TrackVerifyTest::kVolumeNameMax);
    m_field->SetVisible   (hasField);
    m_field->SetEnabled   (canChange);

    if (!isFocused && m_field->GetText() != model.GetLeaveText (m_kind))
    {
        m_field->SetText (model.GetLeaveText (m_kind));
    }

    m_error->SetText (error);

    return isChanged;
}
