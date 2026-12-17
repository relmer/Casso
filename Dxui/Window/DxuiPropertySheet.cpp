#include "Pch.h"

#include "DxuiPropertySheet.h"
#include "DxuiPropertyPage.h"

#include "Render/IDxuiTextRenderer.h"
#include "Theme/DxuiTheme.h"
#include "Widgets/DxuiButton.h"
#include "Window/DxuiButtonRow.h"



static constexpr int  s_kTabStripHeightDip = 36;
static constexpr int  s_kContentPadDip     = DxuiButtonRow::kEdgePadDip;   // page inset





////////////////////////////////////////////////////////////////////////////////
//
//  ~DxuiPropertySheet
//
//  The tab strip, the buttons and the pages are in the window's tree, so the
//  window goes before they do.
//
////////////////////////////////////////////////////////////////////////////////

DxuiPropertySheet::~DxuiPropertySheet()
{
    DestroyBackend();
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnCreate
//
//  Let the subclass add its pages, then build the tab strip (from the page
//  titles) and the OK / Cancel / Apply row. Cancel is the IDCANCEL button
//  (auto-closes); OK applies every dirty page then closes; Apply applies
//  without closing and is enabled only while a page is dirty.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiPropertySheet::OnCreate()
{
    std::vector<DxuiTabStrip::Tab>  tabs;



    OnBuildPages();

    m_tabs = CreateChild<DxuiTabStrip>();
    BuildTabList (tabs);

    m_tabs->SetTabs    (std::move (tabs));
    m_tabs->SetSelected (0);
    // The tab strip reports a tab position; map it back to a page index since a
    // hidden page has no tab (tab position != page index once anything hides).
    m_tabs->SetOnChange ([this] (int tabIndex)
    {
        int  page = PageIndexOfTab (tabIndex);
        if (page >= 0) { SetActivePage (page); }
    });

    m_ok     = CreateChild<DxuiButton> (m_okText);
    m_cancel = CreateChild<DxuiButton> (L"Cancel");
    m_apply  = CreateChild<DxuiButton> (L"Apply");

    m_ok->SetCommandId     (IDOK);
    m_ok->SetEnabled       (m_confirmable);
    m_cancel->SetCommandId (IDCANCEL);
    m_apply->SetCommandId  (DxuiButtonRow::kApplyCommandId);

    // Honor a pre-Create SetApplyVisible(false): a plain [OK][Cancel] sheet.
    m_apply->SetVisible (m_applyVisible);

    // Route the row through the commit hooks. OK closes only on hr == S_OK;
    // Apply commits without closing; Cancel runs OnCancel then closes. Cancel
    // is wired explicitly (not left to the dialog auto-wire) so OnCancel fires
    // on both the button and Escape (which triggers the IDCANCEL button).
    m_ok->SetOnClick     ([this] () { if (m_confirmable && OnOk() == S_OK) { EndDialog (IDOK); } });
    m_apply->SetOnClick  ([this] () { (void) OnApply(); RefreshApplyEnabled(); });
    m_cancel->SetOnClick ([this] () { OnCancel(); EndDialog (IDCANCEL); });

    SetActivePage      (0);
    RefreshApplyEnabled();
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnApply / OnOk / OnCancel
//
//  Default commit hooks. OnApply applies every dirty page and reports S_FALSE
//  (veto -> keep open) if a page blocks; OnOk defers to OnApply; OnCancel is a
//  no-op. Subclasses override to run a cross-cutting commit / revert.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DxuiPropertySheet::OnApply()
{
    return TryApplyAllDirtyPages() ? S_OK : S_FALSE;
}


HRESULT DxuiPropertySheet::OnOk()
{
    return OnApply();
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnCancel
//
////////////////////////////////////////////////////////////////////////////////

void DxuiPropertySheet::OnCancel()
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetPageVisible / IsPageVisible
//
//  Adds or removes a page from the sheet entirely -- its tab disappears, not
//  merely its content.
//
//  This is how a page that does not apply to the current machine is dropped: a
//  Disk page on a machine with no controller should not offer a tab at all.
//
//  PRESENCE is tracked separately from the page's own visible flag, because
//  the two answer different questions. Presence means "this page exists for
//  this machine"; visibility means "this page is the one showing right now".
//  Collapsing them would make activating a page resurrect a tab that was
//  deliberately removed.
//
//  Hiding the ACTIVE page moves the selection to the first present one, so the
//  sheet is never left showing nothing.
//
//  The relayout is skipped before the first Layout, and the pending change is
//  honored when Layout first runs -- so a caller may configure page visibility
//  before the sheet has ever been laid out.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiPropertySheet::SetPageVisible (int pageIndex, bool visible)
{
    bool  inRange = (pageIndex >= 0 && pageIndex < (int) m_present.size());
    int   first   = 0;



    // Out of range and already-in-that-state are both nothing to do. The
    // range test has to come first: it is what makes the lookup safe.
    if (inRange && m_present[(size_t) pageIndex] != visible)
    {
        m_present[(size_t) pageIndex] = visible;

        // A hidden page can neither hold a tab nor be shown.
        if (!visible)
        {
            m_pages[(size_t) pageIndex]->SetVisible (false);

            if (m_active == pageIndex)
            {
                first    = GetFirstPresentPage();
                m_active = (first >= 0) ? first : 0;
            }
        }

        // Relayout so the strip drops / regrows the tab and the active page
        // fills the content area. Before the first Layout there is nothing to
        // reflow; the pending change is honored when Layout first runs.
        if (m_haveLayout)
        {
            Layout (m_lastBoundsPx, m_lastScaler);
        }

        SetActivePage (m_active);
        Invalidate();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  IsPageVisible
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiPropertySheet::IsPageVisible (int pageIndex) const
{
    // Short-circuit order is load-bearing: the range tests guard the lookup.
    return (pageIndex >= 0
            && pageIndex < (int) m_present.size()
            && m_present[(size_t) pageIndex]);
}





////////////////////////////////////////////////////////////////////////////////
//
//  FindTabOfPage
//
////////////////////////////////////////////////////////////////////////////////

const DxuiTabStrip::Tab * DxuiPropertySheet::FindTabOfPage (int pageIndex) const
{
    const DxuiTabStrip::Tab *  found = nullptr;
    int                        tab   = TabIndexOfPage (pageIndex);



    if (m_tabs != nullptr && tab >= 0 && tab < (int) m_tabs->GetTabs().size())
    {
        found = &m_tabs->GetTabs()[(size_t) tab];
    }

    return found;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetFirstPresentPage / TabIndexOfPage / PageIndexOfTab / BuildTabList
//
//  A page is "present" when it has a tab. Because hidden pages are skipped, a
//  page index (registration order) differs from its tab position once any page
//  is hidden -- these map between the two spaces.
//
////////////////////////////////////////////////////////////////////////////////

int DxuiPropertySheet::GetFirstPresentPage() const
{
    int  found = -1;
    int  i     = 0;



    for (i = 0; i < (int) m_pages.size() && found < 0; ++i)
    {
        if (m_present[(size_t) i]) { found = i; }
    }

    return found;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TabIndexOfPage
//
////////////////////////////////////////////////////////////////////////////////

int DxuiPropertySheet::TabIndexOfPage (int pageIndex) const
{
    int  found = -1;
    int  tab   = 0;
    int  i     = 0;



    for (i = 0; i < (int) m_pages.size() && found < 0; ++i)
    {
        if (!m_present[(size_t) i]) { continue; }

        if (i == pageIndex) { found = tab; }
        else                { ++tab;       }
    }

    return found;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PageIndexOfTab
//
////////////////////////////////////////////////////////////////////////////////

int DxuiPropertySheet::PageIndexOfTab (int tabIndex) const
{
    int  found = -1;
    int  tab   = 0;
    int  i     = 0;



    for (i = 0; i < (int) m_pages.size() && found < 0; ++i)
    {
        if (!m_present[(size_t) i]) { continue; }

        if (tab == tabIndex) { found = i; }
        else                 { ++tab;     }
    }

    return found;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BuildTabList
//
////////////////////////////////////////////////////////////////////////////////

void DxuiPropertySheet::BuildTabList (std::vector<DxuiTabStrip::Tab> & out) const
{
    int  i = 0;



    out.clear();
    out.reserve (m_pages.size());
    for (i = 0; i < (int) m_pages.size(); ++i)
    {
        DxuiTabStrip::Tab  tab;

        if (!m_present[(size_t) i]) { continue; }

        tab.label = m_pages[(size_t) i]->GetTitle();
        out.push_back (std::move (tab));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnDialogTabSwitch
//
//  Ctrl+Tab / Ctrl+Shift+Tab: cycle to the next / previous page, wrapping.
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiPropertySheet::OnDialogTabSwitch (bool backward)
{
    std::vector<int>  present;
    int               i      = 0;
    int               pos    = 0;
    int               count  = 0;
    bool              cycled = false;



    for (i = 0; i < (int) m_pages.size(); ++i)
    {
        if (m_present[(size_t) i]) { present.push_back (i); }
    }

    count = (int) present.size();

    // A single page has nowhere to cycle to, so leave the key unhandled and
    // let the dialog do whatever it does with an unclaimed Ctrl+Tab.
    if (count > 1)
    {
        // Cycle among present pages only (a hidden page has no tab to land on).
        for (i = 0; i < count; ++i)
        {
            if (present[(size_t) i] == m_active) { pos = i; break; }
        }

        pos = backward ? (pos - 1 + count) % count
                       : (pos + 1) % count;

        SetActivePage (present[(size_t) pos]);
        cycled = true;
    }

    return cycled;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetConfirmable
//
////////////////////////////////////////////////////////////////////////////////

void DxuiPropertySheet::SetConfirmable (bool confirmable)
{
    m_confirmable = confirmable;

    if (m_ok != nullptr)
    {
        m_ok->SetEnabled (confirmable);
    }

    RefreshApplyEnabled();
}





////////////////////////////////////////////////////////////////////////////////
//
//  RefreshApplyEnabled
//
//  Apply is enabled iff at least one page is dirty.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiPropertySheet::RefreshApplyEnabled()
{
    bool  anyDirty = false;



    for (DxuiPropertyPage * page : m_pages)
    {
        if (page->IsDirty())
        {
            anyDirty = true;
            break;
        }
    }

    if (m_apply != nullptr)
    {
        m_apply->SetEnabled (anyDirty && m_confirmable);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  TryApplyAllDirtyPages
//
//  Commits every dirty page in order. A page whose OnApply() returns false
//  blocks the operation: that page becomes active and the method returns
//  false (so OK does not close). A veto is a supported outcome, not an
//  error -- hence the Try name and bool rather than an HRESULT. On success
//  each committed page is marked clean and Apply is disabled.
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiPropertySheet::TryApplyAllDirtyPages()
{
    bool    ok = true;
    size_t  i  = 0;



    for (i = 0; i < m_pages.size(); ++i)
    {
        DxuiPropertyPage * page = m_pages[i];

        if (!page->IsDirty())
        {
            continue;
        }

        if (!page->OnApply())
        {
            SetActivePage ((int) i);
            ok = false;
            break;
        }

        page->MarkDirty (false);
    }

    if (ok)
    {
        RefreshApplyEnabled();
    }

    return ok;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LayoutTabRects
//
//  Sizes each tab to its label: the measured label width plus
//  DxuiTabStrip::kLabelPadXDip on both sides, rounded up to whole pixels.
//  The label is drawn that far in from the tab's left edge, so the same pad
//  on the right makes the space equal on both sides. Visible tabs run edge
//  to edge from the strip's left pad and span the strip's full height; a
//  hidden tab gets an empty rect and moves nothing.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiPropertySheet::LayoutTabRects (
    const RECT                     & stripPx,
    const DxuiDpiScaler            & scaler,
    std::span<const DxuiSheetTab>    tabs,
    std::span<RECT>                  outRects)
{
    float  padX = scaler.ToPxf (DxuiTabStrip::kLabelPadXDip);
    int    x    = stripPx.left + scaler.ToPx (s_kContentPadDip);
    int    w    = 0;
    int    i    = 0;



    for (i = 0; i < (int) tabs.size(); ++i)
    {
        const DxuiSheetTab  & tab = tabs[(size_t) i];

        outRects[(size_t) i] = {};

        if (!tab.isVisible)
        {
            continue;
        }

        w = (int) std::ceil (scaler.ToPxf (tab.labelWidthDip) + padX * 2.0f);

        outRects[(size_t) i] = { x, stripPx.top, x + w, stripPx.bottom };
        x += w;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  MeasureTabLabelDip
//
//  Measures a tab label in the font DxuiTabStrip draws it in, at the
//  semibold weight of a selected tab, so a tab fits its label whether or
//  not it is selected.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DxuiPropertySheet::MeasureTabLabelDip (
    IDxuiTextRenderer   & text,
    const std::wstring  & label,
    float               & outWidthDip)
{
    HRESULT  hr        = S_OK;
    float    heightDip = 0.0f;



    outWidthDip = 0.0f;

    hr = text.MeasureStringWeighted (label.c_str(), DxuiTabStrip::kLabelFontDip, DxuiTabStrip::GetLabelFace(), DxuiFontWeight::SemiBold, outWidthDip, heightDip);
    CHRA (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MeasureTabs
//
//  One entry per page, in registration order: the page's label width (zero
//  when there is no text renderer yet, or the measure fails, which leaves
//  the tab at its minimum width) and whether the page has a tab.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiPropertySheet::MeasureTabs (std::vector<DxuiSheetTab> & out) const
{
    HRESULT              hr   = S_OK;
    IDxuiTextRenderer  * text = GetTextRenderer();
    int                  i    = 0;



    out.assign (m_pages.size(), DxuiSheetTab {});

    for (i = 0; i < (int) m_pages.size(); ++i)
    {
        DxuiSheetTab  & tab = out[(size_t) i];

        tab.isVisible = m_present[(size_t) i];

        if (text == nullptr || !tab.isVisible)
        {
            continue;
        }

        hr = MeasureTabLabelDip (*text, m_pages[(size_t) i]->GetTitle(), tab.labelWidthDip);
        IGNORE_RETURN_VALUE (hr, S_OK);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Layout
//
//  The tab strip occupies a fixed top strip; the OK / Cancel / Apply row a
//  fixed bottom strip (right-aligned, registration order left-to-right);
//  the active page fills the inset remainder. The host lays the window out
//  in physical pixels below its own caption.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiPropertySheet::Layout (const RECT & boundsPx, const DxuiDpiScaler & scaler)
{
    int   pad     = scaler.ToPx (s_kContentPadDip);
    int   tabH    = scaler.ToPx (s_kTabStripHeightDip);
    int   rowH    = scaler.ToPx (DxuiButtonRow::kRowHeightDip);
    RECT  page    = boundsPx;
    int   i       = 0;



    SetBounds (boundsPx);

    // Remember the last Layout inputs so SetPageVisible can reflow the strip
    // live (drop / regrow a tab) without waiting for the next window resize.
    m_lastBoundsPx = boundsPx;
    m_lastScaler   = scaler;
    m_haveLayout   = true;
    m_tabsMeasured = GetTextRenderer() != nullptr;

    if (m_tabs != nullptr)
    {
        RECT                            strip   = { boundsPx.left, boundsPx.top, boundsPx.right, boundsPx.top + tabH };
        std::vector<DxuiTabStrip::Tab>  tabs;
        std::vector<DxuiSheetTab>       measure;
        std::vector<RECT>               rects;
        int                             tab     = 0;



        // DxuiTabStrip does not lay out its own tabs -- the caller owns each
        // tab's rect. Size each to its label; only present pages get a tab.
        BuildTabList (tabs);
        MeasureTabs  (measure);
        rects.resize (measure.size());
        LayoutTabRects (strip, scaler, measure, rects);

        for (i = 0; i < (int) measure.size(); ++i)
        {
            if (!measure[(size_t) i].isVisible)
            {
                continue;
            }

            tabs[(size_t) tab].rect = rects[(size_t) i];
            ++tab;
        }

        m_tabs->SetTabs     (std::move (tabs));
        m_tabs->SetSelected (TabIndexOfPage (m_active));
        m_tabs->Layout      (strip, scaler);
    }

    page.top     = boundsPx.top + tabH;
    page.bottom -= rowH;
    page.left   += pad;
    page.top    += pad;
    page.right  -= pad;
    page.bottom -= pad;

    LayoutPages (page, scaler);

    // Button row, right-aligned along the bottom in the canonical order
    // (OK, Cancel, Apply; Apply omitted when hidden). OK may carry a custom
    // width so a longer label ("OK (reboot)") fits without clipping. The
    // stable sort by StandardRank enforces the standard order regardless of
    // how the buttons happen to be registered.
    {
        struct Slot { DxuiButton * btn; int widthDip; int commandId; };

        int   okW    = (m_okWidthDip > 0) ? m_okWidthDip : DxuiButtonRow::kButtonWidthDip;
        Slot  all[3] = { { m_ok,     okW,                            IDOK },
                         { m_cancel, DxuiButtonRow::kButtonWidthDip,  IDCANCEL },
                         { m_apply,  DxuiButtonRow::kButtonWidthDip,  DxuiButtonRow::kApplyCommandId } };
        Slot  vis[3]   = {};
        int   visW[3]  = {};
        RECT  rects[3] = {};
        int   n        = 0;

        for (i = 0; i < 3; ++i)
        {
            if (all[i].btn == nullptr)                    { continue; }
            if (all[i].btn == m_apply && !m_applyVisible) { continue; }

            vis[n++] = all[i];
        }

        std::stable_sort (vis, vis + n, [] (const Slot & a, const Slot & b)
                          {
                              return DxuiButtonRow::GetStandardRank (a.commandId) <
                                     DxuiButtonRow::GetStandardRank (b.commandId);
                          });

        for (i = 0; i < n; ++i)
        {
            visW[i] = vis[i].widthDip;
        }

        DxuiButtonRow::LayoutRightGroup (boundsPx, scaler,
                                         std::span<const int> (visW,  (size_t) n),
                                         std::span<RECT>      (rects, (size_t) n));

        for (i = 0; i < n; ++i)
        {
            vis[i].btn->Layout (rects[i], scaler);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ComputeMaxClientSizePx
//
//  The client is the caption, the tab strip, the page inset, the content,
//  the inset again and the button row from top to bottom, and the inset,
//  the content and the inset across. The design size is the floor.
//
////////////////////////////////////////////////////////////////////////////////

SIZE DxuiPropertySheet::ComputeMaxClientSizePx (
    const SIZE           & designPx,
    const SIZE           & contentPx,
    int                    captionPx,
    const DxuiDpiScaler  & scaler)
{
    int  pad      = scaler.ToPx (s_kContentPadDip);
    int  tabH     = scaler.ToPx (s_kTabStripHeightDip);
    int  rowH     = scaler.ToPx (DxuiButtonRow::kRowHeightDip);
    int  contentW = pad + contentPx.cx + pad;
    int  contentH = captionPx + tabH + pad + contentPx.cy + pad + rowH;



    return SIZE { std::max (designPx.cx, (LONG) contentW), std::max (designPx.cy, (LONG) contentH) };
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetTabsWidthPx
//
//  The strip width every tab fits in: the tabs edge to edge with the
//  content pad on both sides.
//
////////////////////////////////////////////////////////////////////////////////

int DxuiPropertySheet::GetTabsWidthPx() const
{
    std::vector<DxuiSheetTab>  measure;
    std::vector<RECT>          rects;
    int                        right = 0;
    size_t                     i     = 0;



    MeasureTabs (measure);
    rects.resize (measure.size());
    LayoutTabRects ({ 0, 0, 0, 0 }, m_lastScaler, measure, rects);

    for (i = 0; i < rects.size(); ++i)
    {
        right = std::max (right, (int) rects[i].right);
    }

    return right + m_lastScaler.ToPx (s_kContentPadDip);
}





////////////////////////////////////////////////////////////////////////////////
//
//  TryGetMaxTrackSizePx
//
//  The largest client size, widened to fit every tab: a sheet whose tabs
//  scroll at its opening width can be dragged wider until every tab fits.
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiPropertySheet::TryGetMaxTrackSizePx (SIZE & outSizePx) const
{
    if (!DxuiPagedWindow::TryGetMaxTrackSizePx (outSizePx))
    {
        return false;
    }

    outSizePx.cx = std::max (outSizePx.cx, (LONG) GetTabsWidthPx());
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetApplyVisible / SetOkText / SetOkWidthDip
//
//  Button-row customization. The button-property updates take effect
//  immediately; the row's positions reflow on the next Layout (i.e. the
//  next resize), so callers set visibility / OK width before Show and use
//  the OK relabel only within a pre-sized button.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiPropertySheet::SetApplyVisible (bool visible)
{
    m_applyVisible = visible;
    if (m_apply != nullptr)
    {
        m_apply->SetVisible (visible);
    }

    if (IsCreated())
    {
        Invalidate();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetOkText
//
////////////////////////////////////////////////////////////////////////////////

void DxuiPropertySheet::SetOkText (std::wstring text)
{
    m_okText = std::move (text);
    if (m_ok != nullptr)
    {
        m_ok->SetLabel (m_okText);
    }

    if (IsCreated())
    {
        Invalidate();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetOkWidthDip
//
////////////////////////////////////////////////////////////////////////////////

void DxuiPropertySheet::SetOkWidthDip (int widthDip)
{
    m_okWidthDip = widthDip;

    //  The button row applies the width at layout. A repaint alone does not
    //  resize the button.
    if (m_haveLayout)
    {
        Layout (m_lastBoundsPx, m_lastScaler);
    }

    if (IsCreated())
    {
        Invalidate();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnPageRegistered
//
//  Routes the page's dirty notifications to the Apply button and gives it a
//  tab.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiPropertySheet::OnPageRegistered (DxuiPropertyPage * page)
{
    page->SetOnDirtyChanged ([this] () { RefreshApplyEnabled(); });
    m_present.push_back (true);
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnActivePageChanged
//
//  Selects the page's tab and returns the tab strip for focus to fall back
//  to. The tab index is looked up from the page index rather than assumed
//  equal, because hidden pages have no tab and the two numberings diverge as
//  soon as one page is hidden.
//
////////////////////////////////////////////////////////////////////////////////

IDxuiControl * DxuiPropertySheet::OnActivePageChanged (int index)
{
    if (m_tabs != nullptr)
    {
        m_tabs->SetSelected (TabIndexOfPage (index));
    }

    return m_tabs;
}





////////////////////////////////////////////////////////////////////////////////
//
//  IsPageSized
//
//  Only a page with a tab counts toward the size limits.
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiPropertySheet::IsPageSized (int pageIndex) const
{
    return IsPageVisible (pageIndex);
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetChromeSizePx
//
//  The page inset on both sides across; the tab strip, the inset twice and
//  the button row down, as in ComputeMaxClientSizePx.
//
////////////////////////////////////////////////////////////////////////////////

SIZE DxuiPropertySheet::GetChromeSizePx (const DxuiDpiScaler & scaler) const
{
    int  pad  = scaler.ToPx (s_kContentPadDip);
    int  tabH = scaler.ToPx (s_kTabStripHeightDip);
    int  rowH = scaler.ToPx (DxuiButtonRow::kRowHeightDip);



    return SIZE { pad + pad, tabH + pad + pad + rowH };
}





////////////////////////////////////////////////////////////////////////////////
//
//  Paint
//
//  A layout before the window had a text renderer sized every tab to its
//  minimum, so the first frame drew the strip without its scroll arrows and
//  the tabs moved on the next layout. It is laid out again, measured, before
//  anything is drawn.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiPropertySheet::Paint (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme)
{
    if (m_haveLayout && !m_tabsMeasured && GetTextRenderer() != nullptr)
    {
        Layout (m_lastBoundsPx, m_lastScaler);
    }

    DxuiPagedWindow::Paint (painter, text, theme);
}
