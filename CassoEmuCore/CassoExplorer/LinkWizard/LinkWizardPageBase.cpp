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

    row.control   = label;
    row.text      = label;
    row.isHeading = true;
    m_rows.push_back (row);
    m_named.push_back ({ label, text });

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

    if (!text.empty())
    {
        m_named.push_back ({ label, text });
    }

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
//  The bar, inset to a thin strip in its row, with the percentage beside it
//  and its text in the row under it, wrapped to the page's width.
//
////////////////////////////////////////////////////////////////////////////////

void LinkWizardPageBase::AddStatusLine()
{
    Row  bar;
    Row  percent;



    m_statusBar = CreateChild<DxuiProgressBar>();

    bar.control  = m_statusBar;
    bar.widthDip = kBarWidthDip;
    bar.insetDip = kBarInsetDip;

    m_rows.push_back (bar);

    m_statusPercent = CreateChild<DxuiLabel> (std::wstring());

    percent.control  = m_statusPercent;
    percent.widthDip = kPercentWidthDip;
    percent.isBeside = true;

    m_rows.push_back (percent);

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
    std::wstring     percent   = (state == DxuiProgressBar::State::Running) ? std::format (L"{}%", (int) lroundf (progress * kPercent)) : std::wstring();
    std::wstring     named     = Named (text);
    bool             isChanged = false;



    if (m_statusBar == nullptr)
    {
        return;
    }

    isChanged = named != m_statusText->GetText();

    m_statusBar->SetState     (state);
    m_statusBar->SetProgress  (progress);
    m_statusPercent->SetText  (percent);
    m_statusText->SetText     (named);
    m_statusText->SetTextRole ((state == DxuiProgressBar::State::Failed) ? DxuiTextRole::Error : DxuiTextRole::Body);

    if (isChanged)
    {
        Relayout();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkWizardPageBase::GetModelName
//
//  In AppleModel's order.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring LinkWizardPageBase::GetModelName (AppleModel model)
{
    size_t                            index      = (size_t) model;
    static constexpr const wchar_t *  s_kNames[] =
    {
        L"Apple II",
        L"Apple //e",
        L"Apple //c",
        L"Apple //c Plus",
        L"Apple IIgs",
        L"Apple ///",
    };



    return (index < std::size (s_kNames)) ? s_kNames[index] : L"Apple";
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkWizardPageBase::UseModelName
//
////////////////////////////////////////////////////////////////////////////////

std::wstring LinkWizardPageBase::UseModelName (const std::wstring & text, AppleModel model)
{
    static constexpr std::wstring_view  s_kApple      = L"Apple";
    static constexpr std::wstring_view  s_kBefore[]   = { L"your ", L"Your ", L"the ", L"The " };
    static constexpr std::wstring_view  s_kModels[]   = { L" //", L" II", L" ][" };
    std::wstring                        name          = GetModelName (model);
    std::wstring                        named;
    size_t                              from          = 0;
    size_t                              at            = text.find (s_kApple);



    while (at != std::wstring::npos)
    {
        std::wstring_view  before  = std::wstring_view (text).substr (0, at);
        std::wstring_view  after   = std::wstring_view (text).substr (at + s_kApple.size());
        bool               isOwned = std::any_of (std::begin (s_kBefore), std::end (s_kBefore), [&before] (std::wstring_view word) { return before.ends_with (word); });
        bool               isModel = std::any_of (std::begin (s_kModels), std::end (s_kModels), [&after]  (std::wstring_view word) { return after.starts_with (word); });
        bool               isWord  = after.empty() || !iswalnum (after.front());

        named += text.substr (from, at - from);
        named += (isOwned && isWord && !isModel) ? name : std::wstring (s_kApple);

        from = at + s_kApple.size();
        at   = text.find (s_kApple, from);
    }

    named += text.substr (from);

    return named;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkWizardPageBase::Named
//
////////////////////////////////////////////////////////////////////////////////

std::wstring LinkWizardPageBase::Named (const std::wstring & text) const
{
    return HasModelName() ? UseModelName (text, m_wizard.GetChecklist().model) : text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkWizardPageBase::OnEnter
//
//  The model can change between visits, so each fixed text is set again
//  from what was written.
//
////////////////////////////////////////////////////////////////////////////////

void LinkWizardPageBase::OnEnter()
{
    for (const auto & [label, text] : m_named)
    {
        label->SetText (Named (text));
    }

    OnEnterPage();
    Relayout();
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
//  LinkWizardPageBase::UseListSpacing
//
////////////////////////////////////////////////////////////////////////////////

void LinkWizardPageBase::UseListSpacing()
{
    bool  isFirst = true;



    for (Row & row : m_rows)
    {
        row.gapDip = 0;

        if (row.isHeading && !isFirst)
        {
            row.aboveDip = kRowHeightDip;
        }

        isFirst = false;
    }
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



        if (row.control == nullptr || !row.control->IsVisible())
        {
            continue;
        }



        // Drop-downs in neighboring rows are kept from touching
        if (inset == 0 && dynamic_cast<DxuiComboBox *> (row.control) != nullptr)
        {
            inset = scaler.ToPx (kComboInsetDip);
        }

        if (row.isBeside && hasPrev)
        {
            left = prev.right + scaler.ToPx (kGapDip);
            top  = prev.top;
        }
        else if (hasPrev)
        {
            top += scaler.ToPx (row.aboveDip);
        }

        if (row.widthDip > 0)
        {
            right = (std::min) ((int) boundsPx.right, left + scaler.ToPx (row.widthDip));
        }

        height = MeasureRowPx (row, right - left, scaler);

        row.control->Layout (RECT { left, top + inset, right, top + height - inset }, scaler);

        prev    = RECT { left, top, right, top + height };
        hasPrev = true;
        y       = (std::max) (y, (int) prev.bottom + scaler.ToPx (row.gapDip + row.spaceDip));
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





