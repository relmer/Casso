#pragma once

#include "Pch.h"
#include "Window/DxuiPagedWindow.h"
#include "Widgets/DxuiTabStrip.h"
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

class DxuiPropertySheet : public DxuiPagedWindow
{
public:
    DxuiPropertySheet  () = default;
    ~DxuiPropertySheet () override;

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
    static SIZE  ComputeMaxClientSizePx (const SIZE           & designPx,
                                         const SIZE           & contentPx,
                                         int                    captionPx,
                                         const DxuiDpiScaler  & scaler);


protected:
    //  The tab a page has, as the strip last laid it out: its rect in the
    //  sheet's pixels and its label. Null while the page has no tab.
    const DxuiTabStrip::Tab *  FindTabOfPage (int pageIndex) const;

    void            Layout               (const RECT & boundsPx, const DxuiDpiScaler & scaler) override;
    void            Paint                (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme) override;
    void            OnCreate             () override;
    bool            OnDialogTabSwitch    (bool backward) override;
    bool            TryGetMaxTrackSizePx (SIZE & outSizePx) const override;
    SIZE            GetChromeSizePx      (const DxuiDpiScaler & scaler) const override;
    IDxuiControl *  OnActivePageChanged  (int index) override;
    void            OnPageRegistered     (DxuiPropertyPage * page) override;
    bool            IsPageSized          (int pageIndex) const override;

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

    DxuiTabStrip *                   m_tabs   = nullptr;
    DxuiButton   *                   m_ok     = nullptr;
    DxuiButton   *                   m_cancel = nullptr;
    DxuiButton   *                   m_apply  = nullptr;
    std::vector<bool>                m_present;     // per-page: has a tab / can be active

    bool                             m_tabsMeasured = false;   // the last Layout measured the tab labels with a text renderer

    // Button-row customization (see SetApplyVisible / SetOkText /
    // SetOkWidthDip). Honored at OnCreate and by Layout's reflow.
    bool                             m_applyVisible = true;
    bool                             m_confirmable  = true;
    std::wstring                     m_okText       = L"OK";
    int                              m_okWidthDip   = 0;   // 0 => s_kButtonWidthDip
};
