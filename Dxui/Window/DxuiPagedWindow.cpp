#include "Pch.h"

#include "DxuiPagedWindow.h"
#include "DxuiPropertyPage.h"

#include "Render/IDxuiTextRenderer.h"
#include "Theme/DxuiTheme.h"
#include "Window/DxuiButtonRow.h"



static constexpr int  s_kContentPadDip     = DxuiButtonRow::kEdgePadDip;   // page inset
static constexpr int  s_kScrollbarWidthDip = 10;    // sits in the right-hand page inset
static constexpr int  s_kScrollbarInsetDip = 3;     // from the window's right edge
static constexpr int  s_kScrollMinThumbPx  = 16;
static constexpr int  s_kScrollLineDip     = 40;    // one arrow click or wheel line
static constexpr int  s_kWheelLines        = 3;     // lines per wheel notch





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiPagedWindow
//
//  The scrollbar moves the pages.
//
////////////////////////////////////////////////////////////////////////////////

DxuiPagedWindow::DxuiPagedWindow()
{
    m_scrollbar.SetOnScroll ([this] (int sbCode, int pos)
    {
        UNREFERENCED_PARAMETER (sbCode);
        SetPageScrollPos (pos);
    });
}





////////////////////////////////////////////////////////////////////////////////
//
//  ~DxuiPagedWindow
//
//  The pages are in the window's tree, so the window goes before they do.
//
////////////////////////////////////////////////////////////////////////////////

DxuiPagedWindow::~DxuiPagedWindow()
{
    DestroyBackend();
}





