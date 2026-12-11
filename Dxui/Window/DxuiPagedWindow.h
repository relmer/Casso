#pragma once

#include "Pch.h"
#include "Window/DxuiWindow.h"
#include "Widgets/DxuiScrollbar.h"
#include "Core/DxuiDpiScaler.h"


class DxuiPropertyPage;
class IDxuiTextRenderer;





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiPagedWindow
//
//  A DxuiWindow that shows one of several DxuiPropertyPage children at a
//  time in a page area, scrolls a page that is taller than that area, and
//  sizes itself to the largest page. A subclass lays out its chrome around
//  the page area (a tab strip, a step list, a button row), then passes what
//  is left to LayoutPages.
//
////////////////////////////////////////////////////////////////////////////////

class DxuiPagedWindow : public DxuiWindow
{
public:
    DxuiPagedWindow  ();
    ~DxuiPagedWindow () override;

    int   GetActiveIndex () const { return m_active; }
    void  SetActivePage  (int index);
    int   GetPageCount   () const { return (int) m_pages.size(); }

    //
    //  Pure layout helper (exposed for tests). Right-aligns a row of buttons
    //  with the given per-button DIP widths (registration order, left to
    //  right) along the bottom edge of boundsPx, writing each button's pixel
    //  rect into outRects[0 .. widthsDip.size()). Encapsulates the reflow so
    //  the hidden-Apply / custom-OK-width positioning is unit-testable
    //  without a window. outRects must be at least widthsDip.size() long.
    //
    static void  LayoutButtonRow (const RECT           & boundsPx,
                                  const DxuiDpiScaler  & scaler,
                                  std::span<const int>   widthsDip,
                                  std::span<RECT>        outRects);

    //
    //  Page scrolling. SetDesignHeightDip gives the window height the pages
    //  were designed for (0, the default, means they fill whatever room the
    //  window leaves). When the window is shorter than that -- fitted to a
    //  small or scaled screen -- the pages keep the height they would have
    //  had and scroll behind a viewport between the tab strip and the button
    //  row, so OK and Cancel stay on screen. Call before Create. A page whose
    //  content runs taller than that (DxuiPropertyPage::SetContentHeightPx)
    //  scrolls the same way, at any window height.
    //
    void  SetDesignHeightDip (int heightDip) { m_designHeightDip = heightDip; }
    void  SetDesignWidthDip  (int widthDip)  { m_designWidthDip  = widthDip; }
    bool  IsPageScrollable   () const { return m_scrollable; }
    int   GetPageScrollPos   () const { return m_scrollPosPx; }
    RECT  GetPageViewportPx  () const { return m_viewportPx; }
    void  SetPageScrollPos   (int posPx);

    //
    //  Pure scrolling helpers (exposed for tests). ClampScrollPos keeps a
    //  position within [0, contentPx - viewportPx]. GetScrollPosToReveal
    //  returns the smallest change to posPx that brings targetPx -- a rect
    //  laid out at posPx -- inside viewportPx, top edge first when the
    //  target is taller than the viewport.
    //
    static int  ClampScrollPos       (int posPx, int contentPx, int viewportPx);
    static int  GetScrollPosToReveal (int posPx, const RECT & targetPx, const RECT & viewportPx);

    //
    //  The largest client size worth having: every page shown whole with no
    //  room left over. A page reports its content extents
    //  (DxuiPropertyPage::SetContentWidthPx / SetContentHeightPx); one that
    //  reports none fits the design size, so that is the least either
    //  dimension can be. The chrome (GetChromeSizePx) is added around the
    //  widest and tallest content, for the pages as last laid out.
    //
    SIZE  GetMaxClientSizePx () const;


protected:
    //
    //  Create a page of type T (T : DxuiPropertyPage) as a child, and
    //  register it with title `title`. Call from OnBuildPages().
    //
    template <class T, class... Args>
    T *  CreatePage (std::wstring title, Args &&... args)
    {
        T *  page = this->template CreateChild<T> (std::move (title), std::forward<Args> (args)...);

        RegisterPage (page);
        return page;
    }

    //
    //  Subclass hook: create the pages (via CreatePage). Fires once during
    //  window creation, before the subclass builds its chrome.
    //
    virtual void  OnBuildPages () {}

    //  Registration index of a page (as returned by CreatePage), or -1.
    int                 IndexOfPage (const DxuiPropertyPage * page) const;
    DxuiPropertyPage *  GetPage     (int index) const;

    //  Lays out the pages in pageAreaPx. A subclass's Layout lays out its
    //  chrome, records m_lastBoundsPx, m_lastScaler and m_haveLayout, then
    //  calls this with what is left.
    void  LayoutPages (const RECT & pageAreaPx, const DxuiDpiScaler & scaler);

    //  Room the subclass's chrome takes around the page area at a scale,
    //  for the size limits.
    virtual SIZE  GetChromeSizePx (const DxuiDpiScaler & scaler) const = 0;

    //  The page changed; the subclass updates its chrome. Returns the
    //  control focus falls back to after the focus order is rebuilt.
    virtual IDxuiControl *  OnActivePageChanged (int index);

    //  A page was added by CreatePage.
    virtual void  OnPageRegistered (DxuiPropertyPage * page);

    //  False for a page left out of the size limits (a page with no tab).
    virtual bool  IsPageSized (int pageIndex) const;

    void     Paint                 (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme) override;
    bool     OnMouse               (const DxuiMouseEvent & ev) override;
    bool     ShowScrollbarMenu     (HWND hwnd, POINT pt) override { return m_scrollable && m_scrollbar.ShowContextMenu (hwnd, pt.x, pt.y, pt); }
    LPCWSTR  GetCursorForPoint     (POINT clientPx) const override;
    void     OnDialogKeyHandled    (IDxuiControl * focused) override;
    bool     TryGetMaxClientSizePx (SIZE & outSizePx) const override;
    bool     TryGetMinClientSizePx (SIZE & outSizePx) const override;

    std::vector<DxuiPropertyPage *>  m_pages;
    int                              m_active = 0;

    // Last Layout inputs, set by the subclass's Layout.
    RECT                             m_lastBoundsPx = {};
    DxuiDpiScaler                    m_lastScaler;
    bool                             m_haveLayout   = false;


private:
    void                RegisterPage               (DxuiPropertyPage * page);
    void                PlacePages                 (const DxuiDpiScaler & scaler);
    void                UpdateScrollRange          ();
    void                ConfigureScrollbar         (const DxuiDpiScaler & scaler);
    void                OnPageContentHeightChanged (const DxuiPropertyPage * page);
    void                OnPageRevealRequested      (const DxuiPropertyPage * page, const RECT & rectPx);
    DxuiPropertyPage *  FindOwningPage             (const IDxuiControl * ctl) const;
    bool                IsPage                     (const IDxuiControl * ctl) const;

    // Page scrolling (see SetDesignHeightDip). The viewport is where the
    // pages show; they are laid out m_scrollPosPx above it, at full height.
    // m_designContentPx is the height every page gets at the design size;
    // m_contentPx is the active page's, which is taller when its content is.
    int                              m_designHeightDip   = 0;
    int                              m_designWidthDip    = 0;
    int                              m_designPageWidthPx = 0;
    bool                             m_scrollable        = false;
    int                              m_scrollPosPx       = 0;
    int                              m_designContentPx   = 0;
    int                              m_contentPx         = 0;
    bool                             m_isLayingOutPages  = false;
    RECT                             m_pageAreaPx        = {};
    RECT                             m_viewportPx        = {};
    DxuiScrollbar                    m_scrollbar;
};
