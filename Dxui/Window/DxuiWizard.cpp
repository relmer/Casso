#include "Pch.h"

#include "Window/DxuiWizard.h"
#include "Window/DxuiWizardPage.h"

#include "Render/IDxuiPainter.h"
#include "Render/IDxuiTextRenderer.h"
#include "Theme/DxuiTheme.h"
#include "Widgets/DxuiButton.h"
#include "Window/DxuiButtonRow.h"





////////////////////////////////////////////////////////////////////////////////
//
//  ~DxuiWizard
//
//  The buttons and the pages are in the window's tree, so the window goes
//  before they do.
//
////////////////////////////////////////////////////////////////////////////////

DxuiWizard::~DxuiWizard()
{
    DestroyBackend();
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnCreate
//
//  Lets the subclass add its pages, then builds the button row and opens the
//  first page. Next is the IDOK button, so Enter presses it; Cancel is the
//  IDCANCEL button, so Escape and the close box press it. Each has its own
//  click handler, so neither closes the window by itself.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiWizard::OnCreate()
{
    OnBuildPages();

    m_back   = CreateChild<DxuiButton> (std::wstring (kpszBack));
    m_next   = CreateChild<DxuiButton> (m_nextText);
    m_cancel = CreateChild<DxuiButton> (std::wstring (kpszCancel));

    m_next->SetCommandId   (IDOK);
    m_cancel->SetCommandId (IDCANCEL);

    m_back->SetOnClick   ([this] () { GoBack(); });
    m_next->SetOnClick   ([this] () { GoNext(); });
    m_cancel->SetOnClick ([this] () { OnCancel(); EndDialog (IDCANCEL); });

    m_history.clear();

    if (GetPageCount() > 0)
    {
        ShowPage (0);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetSteps
//
//  Replaces the step list's labels and repaints it, so a wizard can relabel
//  the steps while it is open.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiWizard::SetSteps (std::vector<std::wstring> labels)
{
    m_steps = std::move (labels);
    Invalidate();
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetWizardPage
//
//  The page at an index as a DxuiWizardPage, or null when it is out of range
//  or a plain DxuiPropertyPage.
//
////////////////////////////////////////////////////////////////////////////////

DxuiWizardPage * DxuiWizard::GetWizardPage (int index) const
{
    return dynamic_cast<DxuiWizardPage *> (GetPage (index));
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetNextPageIndex
//
//  The page Next goes to from the current page, or -1 when the current page
//  is the last. A page that is not a DxuiWizardPage goes to the next page in
//  order.
//
////////////////////////////////////////////////////////////////////////////////

int DxuiWizard::GetNextPageIndex() const
{
    const DxuiWizardPage  * page = GetWizardPage (m_active);
    int                     next = DxuiWizardPage::kNextInOrder;



    if (page != nullptr)
    {
        next = page->GetNextPage();
    }

    if (next == DxuiWizardPage::kNextInOrder)
    {
        next = m_active + 1;
    }

    if (next < 0 || next >= GetPageCount() || next == m_active)
    {
        next = -1;
    }

    return next;
}





////////////////////////////////////////////////////////////////////////////////
//
//  IsLastPage
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiWizard::IsLastPage() const
{
    return GetNextPageIndex() < 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GoNext
//
//  What the Next button does. Nothing while the current page has Next
//  disabled, or when its OnNext returns false. On the last page, calls
//  OnFinish and closes with IDOK; otherwise records the current page in the
//  history and opens the next one.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiWizard::GoNext()
{
    DxuiWizardPage  * page = GetWizardPage (m_active);
    int               next = GetNextPageIndex();



    if (!m_nextEnabled || GetPageCount() == 0)
    {
        return;
    }

    if (page != nullptr && !page->OnNext())
    {
        return;
    }

    if (next < 0)
    {
        OnFinish();
        EndDialog (IDOK);
        return;
    }

    m_history.push_back (m_active);
    ShowPage (next);
}





////////////////////////////////////////////////////////////////////////////////
//
//  GoBack
//
//  What the Back button does: calls the current page's OnBack, then opens
//  the page visited before it.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiWizard::GoBack()
{
    DxuiWizardPage  * page = GetWizardPage (m_active);
    int               prev = 0;



    if (m_history.empty())
    {
        return;
    }

    if (page != nullptr)
    {
        page->OnBack();
    }

    prev = m_history.back();
    m_history.pop_back();

    ShowPage (prev);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShowPage
//
//  Opens a page, then calls its OnEnter, which runs after OnActivated. Focus
//  moves to Next when it is enabled, with no focus rectangle until a key moves
//  the focus.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiWizard::ShowPage (int index)
{
    DxuiWizardPage  * page = nullptr;



    SetFocusCueVisible (false);
    SetActivePage      (index);

    page = GetWizardPage (index);

    if (page != nullptr)
    {
        page->OnEnter();
    }

    RefreshButtons();

    if (m_next != nullptr && m_nextEnabled)
    {
        FocusControl (m_next);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  RefreshButtons
//
//  Back is enabled while there is a page to go back to, and hidden on a
//  page without it. Next follows the
//  current page's IsNextEnabled, and reads Finish on the last page, where
//  Cancel is hidden.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiWizard::RefreshButtons()
{
    const DxuiWizardPage  * page = GetWizardPage (m_active);
    bool                    last = IsLastPage();



    m_backEnabled   = !m_history.empty() && (page == nullptr || page->HasBack());
    m_nextEnabled   = (page == nullptr) || page->IsNextEnabled();
    m_cancelVisible = !last;
    m_nextText      = last ? kpszFinish : kpszNext;

    if (m_back != nullptr)
    {
        m_back->SetEnabled (m_backEnabled);
        m_back->SetVisible (page == nullptr || page->HasBack());
    }

    if (m_next != nullptr)
    {
        m_next->SetEnabled (m_nextEnabled);
        m_next->SetLabel   (m_nextText);
    }

    if (m_cancel != nullptr)
    {
        m_cancel->SetVisible (m_cancelVisible);
    }

    Invalidate();
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnActivePageChanged
//
//  Returns Next for focus to fall back to.
//
////////////////////////////////////////////////////////////////////////////////

IDxuiControl * DxuiWizard::OnActivePageChanged (int index)
{
    UNREFERENCED_PARAMETER (index);

    RefreshButtons();

    return m_next;
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnPageRegistered
//
//  A wizard page reports changes to its Next enabling, and the Next button
//  follows them.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiWizard::OnPageRegistered (DxuiPropertyPage * page)
{
    DxuiWizardPage  * wizardPage = dynamic_cast<DxuiWizardPage *> (page);



    if (wizardPage != nullptr)
    {
        wizardPage->SetOnNextEnabledChanged ([this] () { RefreshButtons(); });
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  LayoutChrome
//
//  The step list runs down the left above the button row. The page area is
//  to its right, inset by the edge pad. The buttons sit along the bottom:
//  Back and Next side by side, then the standard gap, then Cancel at the
//  right edge.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiWizard::LayoutChrome (
    const RECT           & boundsPx,
    const DxuiDpiScaler  & scaler,
    RECT                 & outStepListPx,
    RECT                 & outPageAreaPx,
    RECT                 & outBackPx,
    RECT                 & outNextPx,
    RECT                 & outCancelPx)
{
    int  pad     = scaler.ToPx (DxuiButtonRow::kEdgePadDip);
    int  gap     = scaler.ToPx (DxuiButtonRow::kGapDip);
    int  rowH    = scaler.ToPx (DxuiButtonRow::kRowHeightDip);
    int  stepW   = scaler.ToPx (kStepListWidthDip);
    int  btnW    = scaler.ToPx (DxuiButtonRow::kButtonWidthDip);
    int  btnH    = scaler.ToPx (DxuiButtonRow::kButtonHeightDip);
    int  btnTop  = boundsPx.bottom - pad - btnH;
    int  right   = boundsPx.right  - pad;



    outStepListPx = { boundsPx.left, boundsPx.top, boundsPx.left + stepW, boundsPx.bottom - rowH };
    outPageAreaPx = { boundsPx.left + stepW + pad, boundsPx.top + pad, boundsPx.right - pad, boundsPx.bottom - rowH - pad };

    outCancelPx = { right - btnW, btnTop, right, btnTop + btnH };
    outNextPx   = { outCancelPx.left - gap - btnW, btnTop, outCancelPx.left - gap, btnTop + btnH };
    outBackPx   = { outNextPx.left - btnW, btnTop, outNextPx.left, btnTop + btnH };
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetStepRowPx
//
//  Rows run down the step list from its top edge pad, one row per step.
//
////////////////////////////////////////////////////////////////////////////////

RECT DxuiWizard::GetStepRowPx (const RECT & stepListPx, const DxuiDpiScaler & scaler, int step)
{
    int  pad  = scaler.ToPx (DxuiButtonRow::kEdgePadDip);
    int  rowH = scaler.ToPx (kStepRowHeightDip);
    int  top  = stepListPx.top + pad + step * rowH;



    return RECT { stepListPx.left, top, stepListPx.right, top + rowH };
}





////////////////////////////////////////////////////////////////////////////////
//
//  Layout
//
////////////////////////////////////////////////////////////////////////////////

void DxuiWizard::Layout (const RECT & boundsPx, const DxuiDpiScaler & scaler)
{
    RECT  pageArea = {};
    RECT  back     = {};
    RECT  next     = {};
    RECT  cancel   = {};



    SetBounds (boundsPx);

    m_lastBoundsPx = boundsPx;
    m_lastScaler   = scaler;
    m_haveLayout   = true;

    LayoutChrome (boundsPx, scaler, m_stepListPx, pageArea, back, next, cancel);
    LayoutPages  (pageArea, scaler);

    if (m_back != nullptr)
    {
        m_back->Layout   (back,   scaler);
        m_next->Layout   (next,   scaler);
        m_cancel->Layout (cancel, scaler);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetChromeSizePx
//
//  The step list and the page inset on both sides across; the inset twice
//  and the button row down.
//
////////////////////////////////////////////////////////////////////////////////

SIZE DxuiWizard::GetChromeSizePx (const DxuiDpiScaler & scaler) const
{
    int  pad   = scaler.ToPx (DxuiButtonRow::kEdgePadDip);
    int  rowH  = scaler.ToPx (DxuiButtonRow::kRowHeightDip);
    int  stepW = scaler.ToPx (kStepListWidthDip);



    return SIZE { stepW + pad + pad, pad + pad + rowH };
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnDialogTick
//
//  Ticks the controls, so an animated one such as DxuiProgressBar moves.
//  The window repaints after every tick.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiWizard::OnDialogTick()
{
    Tick ((int64_t) GetTickCount64());
}





////////////////////////////////////////////////////////////////////////////////
//
//  Paint
//
////////////////////////////////////////////////////////////////////////////////

void DxuiWizard::Paint (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme)
{
    PaintStepList (painter, text, theme);

    DxuiPagedWindow::Paint (painter, text, theme);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PaintStepList
//
//  A divider down the column's right edge and one row per step. The current
//  page's step is bold with an accent bar at its left; earlier steps are in
//  the normal text color and later ones dimmed.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiWizard::PaintStepList (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme)
{
    HRESULT                 hr       = S_OK;
    const DxuiWizardPage  * page     = GetWizardPage (m_active);
    int                     current  = (page != nullptr) ? page->GetStep() : 0;
    float                   line     = (float) std::max (1, m_lastScaler.ToPx (1));
    float                   barW     = m_lastScaler.ToPxf ((float) kStepBarWidthDip);
    float                   textPad  = m_lastScaler.ToPxf ((float) kStepTextPadDip);
    float                   fontPx   = m_lastScaler.ToPxf (DxuiTheme::kBodySizeDip);
    RECT                    row      = {};
    uint32_t                argb     = 0;
    DxuiFontWeight          weight   = DxuiFontWeight::Normal;
    int                     i        = 0;



    if (!m_haveLayout)
    {
        return;
    }

    painter.FillRect ((float) m_stepListPx.right - line,
                      (float) m_stepListPx.top,
                      line,
                      (float) (m_stepListPx.bottom - m_stepListPx.top),
                      theme.Divider());

    for (i = 0; i < (int) m_steps.size(); ++i)
    {
        row    = GetStepRowPx (m_stepListPx, m_lastScaler, i);
        argb   = (i <= current) ? theme.Foreground() : theme.ForegroundMuted();
        weight = (i == current) ? DxuiFontWeight::Bold : DxuiFontWeight::Normal;

        if (i == current)
        {
            painter.FillRect ((float) row.left, (float) row.top, barW, (float) (row.bottom - row.top), theme.Accent());
        }

        hr = text.DrawString (m_steps[(size_t) i].c_str(),
                              (float) row.left + textPad,
                              (float) row.top,
                              (float) (row.right - row.left) - textPad - line,
                              (float) (row.bottom - row.top),
                              argb,
                              fontPx,
                              DxuiTheme::GetUiFace(),
                              DxuiTextHAlign::Left,
                              DxuiTextVAlign::Center,
                              weight,
                              false);
        IGNORE_RETURN_VALUE (hr, S_OK);
    }
}
