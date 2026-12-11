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
//  The bar, inset to a thin strip in its row, with its text beside it. A
//  failure's text is in a row under the bar, wrapped to the page's width,
//  as it is longer than the space beside the bar.
//
////////////////////////////////////////////////////////////////////////////////

void LinkWizardPageBase::AddStatusLine()
{
    Row  bar;
    Row  text;



    m_statusBar  = CreateChild<DxuiProgressBar>();
    m_statusText = CreateChild<DxuiLabel> (std::wstring());

    m_statusText->SetElide (DxuiElide::Tail);

    bar.control  = m_statusBar;
    bar.widthDip = kBarWidthDip;
    bar.insetDip = kBarInsetDip;

    text.control  = m_statusText;
    text.isBeside = true;

    m_rows.push_back (bar);
    m_rows.push_back (text);

    m_statusDetail = AddText (std::wstring());

    m_statusDetail->SetTextRole (DxuiTextRole::Error);
    m_statusDetail->SetVisible  (false);
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkWizardPageBase::SetStatus
//
////////////////////////////////////////////////////////////////////////////////

void LinkWizardPageBase::SetStatus (DxuiProgressBar::State state, const std::wstring & text, float progress)
{
    constexpr float  kPercent  = 100.0f;
    std::wstring     shown     = text;
    bool             isFailed  = state == DxuiProgressBar::State::Failed;
    std::wstring     detail    = isFailed ? text : std::wstring();
    bool             isChanged = false;



    if (m_statusBar == nullptr)
    {
        return;
    }

    if (shown.empty() && state == DxuiProgressBar::State::Running)
    {
        shown = std::format (L"{}%", (int) lroundf (progress * kPercent));
    }

    isChanged = isFailed != m_statusDetail->IsVisible() || detail != m_statusDetail->GetText();

    m_statusBar->SetState      (state);
    m_statusBar->SetProgress   (progress);
    m_statusText->SetText      (isFailed ? std::wstring() : shown);
    m_statusDetail->SetText    (detail);
    m_statusDetail->SetVisible (isFailed);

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
    std::wstring  text;



    if (m_statusText != nullptr)
    {
        text = m_statusDetail->IsVisible() ? m_statusDetail->GetText() : m_statusText->GetText();
    }

    return text;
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