////////////////////////////////////////////////////////////////////////////////
//
//  RegisterPage
//
//  Records a page (added via CreatePage), starts it hidden except the
//  first, routes its content-height changes to the scroll range, and calls
//  OnPageRegistered for the subclass's wiring.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiPagedWindow::RegisterPage (DxuiPropertyPage * page)
{
    HRESULT  hr = S_OK;



    CBRA (page != nullptr);

    page->SetVisible                (m_pages.empty());
    page->SetOnContentHeightChanged ([this, page] () { OnPageContentHeightChanged (page); });
    page->SetOnRevealRequested      ([this, page] (const RECT & rectPx) { OnPageRevealRequested (page, rectPx); });
    m_pages.push_back (page);

    OnPageRegistered (page);

Error:
    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetActivePage
//
//  Switches which page is showing: exactly one visible, the subclass's chrome
//  synced (OnActivePageChanged), and the page notified.
//
//  Visibility is set on EVERY page rather than just the outgoing and incoming
//  ones. It costs a short loop and makes the invariant unconditional -- there
//  is no state from which two pages can both be visible, however the sheet got
//  there.
//
//  OnActivated fires AFTER the visibility flip, so a page that refreshes its
//  contents on activation is already visible when it does so.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiPagedWindow::SetActivePage (int index)
{
    HRESULT         hr        = S_OK;
    size_t          i         = 0;
    int             pageCount = 0;
    IDxuiControl  * fallback  = nullptr;



    pageCount = (int) m_pages.size();
    CBRA (index >= 0 && index < pageCount);

    m_active = index;

    for (i = 0; i < m_pages.size(); ++i)
    {
        m_pages[i]->SetVisible ((int) i == index);
    }

    fallback = OnActivePageChanged (index);

    m_pages[(size_t) index]->OnActivated();

    // Every page opens at its top. The pages share one scroll position, and
    // the previous page's offset means nothing on this one; the scroll range
    // is this page's own, since one page's content can be taller than
    // another's.
    m_scrollPosPx = 0;

    if (m_haveLayout)
    {
        LayoutPages (m_pageAreaPx, m_lastScaler);
    }

    //  THE TAB ORDER IS A SNAPSHOT AND HAS JUST GONE STALE.
    //
    //  DxuiFocusManager::Rebuild walks the visible subtree, and the only other
    //  call to it is in BeginDialogMode -- so without this the order stays
    //  whatever it was when the sheet opened: the controls of page 0, forever.
    //  Every other page's controls were absent from it, and page 0's remained
    //  in it after being hidden, which meant Tab on any other tab landed on a
    //  control the user could not see and Space then operated it. Observed as
    //  a machine dropdown opening from the Screenshots tab.
    //
    //  Focus falls back to the control OnActivePageChanged returns: the tab
    //  strip in a property sheet, which is where the user's attention already
    //  is, having just changed tabs.
    RefreshFocusOrder (fallback);

    Invalidate();

Error:
    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  IndexOfPage
//
////////////////////////////////////////////////////////////////////////////////

int DxuiPagedWindow::IndexOfPage (const DxuiPropertyPage * page) const
{
    int  found = -1;
    int  i     = 0;



    for (i = 0; i < (int) m_pages.size() && found < 0; ++i)
    {
        if (m_pages[(size_t) i] == page) { found = i; }
    }

    return found;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LayoutPages
//
//  Lays out every page, not just the active one: SetActivePage only toggles
//  visibility (no relayout), so a page that has never been the active page
//  at Layout time would otherwise keep default {0,0} bounds and render
//  clipped at the top-left when first shown.
//
//  A window shorter than its design height gives the pages the height they
//  would have had at that size, shifted up by the scroll position, and shows
//  them through a viewport running from the tab strip to the button row. The
//  viewport spans the page insets as well as the page, so a control near an
//  edge keeps its focus rectangle; the scrollbar takes the right-hand inset.
//
//  A page that reports a content height taller than that is given its own
//  height and scrolls the same way. A page learns its height only by being
//  laid out, so when the first pass changes the scroll range, the pages are
//  placed a second time at the corrected position.
//
//  Each page is also told how wide its rect would be at the design width,
//  for a page that stretches with a wider window.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiPagedWindow::LayoutPages (const RECT & pageAreaPx, const DxuiDpiScaler & scaler)
{
    int   pad        = scaler.ToPx (s_kContentPadDip);
    int   barW       = scaler.ToPx (s_kScrollbarWidthDip);
    int   barInset   = scaler.ToPx (s_kScrollbarInsetDip);
    int   viewH      = pageAreaPx.bottom - pageAreaPx.top;
    int   deficit    = 0;
    int   placedPos  = 0;
    bool  wasScroll  = false;
    RECT  client     = {};



    m_pageAreaPx        = pageAreaPx;
    m_designPageWidthPx = 0;

    if (m_designHeightDip > 0 && IsCreated() && GetClientRect (GetHwnd(), &client) != FALSE)
    {
        deficit = scaler.ToPx (m_designHeightDip) - (client.bottom - client.top);
    }

    // The page area is the client less fixed insets, so at the design width
    // it is narrower by the same amount the client is.
    if (m_designWidthDip > 0 && IsCreated() && GetClientRect (GetHwnd(), &client) != FALSE)
    {
        m_designPageWidthPx = (pageAreaPx.right - pageAreaPx.left) - ((client.right - client.left) - scaler.ToPx (m_designWidthDip));
    }

    m_designContentPx = viewH + std::max (deficit, 0);
    m_viewportPx      = { m_lastBoundsPx.left,
                          pageAreaPx.top    - pad,
                          m_lastBoundsPx.right - barW - barInset,
                          pageAreaPx.bottom + pad };

    m_isLayingOutPages = true;

    UpdateScrollRange();
    placedPos = m_scrollPosPx;
    wasScroll = m_scrollable;
    PlacePages (scaler);

    UpdateScrollRange();

    if (m_scrollPosPx != placedPos || m_scrollable != wasScroll)
    {
        PlacePages (scaler);
    }

    m_isLayingOutPages = false;

    ConfigureScrollbar (scaler);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PlacePages
//
//  Lays every page out at the current scroll position, each at the design
//  content height or its own content height, whichever is taller.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiPagedWindow::PlacePages (const DxuiDpiScaler & scaler)
{
    RECT    pageRect = m_pageAreaPx;
    size_t  i        = 0;



    pageRect.top = m_pageAreaPx.top - m_scrollPosPx;

    for (i = 0; i < m_pages.size(); ++i)
    {
        pageRect.bottom = pageRect.top + std::max (m_designContentPx, m_pages[i]->GetContentHeightPx());

        m_pages[i]->SetViewport      (m_scrollable ? &m_viewportPx : nullptr);
        m_pages[i]->SetDesignWidthPx (m_designPageWidthPx);
        m_pages[i]->Layout           (pageRect, scaler);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  UpdateScrollRange
//
//  The range is the active page's: the design content height, or the page's
//  own when that is taller. The position is clamped to it.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiPagedWindow::UpdateScrollRange()
{
    int  viewH    = m_pageAreaPx.bottom - m_pageAreaPx.top;
    int  activePx = 0;



    if (m_active >= 0 && m_active < (int) m_pages.size())
    {
        activePx = m_pages[(size_t) m_active]->GetContentHeightPx();
    }

    m_contentPx   = std::max (m_designContentPx, activePx);
    m_scrollable  = (m_contentPx > viewH);
    m_scrollPosPx = m_scrollable ? ClampScrollPos (m_scrollPosPx, m_contentPx, viewH) : 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ConfigureScrollbar
//
////////////////////////////////////////////////////////////////////////////////

void DxuiPagedWindow::ConfigureScrollbar (const DxuiDpiScaler & scaler)
{
    int             barW     = scaler.ToPx (s_kScrollbarWidthDip);
    int             barInset = scaler.ToPx (s_kScrollbarInsetDip);
    int             viewH    = m_pageAreaPx.bottom - m_pageAreaPx.top;
    DxuiScrollInfo  info;



    m_scrollbar.Configure (DxuiScrollbar::Orientation::Vertical, barW, s_kScrollMinThumbPx,
                           scaler.ToPx (s_kScrollLineDip));
    m_scrollbar.SetTrack  (RECT { m_lastBoundsPx.right - barW - barInset, m_viewportPx.top,
                                  m_lastBoundsPx.right - barInset,        m_viewportPx.bottom });

    info.fMask = SIF_RANGE | SIF_PAGE | SIF_POS;
    info.nMin  = 0;
    info.nMax  = m_scrollable ? m_contentPx : 0;
    info.nPage = (UINT) viewH;
    info.nPos  = m_scrollPosPx;
    m_scrollbar.SetScrollInfo (info);
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnPageContentHeightChanged
//
//  The active page grew or shrank outside a sheet layout: rows added, or a
//  section sliding open. The scroll range follows, and the pages are placed
//  again only when that moved the scroll position or turned scrolling on or
//  off. A change reported from inside LayoutPages is picked up there.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiPagedWindow::OnPageContentHeightChanged (const DxuiPropertyPage * page)
{
    int   oldPos    = m_scrollPosPx;
    bool  wasScroll = m_scrollable;



    if (m_isLayingOutPages || !m_haveLayout || IndexOfPage (page) != m_active)
    {
        return;
    }

    UpdateScrollRange();

    if (m_scrollPosPx != oldPos || m_scrollable != wasScroll)
    {
        m_isLayingOutPages = true;
        PlacePages (m_lastScaler);
        m_isLayingOutPages = false;
    }

    ConfigureScrollbar (m_lastScaler);
    Invalidate();
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnPageRevealRequested
//
//  The active page asked to show part of itself. Taken only outside a sheet
//  layout, since a reveal scrolls by laying the pages out again.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiPagedWindow::OnPageRevealRequested (const DxuiPropertyPage * page, const RECT & rectPx)
{
    if (m_isLayingOutPages || !m_scrollable || IndexOfPage (page) != m_active)
    {
        return;
    }

    SetPageScrollPos (GetScrollPosToReveal (m_scrollPosPx, rectPx, m_viewportPx));
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetPageScrollPos
//
////////////////////////////////////////////////////////////////////////////////

void DxuiPagedWindow::SetPageScrollPos (int posPx)
{
    int  viewH   = m_pageAreaPx.bottom - m_pageAreaPx.top;
    int  clamped = ClampScrollPos (posPx, m_contentPx, viewH);



    if (!m_scrollable || !m_haveLayout || clamped == m_scrollPosPx)
    {
        return;
    }

    m_scrollPosPx = clamped;
    LayoutPages (m_pageAreaPx, m_lastScaler);
    Invalidate();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ClampScrollPos
//
////////////////////////////////////////////////////////////////////////////////

int DxuiPagedWindow::ClampScrollPos (int posPx, int contentPx, int viewportPx)
{
    int  maxPos = std::max (contentPx - viewportPx, 0);



    return std::clamp (posPx, 0, maxPos);
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetScrollPosToReveal
//
//  Scrolling by d moves the target up by d, so a target below the viewport
//  needs d = bottom overshoot and one above it d = -(top undershoot). The top
//  edge wins for a target taller than the viewport, since that is where a
//  control's label and focus rectangle start.
//
////////////////////////////////////////////////////////////////////////////////

int DxuiPagedWindow::GetScrollPosToReveal (int posPx, const RECT & targetPx, const RECT & viewportPx)
{
    int  result = posPx;



    if (targetPx.bottom > viewportPx.bottom)
    {
        result = posPx + (targetPx.bottom - viewportPx.bottom);
    }

    if (targetPx.top - (result - posPx) < viewportPx.top)
    {
        result = posPx - (viewportPx.top - targetPx.top);
    }

    return result;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetMaxClientSizePx
//
//  Over every page IsPageSized accepts, as each was last laid out. The
//  caption is whatever the host put above the bounds the window was laid out
//  in. The content is inside the chrome, and the design size is the floor.
//
////////////////////////////////////////////////////////////////////////////////

SIZE DxuiPagedWindow::GetMaxClientSizePx() const
{
    SIZE    designPx  = {};
    SIZE    contentPx = {};
    SIZE    chromePx  = GetChromeSizePx (m_lastScaler);
    int     contentW  = 0;
    int     contentH  = 0;
    size_t  i         = 0;



    designPx.cx = m_designWidthDip  > 0 ? m_lastScaler.ToPx (m_designWidthDip)  : 0;
    designPx.cy = m_designHeightDip > 0 ? m_lastScaler.ToPx (m_designHeightDip) : 0;

    for (i = 0; i < m_pages.size(); ++i)
    {
        if (!IsPageSized ((int) i))
        {
            continue;
        }

        contentPx.cx = std::max ({ contentPx.cx, (LONG) m_pages[i]->GetContentWidthPx(), (LONG) m_pages[i]->GetMinContentWidthPx() });
        contentPx.cy = std::max (contentPx.cy, (LONG) m_pages[i]->GetContentHeightPx());
    }

    contentW = chromePx.cx + contentPx.cx;
    contentH = m_lastBoundsPx.top + chromePx.cy + contentPx.cy;

    return SIZE { std::max (designPx.cx, (LONG) contentW), std::max (designPx.cy, (LONG) contentH) };
}





////////////////////////////////////////////////////////////////////////////////
//
//  TryGetMaxClientSizePx
//
//  None until the pages have been laid out and reported their extents.
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiPagedWindow::TryGetMaxClientSizePx (SIZE & outSizePx) const
{
    if (!m_haveLayout)
    {
        return false;
    }

    outSizePx = GetMaxClientSizePx();
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TryGetMinClientSizePx
//
//  Wide enough for the widest page's minimum content width with the content
//  inset on both sides; no height limit beyond the fixed one.
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiPagedWindow::TryGetMinClientSizePx (SIZE & outSizePx) const
{
    int     widest = 0;
    int     pad    = m_lastScaler.ToPx (s_kContentPadDip);
    size_t  i      = 0;



    for (i = 0; i < m_pages.size(); ++i)
    {
        if (IsPageSized ((int) i))
        {
            widest = std::max (widest, m_pages[i]->GetMinContentWidthPx());
        }
    }

    if (!m_haveLayout || widest <= 0)
    {
        return false;
    }

    outSizePx = SIZE { pad + widest + pad, 0 };
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  IsPage / FindOwningPage
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiPagedWindow::IsPage (const IDxuiControl * ctl) const
{
    return std::find (m_pages.begin(), m_pages.end(), ctl) != m_pages.end();
}





////////////////////////////////////////////////////////////////////////////////
//
//  FindOwningPage
//
////////////////////////////////////////////////////////////////////////////////

DxuiPropertyPage * DxuiPagedWindow::FindOwningPage (const IDxuiControl * ctl) const
{
    const IDxuiControl  * node  = ctl;
    DxuiPropertyPage    * found = nullptr;
    size_t                i     = 0;



    for ( ; node != nullptr && found == nullptr; node = node->GetParent())
    {
        for (i = 0; i < m_pages.size() && found == nullptr; ++i)
        {
            if (m_pages[i] == node) { found = m_pages[i]; }
        }
    }

    return found;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Paint
//
//  The DxuiPanel fan-out, except that a scrolled page paints clipped to the
//  viewport, both its shapes and its text, and the scrollbar paints last.
//  Clipping here rather than in the page covers the pages that override
//  Paint themselves.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiPagedWindow::Paint (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme)
{
    HRESULT         hr      = S_OK;
    IDxuiControl  * child   = nullptr;
    bool            clipped = false;
    size_t          i       = 0;



    for (i = 0; i < GetChildCount(); ++i)
    {
        child = GetChild (i);

        if (child == nullptr || !child->IsVisible())
        {
            continue;
        }

        clipped = m_scrollable && IsPage (child);

        if (clipped)
        {
            painter.SetClipRect (&m_viewportPx);

            hr = text.PushClipRect ((float) m_viewportPx.left,
                                    (float) m_viewportPx.top,
                                    (float) (m_viewportPx.right  - m_viewportPx.left),
                                    (float) (m_viewportPx.bottom - m_viewportPx.top));
            IGNORE_RETURN_VALUE (hr, S_OK);
        }

        child->Paint (painter, text, theme);

        if (clipped)
        {
            hr = text.PopClipRect();
            IGNORE_RETURN_VALUE (hr, S_OK);

            painter.SetClipRect (nullptr);
        }
    }

    if (m_scrollable)
    {
        m_scrollbar.Paint (painter, theme.Foreground());
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnMouse
//
//  The scrollbar first, then the DxuiPanel front-to-back fan-out, except that
//  a press or a wheel turn outside the viewport skips a scrolled page: its
//  controls are laid out under the tab strip and the button row there, but
//  not drawn. Moves and releases still reach it, so a slider dragged past the
//  viewport keeps tracking. A wheel turn no control takes scrolls the page.
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiPagedWindow::OnMouse (const DxuiMouseEvent & ev)
{
    IDxuiControl  * child     = nullptr;
    bool            consumed  = false;
    bool            hitsPoint = (ev.kind == DxuiMouseEventKind::Down || ev.kind == DxuiMouseEventKind::Wheel);
    bool            inView    = PtInRect (&m_viewportPx, ev.positionDip) != FALSE;
    size_t          i         = GetChildCount();
    int             lineStep  = m_lastScaler.ToPx (s_kScrollLineDip);



    if (m_scrollable && m_scrollbar.IsDragging())
    {
        if (ev.kind == DxuiMouseEventKind::Move) { return m_scrollbar.OnMouseMove (ev.positionDip.x, ev.positionDip.y); }
        if (ev.kind == DxuiMouseEventKind::Up)   { return m_scrollbar.OnMouseUp(); }
    }

    if (m_scrollable && ev.kind == DxuiMouseEventKind::Down && m_scrollbar.HitTest (ev.positionDip.x, ev.positionDip.y))
    {
        return m_scrollbar.OnMouseDown (ev.positionDip.x, ev.positionDip.y);
    }

    while (!consumed && i > 0)
    {
        child = GetChild (--i);

        if (child == nullptr || !child->IsVisible() || !child->IsEnabled())
        {
            continue;
        }

        if (m_scrollable && hitsPoint && !inView && IsPage (child))
        {
            continue;
        }

        consumed = child->OnMouse (ev);
    }

    if (!consumed && m_scrollable && inView && ev.kind == DxuiMouseEventKind::Wheel && !ev.wheelHorizontal)
    {
        SetPageScrollPos (m_scrollPosPx - (int) (ev.wheelDelta * (float) (s_kWheelLines * lineStep)));
        consumed = true;
    }

    return consumed;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetCursorForPoint
//
//  As OnMouse: outside the viewport a scrolled page has no say, or a text
//  field laid out under the tab strip would show its I-beam there.
//
////////////////////////////////////////////////////////////////////////////////

LPCWSTR DxuiPagedWindow::GetCursorForPoint (POINT clientPx) const
{
    const IDxuiControl  * child  = nullptr;
    LPCWSTR               cursor = nullptr;
    bool                  inView = PtInRect (&m_viewportPx, clientPx) != FALSE;
    size_t                i      = GetChildCount();



    while (cursor == nullptr && i > 0)
    {
        child = GetChild (--i);

        if (child == nullptr || !child->IsVisible())
        {
            continue;
        }

        if (m_scrollable && !inView && IsPage (child))
        {
            continue;
        }

        cursor = child->GetCursorForPoint (clientPx);
    }

    return cursor;
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnDialogKeyHandled
//
//  Tab or an arrow key can move focus to a control scrolled out of view.
//  Scroll just far enough to show it.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiPagedWindow::OnDialogKeyHandled (IDxuiControl * focused)
{
    if (!m_scrollable || focused == nullptr || FindOwningPage (focused) == nullptr)
    {
        return;
    }

    SetPageScrollPos (GetScrollPosToReveal (m_scrollPosPx, focused->GetBounds(), m_viewportPx));
}





////////////////////////////////////////////////////////////////////////////////
//
//  LayoutButtonRow
//
//  Pure helper: right-aligns a row of `widthsDip.size()` buttons (registration
//  order, left to right) along the bottom edge of boundsPx and writes each
//  button's pixel rect into outRects. All spacing is resolved from the shared
//  DIP constants through the scaler, so hidden-Apply / custom-width reflow is
//  identical whether it runs from Layout or a unit test.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiPagedWindow::LayoutButtonRow (
    const RECT           & boundsPx,
    const DxuiDpiScaler  & scaler,
    std::span<const int>   widthsDip,
    std::span<RECT>        outRects)
{
    DxuiButtonRow::LayoutRightGroup (boundsPx, scaler, widthsDip, outRects);
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetPage
//
//  The page at a registration index, or null.
//
////////////////////////////////////////////////////////////////////////////////

DxuiPropertyPage * DxuiPagedWindow::GetPage (int index) const
{
    DxuiPropertyPage *  page = nullptr;



    if (index >= 0 && index < (int) m_pages.size())
    {
        page = m_pages[(size_t) index];
    }

    return page;
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnActivePageChanged
//
//  Default: no chrome to update, and no control for focus to fall back to.
//
////////////////////////////////////////////////////////////////////////////////

IDxuiControl * DxuiPagedWindow::OnActivePageChanged (int index)
{
    UNREFERENCED_PARAMETER (index);

    return nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnPageRegistered
//
////////////////////////////////////////////////////////////////////////////////

void DxuiPagedWindow::OnPageRegistered (DxuiPropertyPage * page)
{
    UNREFERENCED_PARAMETER (page);
}





////////////////////////////////////////////////////////////////////////////////
//
//  IsPageSized
//
//  Default: every page counts toward the size limits.
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiPagedWindow::IsPageSized (int pageIndex) const
{
    return pageIndex >= 0 && pageIndex < (int) m_pages.size();
}
