#pragma once

#include "Pch.h"
#include "Window/DxuiWindow.h"
#include "Widgets/DxuiTabStrip.h"
#include "Widgets/DxuiScrollbar.h"
#include "Core/DxuiDpiScaler.h"


class DxuiPropertyPage;
class DxuiButton;
class IDxuiTextRenderer;





//
//  One tab's input to DxuiPropertySheet::LayoutTabRects: the measured width
//  of its label, and whether its page is shown. A hidden tab takes no space.
//
struct DxuiSheetTab
{
    float  labelWidthDip = 0.0f;
    bool   isVisible     = true;
};





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiPropertySheet
//
//  Win32 PROPSHEET analog: a DxuiWindow that stacks a DxuiTabStrip over
//  the active DxuiPropertyPage, above a standard OK / Cancel / Apply
//  button row. Selecting a tab shows that page (the others hide); Apply
//  is enabled only while some page is dirty.
//
//  Buttons follow the DxuiWindow modal contract: Cancel is IDCANCEL
//  (Escape / close-box), OK applies every dirty page then closes with
//  IDOK, Apply applies without closing. A page's OnApply() returning
//  false blocks OK / Apply (kept open on the offending page).
//
//  Subclasses override OnBuildPages() to add pages via CreatePage<T>();
//  the base then builds the tab strip + button row. Consumers show it
//  with ShowModalDialog(IDOK) (or ShowModelessDialog(IDOK) for a live
//  overlay whose backdrop must keep animating).
//
////////////////////////////////////////////////////////////////////////////////

class DxuiPropertySheet : public DxuiWindow
{
public:
    DxuiPropertySheet  () = default;
    ~DxuiPropertySheet () override = default;

    int   GetActiveIndex () const { return m_active; }
    void  SetActivePage  (int index);

    //
    //  Page (tab) visibility. A hidden page contributes no tab, is skipped by
    //  tab cycling, and cannot be the active page; showing it restores its tab.
    //  Toggling relays the sheet out immediately once it has been laid out
    //  (so the strip reflows live), else the change is honored at first Layout.
    //  Hiding the active page moves the selection to the first visible page.
    //  Index is a page index (registration order), stable across hide/show.
    //
    void SetPageVisible (int pageIndex, bool visible);
    bool IsPageVisible  (int pageIndex) const;

    //
    //  Button-row customization. Call before Create (config), or before
    //  Show for a live OK relabel.
    //
    //  SetApplyVisible(false) drops the Apply button, so the row is a plain
    //  right-aligned [OK][Cancel] that commits only on OK -- the Win32
    //  OK/Cancel/Apply sheet reduces to a modal dialog. SetOkText relabels
    //  OK (e.g. "OK (reboot)"); SetOkWidthDip widens it so a longer label
    //  fits without clipping -- size it for the longest label up front, then
    //  relabel at runtime with just a repaint (the row does not reflow
    //  between resizes).
    //
    void                  SetApplyVisible (bool visible);

    //  False while the pages have a value that can't be saved: OK and Apply
    //  are disabled until it is fixed.
    void                  SetConfirmable  (bool confirmable);
    bool                  ApplyVisible    () const { return m_applyVisible; }
    void                  SetOkText       (std::wstring text);
    const std::wstring  & GetOkText       () const { return m_okText; }
    void                  SetOkWidthDip   (int widthDip);
    int                   GetOkWidthDip   () const { return m_okWidthDip; }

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
    //  Tab sizing. Each tab is as wide as its label, measured in the tab
    //  strip's font, plus kTabPadXDip on both sides, but never narrower than
    //  kTabMinWidthDip. LayoutTabRects is the pure rule (exposed for tests):
    //  visible tabs sit edge to edge from the strip's left pad, and a hidden
    //  tab gets an empty rect. outRects must be at least tabs.size() long.
    //  MeasureTabLabelDip measures one label the way the strip draws it.
    //
    static constexpr int  kTabMinWidthDip = 64;
    static constexpr int  kTabPadXDip     = 12;

    static void     LayoutTabRects     (const RECT                     & stripPx,
                                        const DxuiDpiScaler            & scaler,
                                        std::span<const DxuiSheetTab>    tabs,
                                        std::span<RECT>                  outRects);
    static HRESULT  MeasureTabLabelDip (IDxuiTextRenderer   & text,
                                        const std::wstring  & label,
                                        float               & outWidthDip);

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
    //  dimension can be. The strip, the insets and the button row are added
    //  around the widest and tallest content. GetMaxClientSizePx gives it for
    //  the pages as last laid out, and ComputeMaxClientSizePx is the pure
    //  rule (exposed for tests), with designPx the design client size and
    //  captionPx the height of the caption above the sheet's bounds.
    //
    SIZE         GetMaxClientSizePx     () const;
    static SIZE  ComputeMaxClientSizePx (const SIZE           & designPx,
                                         const SIZE           & contentPx,
                                         int                    captionPx,
                                         const DxuiDpiScaler  & scaler);


protected:
    //
    //  Create a page of type T (T : DxuiPropertyPage) as a child, wire its
    //  dirty notification, and register it as tab `title`. Call from
    //  OnBuildPages().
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
    //  window creation, before the tab strip / buttons are built.
    //
    virtual void  OnBuildPages () {}

