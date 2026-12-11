#include "Pch.h"

#include "CassoExplorer/LinkWizard/LinkWizardPageBase.h"
#include "CassoExplorer/CassoLinkWizard.h"





////////////////////////////////////////////////////////////////////////////////
//
//  LinkWizardPageBase::LinkWizardPageBase
//
////////////////////////////////////////////////////////////////////////////////

LinkWizardPageBase::LinkWizardPageBase (std::wstring title, CassoLinkWizard & wizard)
    : DxuiWizardPage (std::move (title)),
      m_wizard (wizard)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkWizardPageBase::AddHeading
//
////////////////////////////////////////////////////////////////////////////////

DxuiLabel * LinkWizardPageBase::AddHeading (const std::wstring & text)
{
    DxuiLabel  * label = CreateChild<DxuiLabel> (text, DxuiTextRole::Heading);
    Row          row;



    label->SetFontSizeDip ((float) kHeadingSizeDip);
    label->SetFontWeight  (DxuiFontWeight::SemiBold);

    row.control = label;
    row.text    = label;
    m_rows.push_back (row);

    return label;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkWizardPageBase::AddText
//
////////////////////////////////////////////////////////////////////////////////

DxuiLabel * LinkWizardPageBase::AddText (const std::wstring & text, int indentDip)
{
    DxuiLabel  * label = CreateChild<DxuiLabel> (text);
    Row          row;



    label->SetTextAlign (DxuiTextHAlign::Left, DxuiTextVAlign::Top);

    row.control   = label;
    row.text      = label;
    row.heightDip = 0;
    row.indentDip = indentDip;
    m_rows.push_back (row);

    return label;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkWizardPageBase::AddButton
//
////////////////////////////////////////////////////////////////////////////////

DxuiButton * LinkWizardPageBase::AddButton (const std::wstring & label, std::function<void()> onClick, int indentDip, bool isBeside)
{
    DxuiButton  * button = CreateChild<DxuiButton> (label);
    Row           row;



    button->SetOnClick (std::move (onClick));

    row.control   = button;
    row.indentDip = indentDip;
    row.widthDip  = (std::max) (kButtonWidthDip, DxuiButtonRow::GetWidthForLabel (label));
    row.isBeside  = isBeside;
    m_rows.push_back (row);

    return button;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkWizardPageBase::AddLink
//
//  As wide as its label, unless a width is given for a label set later.
//
////////////////////////////////////////////////////////////////////////////////

DxuiButton * LinkWizardPageBase::AddLink (const std::wstring & label, std::function<void()> onClick, int indentDip, int widthDip)
{
    DxuiButton  * link = CreateChild<DxuiButton> (label);
    Row           row;



    link->SetVariant (DxuiButton::Variant::Link);
    link->SetOnClick (std::move (onClick));

    row.control   = link;
    row.indentDip = indentDip;
    row.widthDip  = (widthDip > 0) ? widthDip : DxuiButtonRow::GetWidthForLabel (label);
    m_rows.push_back (row);

    return link;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkWizardPageBase::AddStatusLine
//
//  The bar, inset to a thin strip in its row, with its text in the row under
//  it, wrapped to the page's width.
//
////////////////////////////////////////////////////////////////////////////////

void LinkWizardPageBase::AddStatusLine()
{
    Row  bar;



    m_statusBar = CreateChild<DxuiProgressBar>();

    bar.control  = m_statusBar;
    bar.widthDip = kBarWidthDip;
    bar.insetDip = kBarInsetDip;

    m_rows.push_back (bar);

    m_statusText = AddText (std::wstring());
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkWizardPageBase::SetStatus
//
//  The page is laid out again when the text changes, as its height can.
//
////////////////////////////////////////////////////////////////////////////////

void LinkWizardPageBase::SetStatus (DxuiProgressBar::State state, const std::wstring & text, float progress)
{
    constexpr float  kPercent  = 100.0f;
    std::wstring     shown     = text;
    bool             isChanged = false;



    if (m_statusBar == nullptr)
    {
        return;
    }

    if (shown.empty() && state == DxuiProgressBar::State::Running)
    {
        shown = std::format (L"{}%", (int) lroundf (progress * kPercent));
    }

    isChanged = shown != m_statusText->GetText();

    m_statusBar->SetState     (state);
    m_statusBar->SetProgress  (progress);
    m_statusText->SetText     (shown);
    m_statusText->SetTextRole ((state == DxuiProgressBar::State::Failed) ? DxuiTextRole::Error : DxuiTextRole::Body);

    if (isChanged)
    {
        Relayout();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkWizardPageBase::GetStatusText
//
////////////////////////////////////////////////////////////////////////////////

std::wstring LinkWizardPageBase::GetStatusText() const
{
    return (m_statusText != nullptr) ? m_statusText->GetText() : std::wstring();
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkWizardPageBase::GetStatusState
//
////////////////////////////////////////////////////////////////////////////////

DxuiProgressBar::State LinkWizardPageBase::GetStatusState() const
{
    return (m_statusBar != nullptr) ? m_statusBar->GetState() : DxuiProgressBar::State::Idle;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkWizardPageBase::MeasureRowPx
//
//  A text row is as tall as its words wrapped to the width. A heading is
//  never shorter than one row.
//
////////////////////////////////////////////////////////////////////////////////

int LinkWizardPageBase::MeasureRowPx (const Row & row, int widthPx, const DxuiDpiScaler & scaler) const
{
    HRESULT  hr        = S_OK;
    float    heightDip = 0.0f;
    int      heightPx  = scaler.ToPx (row.heightDip);



    if (row.measure)
    {
        heightPx = row.measure (widthPx, scaler);
    }
    else if (row.text != nullptr && !row.text->GetText().empty())
    {
        hr = row.text->MeasureWrappedDip ((float) widthPx / scaler.ToPxf (1.0f), heightDip);

        if (SUCCEEDED (hr))
        {
            heightPx = (std::max) (scaler.ToPx (row.heightDip), (int) ceilf (heightDip * scaler.ToPxf (1.0f)));
        }
    }

    return heightPx;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkWizardPageBase::Layout
//
//  Rows run down the page, each below the last unless it is beside it, with
//  a row's extra space below it. A hidden row takes no room.
//
////////////////////////////////////////////////////////////////////////////////

void LinkWizardPageBase::Layout (const RECT & boundsPx, const DxuiDpiScaler & scaler)
{
    int   gap     = scaler.ToPx (kGapDip);
    int   y       = boundsPx.top;
    RECT  prev    = {};
    bool  hasPrev = false;



    SetBounds (boundsPx);

    m_boundsPx  = boundsPx;
    m_scaler    = scaler;
    m_hasLayout = true;

    for (const Row & row : m_rows)
    {
        int   left   = boundsPx.left + scaler.ToPx (row.indentDip);
        int   top    = y;
        int   right  = boundsPx.right;
        int   height = 0;
        int   inset  = scaler.ToPx (row.insetDip);



        if (!row.control->IsVisible())
        {
            continue;
        }

        if (row.isBeside && hasPrev)
        {
            left = prev.right + gap;
            top  = prev.top;
        }

        if (row.widthDip > 0)
        {
            right = (std::min) ((int) boundsPx.right, left + scaler.ToPx (row.widthDip));
        }

        height = MeasureRowPx (row, right - left, scaler);

        row.control->Layout (RECT { left, top + inset, right, top + height - inset }, scaler);

        prev    = RECT { left, top, right, top + height };
        hasPrev = true;
        y       = (std::max) (y, (int) prev.bottom + gap + scaler.ToPx (row.spaceDip));
    }

    SetContentHeightPx (y - boundsPx.top);
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkWizardPageBase::Relayout
//
////////////////////////////////////////////////////////////////////////////////

void LinkWizardPageBase::Relayout()
{
    if (m_hasLayout)
    {
        Layout (m_boundsPx, m_scaler);
    }
}





