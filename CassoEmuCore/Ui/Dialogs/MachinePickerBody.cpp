#include "Pch.h"

#include "Ui/Dialogs/MachinePickerBody.h"
#include "Config/MachinePickerModel.h"
#include "Core/UnicodeSymbols.h"





////////////////////////////////////////////////////////////////////////////////
//
//  MachinePickerBody::Init
//
////////////////////////////////////////////////////////////////////////////////

void MachinePickerBody::Init (MachinePickerModel & model, const std::wstring & imageName, ChangeFn onChange)
{
    std::vector<DxuiRadioOption>  options;



    m_model    = &model;
    m_onChange = std::move (onChange);

    m_heading.SetTextRole  (DxuiTextRole::Body);
    m_heading.SetText      (std::format (L"Open {} in:", imageName));
    m_heading.SetTextAlign (DxuiTextHAlign::Left, DxuiTextVAlign::Center);

    for (const MachinePickerModel::Row & row : model.GetRows())
    {
        DxuiRadioOption  option;



        option.label = row.machine->label;
        options.push_back (option);
        m_warnings.push_back (JoinModelNames (row.check.warning));
        m_isNote.push_back (false);
    }

    m_machines.SetOptions  (std::move (options));
    m_machines.SetSelected (model.GetSelected());
    m_machines.SetOnChange ([this] (int index) { m_model->Select (index); m_onChange(); });

    m_copy.SetOnChange ([this] (bool checked) { m_model->SetTemporary (checked); m_onChange(); });

    Adopt (m_heading);
    Adopt (m_machines);
    Adopt (m_copy);

    Refresh();
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachinePickerBody::JoinModelNames
//
//  "Apple" and what follows it stay on one line, and so do the slashes and
//  the letter after them, which DirectWrite otherwise breaks after a slash.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring MachinePickerBody::JoinModelNames (const std::wstring & text)
{
    constexpr std::wstring_view  kApple = L"Apple";
    std::wstring                 joined;



    for (size_t i = 0; i < text.size(); i++)
    {
        bool  isAppleSpace = text[i] == L' ' && i >= kApple.size() && text.compare (i - kApple.size(), kApple.size(), kApple) == 0;
        bool  isLastSlash  = text[i] == L'/' && i >= 1 && text[i - 1] == L'/';



        joined += isAppleSpace ? s_kchNoBreakSpace : text[i];

        if (isLastSlash)
        {
            joined += s_kchWordJoiner;
        }
    }

    return joined;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachinePickerBody::Refresh
//
//  The checkbox follows the selected machine: its label lists what the
//  copy adds, and it's disabled for a machine that can't boot the image.
//  Once the copy is chosen, the selected machine's warning becomes a note of
//  what the copy adds.
//
////////////////////////////////////////////////////////////////////////////////

void MachinePickerBody::Refresh()
{
    bool  canCopy = m_model->CanCopy();



    m_copy.SetLabel   (m_model->GetCopyLabel());
    m_copy.SetEnabled (canCopy);
    m_copy.SetChecked (canCopy && m_model->IsTemporary());

    for (size_t i = 0; i < m_model->GetRows().size() && i < m_warnings.size(); i++)
    {
        const MachinePickerModel::Row  & row  = m_model->GetRows()[i];
        std::wstring                     note = LaunchPlacement::FormatAddingNote (row.check);
        bool                             show = (int) i == m_model->GetSelected() && canCopy && m_model->IsTemporary() && !note.empty();



        m_isNote[i]   = show;
        m_warnings[i] = JoinModelNames (show ? note : row.check.warning);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachinePickerBody::Layout
//
//  The checkbox follows the rule under the last machine.
//
////////////////////////////////////////////////////////////////////////////////

void MachinePickerBody::Layout (const RECT & boundsPx, const DxuiDpiScaler & scaler)
{
    int  pad      = scaler.ToPx (kPadDip);
    int  left     = boundsPx.left + pad;
    int  right    = boundsPx.right - pad;
    int  headingH = scaler.ToPx (kHeadingDip);
    int  checkH   = scaler.ToPx (kCheckDip);
    int  rowsEnd  = 0;
    int  checkTop = 0;



    SetBounds (boundsPx);
    m_scaler.SetDpi (scaler.GetDpi());

    m_heading.Layout (RECT { left, boundsPx.top + pad, right, boundsPx.top + pad + headingH }, scaler);
    rowsEnd  = LayOutRows (left, boundsPx.top + pad + headingH + pad, right - left, scaler);
    checkTop = rowsEnd + 2 * scaler.ToPx (kRuleGapDip);
    m_copy.Layout (RECT { left, checkTop, right, checkTop + checkH }, scaler);
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachinePickerBody::TryMeasureHeightPx
//
////////////////////////////////////////////////////////////////////////////////

bool MachinePickerBody::TryMeasureHeightPx (IDxuiTextRenderer & text, const IDxuiTheme &, int widthPx, int & heightPx)
{
    std::vector<DxuiRadioOption>  options      = m_machines.GetOptions();
    std::vector<RECT>             warningRects = m_warningRects;
    int                           pad          = m_scaler.ToPx (kPadDip);
    float                         widestPx     = 0.0f;
    int                           rowsEnd      = 0;



    //  The reasons start just past the widest machine name.
    for (const DxuiRadioOption & option : options)
    {
        float    labelW   = 0.0f;
        float    labelH   = 0.0f;
        HRESULT  measured = text.MeasureString (option.label.c_str(), m_scaler.ToPxf (DxuiRadioGroup::s_kFontDip), DxuiTheme::GetUiFace(), labelW, labelH);



        widestPx = SUCCEEDED (measured) ? (std::max) (widestPx, labelW) : widestPx;
    }

    m_nameColumnPx = (int) std::ceil (widestPx) + m_scaler.ToPx ((int) DxuiRadioGroup::s_kBoxSizeDip)
                   + m_scaler.ToPx ((int) DxuiRadioGroup::s_kLabelGapDip) + m_scaler.ToPx (kColumnGapDip);

    rowsEnd = LayOutRows (pad, pad + m_scaler.ToPx (kHeadingDip) + pad, widthPx - 2 * pad, m_scaler);

    //  The laid-out rows are put back after measuring.
    m_machines.SetOptions (std::move (options));
    m_warningRects = std::move (warningRects);

    heightPx = rowsEnd + 2 * m_scaler.ToPx (kRuleGapDip) + m_scaler.ToPx (kCheckDip) + pad;
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachinePickerBody::LayOutRows
//
//  Two columns: the radio button and machine name, then the warning, which
//  starts past the widest name and wraps within its column. A row is as tall
//  as its name or its wrapped warning, whichever is taller. Before the window
//  has a width, the warnings take no room.
//
////////////////////////////////////////////////////////////////////////////////

int MachinePickerBody::LayOutRows (int left, int top, int widthPx, const DxuiDpiScaler & scaler)
{
    std::vector<DxuiRadioOption>  options    = m_machines.GetOptions();
    int                           y          = top;
    int                           labelH     = scaler.ToPx (kLabelLineDip);
    int                           lineH      = scaler.ToPx ((int) kWarningLineDip);
    int                           reasonLeft = left + (m_nameColumnPx > 0 ? m_nameColumnPx : scaler.ToPx (kNameColumnDip));
    int                           iconW      = scaler.ToPx (kIconColumnDip);
    float                         widthDip   = (float) (left + widthPx - reasonLeft - iconW) * (float) DxuiDpiScaler::kBaseDpi / (float) scaler.GetDpi();



    m_warningRects.assign (options.size(), RECT {});

    for (size_t i = 0; i < options.size(); i++)
    {
        float    heightDip = 0.0f;
        int      warningH  = 0;
        int      warnTop   = y + (labelH - lineH) / 2;
        HRESULT  hr        = S_OK;



        options[i].rect = RECT { left, y, left + widthPx, y + labelH };

        if (!m_warnings[i].empty() && widthDip > 0.0f)
        {
            hr       = DxuiTextRenderer::MeasureWrappedDip (m_warnings[i].c_str(), kWarningFontDip, DxuiTheme::GetUiFace(), DxuiFontWeight::Normal, widthDip, heightDip);
            warningH = SUCCEEDED (hr) ? (int) std::ceil (scaler.ToPxf (heightDip)) : lineH;

            m_warningRects[i] = RECT { reasonLeft, warnTop, left + widthPx, warnTop + warningH };
        }

        y = (std::max) (y + labelH, warnTop + warningH) + scaler.ToPx (kRowGapDip);
    }

    m_machines.SetOptions (std::move (options));
    m_machines.Layout (RECT { left, top, left + widthPx, y }, scaler);

    return y;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachinePickerBody::Paint
//
//  The warning icon is in the warning color, at the start of the line
//  under the machine name. A rule separates the machines from the checkbox.
//
////////////////////////////////////////////////////////////////////////////////

void MachinePickerBody::Paint (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme)
{
    constexpr const wchar_t *  kpszIconFace = L"Segoe MDL2 Assets";
    HRESULT                    hr           = S_OK;
    float                      iconW        = m_scaler.ToPxf ((float) kIconColumnDip);
    float                      lineH        = m_scaler.ToPxf (kWarningLineDip);
    float                      lineHDip     = 0.0f;
    RECT                       copyRect     = m_copy.GetBounds();



    DxuiPanel::Paint (painter, text, theme);

    //  The icon is centered on the text's first line.
    hr = DxuiTextRenderer::MeasureWrappedDip (L"X", kWarningFontDip, DxuiTheme::GetUiFace(), DxuiFontWeight::Normal, 1000.0f, lineHDip);

    if (SUCCEEDED (hr) && lineHDip > 0.0f)
    {
        lineH = m_scaler.ToPxf (lineHDip);
    }

    painter.FillRect ((float) copyRect.left, (float) copyRect.top - (float) m_scaler.ToPx (kRuleGapDip),
                      (float) (copyRect.right - copyRect.left), (float) m_scaler.ToPx (1), theme.Divider());

    for (size_t i = 0; i < m_warningRects.size(); i++)
    {
        const RECT  & rect = m_warningRects[i];



        if (m_warnings[i].empty())
        {
            continue;
        }

        //  The info ring is higher in its em box than the warning triangle.
        hr = text.DrawString (m_isNote[i] ? s_kpszMdl2Info : s_kpszMdl2WarningSolid,
                              (float) rect.left, (float) rect.top + (m_isNote[i] ? m_scaler.ToPxf (kInfoDropDip) : 0.0f), iconW, lineH,
                              m_isNote[i] ? theme.Accent() : theme.WarningAccent(), m_scaler.ToPxf (kIconDip), kpszIconFace,
                              DxuiTextHAlign::Left, DxuiTextVAlign::Center);
        IGNORE_RETURN_VALUE (hr, S_OK);

        hr = text.DrawString (m_warnings[i].c_str(), (float) rect.left + iconW, (float) rect.top,
                              (float) (rect.right - rect.left) - iconW, (float) (rect.bottom - rect.top),
                              theme.ForegroundMuted(), m_scaler.ToPxf (kWarningFontDip), DxuiTheme::GetUiFace(),
                              DxuiTextHAlign::Left, DxuiTextVAlign::Top);
        IGNORE_RETURN_VALUE (hr, S_OK);
    }
}