    //  Registration index of a page (as returned by CreatePage), or -1.
    //  Subclasses pass this index to SetPageVisible.
    int   IndexOfPage (const DxuiPropertyPage * page) const;

    //  The tab a page has, as the strip last laid it out: its rect in the
    //  sheet's pixels and its label. Null while the page has no tab.
    const DxuiTabStrip::Tab *  FindTabOfPage (int pageIndex) const;

    void     Layout                (const RECT & boundsPx, const DxuiDpiScaler & scaler) override;
    void     Paint                 (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme) override;
    bool     OnMouse               (const DxuiMouseEvent & ev) override;
    bool     ShowScrollbarMenu     (HWND hwnd, POINT pt) override { return m_scrollable && m_scrollbar.ShowContextMenu (hwnd, pt.x, pt.y, pt); }
    LPCWSTR  GetCursorForPoint     (POINT clientPx) const override;
    void     OnCreate              () override;
    bool     OnDialogTabSwitch     (bool backward) override;
    void     OnDialogKeyHandled    (IDxuiControl * focused) override;
    bool     TryGetMaxClientSizePx (SIZE & outSizePx) const override;
    bool     TryGetMaxTrackSizePx  (SIZE & outSizePx) const override;
    bool     TryGetMinClientSizePx (SIZE & outSizePx) const override;

    //
    //  Commit hooks (Template Method). The button row calls these so a
    //  subclass can run a cross-cutting commit instead of / in addition to
    //  per-page apply. The close rule is hr == S_OK: OnOk() returning S_OK
    //  closes with IDOK; S_FALSE vetoes (keep open, no error); FAILED keeps
    //  open on an error. Defaults: OnApply applies every dirty page (S_FALSE
    //  if a page blocks), OnOk = OnApply, OnCancel is a no-op.
    //
    virtual HRESULT  OnApply  ();
    virtual HRESULT  OnOk     ();
    virtual void     OnCancel ();


private:
    void  RegisterPage          (DxuiPropertyPage * page);
    void  RefreshApplyEnabled   ();
    bool  TryApplyAllDirtyPages ();

    // Present-page <-> tab-position mapping. A page is "present" when its
    // m_present flag is set; only present pages get a tab, so a page index is
    // NOT the same as its tab position once any page is hidden.
    int   GetFirstPresentPage () const;
    int   TabIndexOfPage      (int pageIndex) const;
    int   PageIndexOfTab      (int tabIndex) const;
    void  BuildTabList        (std::vector<DxuiTabStrip::Tab> & out) const;
    void  MeasureTabs         (std::vector<DxuiSheetTab> & out) const;
    int   GetTabsWidthPx      () const;

    void                LayoutPages                (const RECT & pageAreaPx, const DxuiDpiScaler & scaler);
    void                PlacePages                 (const DxuiDpiScaler & scaler);
    void                UpdateScrollRange          ();
    void                ConfigureScrollbar         (const DxuiDpiScaler & scaler);
    void                OnPageContentHeightChanged (const DxuiPropertyPage * page);
    void                OnPageRevealRequested      (const DxuiPropertyPage * page, const RECT & rectPx);
    DxuiPropertyPage *  FindOwningPage             (const IDxuiControl * ctl) const;
    bool                IsPage                     (const IDxuiControl * ctl) const;

    DxuiTabStrip *                   m_tabs   = nullptr;
    DxuiButton   *                   m_ok     = nullptr;
    DxuiButton   *                   m_cancel = nullptr;
    DxuiButton   *                   m_apply  = nullptr;
    std::vector<DxuiPropertyPage *>  m_pages;
    std::vector<bool>                m_present;     // per-page: has a tab / can be active
    int                              m_active = 0;

    // Last Layout inputs, so SetPageVisible can relayout the strip live.
    RECT                             m_lastBoundsPx = {};
    DxuiDpiScaler                    m_lastScaler;
    bool                             m_haveLayout   = false;
    bool                             m_tabsMeasured = false;   // the last Layout measured the tab labels with a text renderer

    // Button-row customization (see SetApplyVisible / SetOkText /
    // SetOkWidthDip). Honored at OnCreate and by Layout's reflow.
    bool                             m_applyVisible = true;
    bool                             m_confirmable  = true;
    std::wstring                     m_okText       = L"OK";
    int                              m_okWidthDip   = 0;   // 0 => s_kButtonWidthDip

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
