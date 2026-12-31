#pragma once

#include "Pch.h"
#include "Core/DxuiPanel.h"
#include "Core/DxuiFocusManager.h"
#include "Window/DxuiDialogController.h"
#include "Window/DxuiDialogRunner.h"
#include "Window/DxuiHwndSource.h"
#include "Window/DxuiKeyRouter.h"
#include "Window/DxuiMouseRouter.h"
#include "Window/DxuiWindowSizer.h"
#include "Window/IDxuiDialogHost.h"
#include "Window/IDxuiHostClient.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiWindow
//
//  Top-level window element. Mirrors WPF's `Window : ContentControl`:
//  a DxuiWindow IS a DxuiPanel (so it is its own content root -- child
//  controls are added to it directly via Create<T> / Add<T>) AND it
//  owns the single OS window (HWND + swap chain + caption + paint pump)
//  through an internal DxuiHwndSource backend, which stays entirely
//  hidden from the consumer.
//
//  The backend paints and lays out this panel automatically (it is
//  installed as the host's non-owning content root). DxuiWindow's only
//  job on top of DxuiPanel is to translate the Win32 messages the host
//  does not own end-to-end (mouse / keyboard / cursor / close / min-max)
//  into the framework's DxuiMouseEvent / DxuiKeyEvent dispatch and a few
//  virtual hooks -- so a subclass never touches an HWND, a WPARAM, or
//  IDxuiHostClient.
//
//  Typical subclass:
//      class MyWindow : public DxuiWindow { ... };
//      void MyWindow::OnCreate () override
//      {
//          m_ok = Create<DxuiButton> (L"OK");     // parented to *this
//          m_ok->SetOnClick ([this]{ ... });
//      }
//
//  All public methods are called on the UI thread (FR-083).
//
////////////////////////////////////////////////////////////////////////////////


class DxuiWindow : public DxuiPanel,
                   private IDxuiHostClient,
                   private IDxuiDialogHost,
                   private IDxuiMouseRouterHost,
                   private IDxuiKeyRouterHost,
                   private IDxuiDialogRunnerHost,
                   private IDxuiWindowSizerHost
{
public:
    struct CreateParams
    {
        std::wstring      title;
        HINSTANCE         hInstance                = nullptr;
        HWND              ownerHwnd                = nullptr;
        SIZE              initialSizeDip           = { 1024, 768 };
        SIZE              minSizeDip               = { 0, 0 };
        bool              resizable                = true;
        bool              insetContentBelowCaption = false;
        DxuiCaptionStyle  captionStyle             = DxuiCaptionStyle::Standard;
        bool              composited               = false;   // composited-transparent window (enables SetComposedOpacity)
        bool              micaBackdrop             = false;   // framed window drawn over Mica, which shows where nothing paints
        bool              micaAlt                  = false;   // with micaBackdrop, Mica Alt, the tabbed-window backdrop
        LPCWSTR           classNameOverride        = nullptr;
        HICON             appIconBig               = nullptr;
        HICON             appIconSmall             = nullptr;

        // DXGI present sync interval. The default (1) waits for vblank; an
        // animating window that shares the UI thread with another vsynced
        // present should use 0 so the two don't stack to two vblank waits
        // per frame (DWM still composes at vsync, so windowed flip-model
        // presents do not tear).
        UINT                presentSyncInterval = 1;

        // Queue one frame at most and draw each just after the one before it
        // leaves the queue, so an animation that reads the clock as it draws
        // moves evenly on screen. See DxuiHwndSource::CreateParams.
        bool                paceFrames          = false;

        // Create the window without stealing activation (CreateWindowEx
        // activates a new top-level window even while it is hidden, yanking
        // focus off the creator mid-keystroke). For windows that pop up on
        // their own (the auto-opened print preview); an activating Show()
        // still focuses them on demand.
        bool                createNoActivate  = false;

        // Where the window opens: beside the owner, centered on it, or
        // centered on the screen -- instead of the OS cascade position,
        // which ignores the owner entirely and which a composited
        // WS_POPUP window never gets at all (it lands in the primary
        // monitor's top-left corner). Every mode but CenteredOnScreen
        // needs a window to measure against. See DxuiWindowPlacement.
        DxuiWindowPlacement placement           = DxuiWindowPlacement::Default;

        // The window `placement` measures against when that is not the
        // owner -- for a window that wants to open beside another without
        // being owned by it. Defaults to ownerHwnd when null.
        HWND                placementAnchorHwnd = nullptr;

        // The screen rect BelowAnchorRect opens under. Ignored by every
        // other mode.
        RECT                placementAnchorRectPx = {};

        // Shrink the initial size to fit the monitor's work area. For
        // content that can scroll into less room; see DxuiPropertySheet::
        // SetDesignHeightDip.
        bool                fitToWorkArea         = false;
    };


    DxuiWindow  () { SetFocusCueVisible (false); }
    ~DxuiWindow () override;

    //
    //  Conjure the OS window (hidden) and its backend, install this
    //  panel as the content root, then invoke the OnCreate() hook so
    //  the subclass can populate its children. Call Show() to display.
    //
    HRESULT  Create      (const CreateParams & params);
    // activate=false shows the window without pulling foreground/focus (for
    // windows that pop up on their own and must not steal keystrokes).
    void  Show  (bool activate = true);
    void  Hide  ();
    void  Close ();

    //
    //  Modal show. Displays the window, disables its owner, and runs a
    //  private message loop until EndDialog() is called (by a command
    //  button, Enter on the default button, or Escape / close-box on
    //  IDCANCEL), then re-enables the owner and returns the result code.
    //  Mirrors Win32 DialogBox / EndDialog.
    //
    //  defaultButtonId is the command id of the button Enter activates
    //  (the window emphasizes it); pass IDOK, IDYES, etc. Every command
    //  button without a custom SetOnClick auto-closes via EndDialog(its
    //  command id), so plain OK / Cancel / Yes / No need no wiring.
    //
    int      ShowModalDialog  (int defaultButtonId) { return m_dialogRunner.RunModal (defaultButtonId, m_ownerHwnd); }

    //
    //  Modeless show. Applies the same dialog behaviors as
    //  ShowModalDialog -- focus-manager Tab traversal, default-button
    //  emphasis, auto-EndDialog button wiring, and the periodic tick --
    //  but does NOT disable the owner and does NOT run a private loop:
    //  it shows the window and returns immediately. The host's own
    //  message loop drives it; call GetKeyRouter().ProcessDialogMessage() before
    //  TranslateMessage / DispatchMessage to mirror Win32
    //  CreateDialog + IsDialogMessage.
    //
    //  EndDialog() on a modeless window hides it and fires the callback
    //  installed via SetOnDialogEnd (there is no return value, since the
    //  call did not block). Use for a live overlay whose backdrop must
    //  keep animating (e.g. Settings over the running emulator).
    //
    void  ShowModelessDialog (int defaultButtonId, bool activate = true) { m_dialogRunner.ShowModeless (defaultButtonId, activate); }
    void  EndDialog          (int result) override                       { m_dialogRunner.End (result); }

    //
    //  Window-level translucency for a composited window (CreateParams::
    //  composited). Fades the whole window (0 = invisible .. 1 = opaque) so
    //  desktop content behind it shows through -- e.g. the Settings sheet
    //  revealing the live emulator while a Display control is dragged. No-op
    //  when not composited.
    //
    void     SetComposedOpacity (float opacity);

    //  The window's key routing, whose ProcessDialogMessage the host's
    //  shared message loop calls for a modeless dialog.
    DxuiKeyRouter &  GetKeyRouter () { return m_keys; }

    //
    //  Modeless close callback: invoked by EndDialog() with the result
    //  code when a modeless window closes (a command button, Escape, or
    //  content code). The modal path returns the code from
    //  ShowModalDialog instead, so this fires only in the modeless case.
    //
    void     SetOnDialogEnd (std::function<void (int)> fn) { m_dialogRunner.SetOnDialogEnd (std::move (fn)); }

    //
    //  Keep-alive callback fired on every OS modal move / size loop tick
    //  (WM_ENTERSIZEMOVE..WM_EXITSIZEMOVE). While the user drags this
    //  window's caption or border the OS owns the thread and a normal frame
    //  never runs, so a live panel wires this to pump a frame (its own and
    //  the host's) rather than freeze mid-animation. Left unset it is inert.
    //
    void     SetOnModalLoopTick (std::function<void ()> fn) { m_onModalLoopTick = std::move (fn); }

    //
    //  Control to focus when the dialog is first shown (e.g. a picker's
    //  search box), so typing / Tab work immediately. Null = focus
    //  nothing, so Enter hits the default button. Call before
    //  ShowModalDialog / ShowModelessDialog.
    //
    void     SetInitialFocus (IDxuiControl * ctl) { m_dialogRunner.SetInitialFocus (ctl); }

    //  The controls of a dialog that Alt and a key press, whichever control
    //  has the focus.
    void     SetAccessKeys   (std::vector<std::pair<WPARAM, IDxuiControl *>> keys) { m_dialog.SetAccessKeys (std::move (keys)); }

    //  Moves the dialog's keyboard focus to `ctl` right now (both sides get
    //  their OnFocusChanged), so a host can implement click-to-focus: the
    //  prior control drops its caret / focus cue and the new one arms.
    void     FocusControl    (IDxuiControl * ctl) { m_focus.SetFocused (ctl); }

    //  The window's size limits and its fit to TryGetMaxClientSizePx.
    using MaxSizeMode = DxuiWindowSizer::MaxSizeMode;

    DxuiWindowSizer &  GetSizer () { return m_sizer; }

    bool     IsCreated  () const { return m_source != nullptr; }
    HWND     GetHwnd    () const { return m_source != nullptr ? m_source->GetHwnd() : nullptr; }

    //
    //  Request a repaint of the window (the backend's WM_PAINT pump
    //  walks this panel tree). Consumers with a per-frame data model
    //  call this after mutating state. The window is painted before this
    //  returns, except between BeginPaintBatch and EndPaintBatch: then it
    //  is painted once, by the outermost EndPaintBatch.
    //
    void     Invalidate () override;

    //  A frame of the content last painted under the top layer hook's
    //  drawing, for a window with DxuiRenderTarget::SetTopLayerHook set.
    //  False, with nothing drawn, when the window has to be painted.
    bool     PaintTopLayer () { return m_batchDepth == 0 && m_source != nullptr && m_source->PaintTopLayer(); }

    //  Every mouse event, key and character is a batch. A subclass makes
    //  one of its other messages a batch with these two, or with a
    //  PaintBatch for the length of a scope.
    void     BeginPaintBatch ();
    void     EndPaintBatch   ();

    class PaintBatch
    {
    public:
        explicit PaintBatch (DxuiWindow & window) : m_window (window) { m_window.BeginPaintBatch(); }
        ~PaintBatch () { m_window.EndPaintBatch(); }

        PaintBatch (const PaintBatch &)             = delete;
        PaintBatch & operator= (const PaintBatch &) = delete;

    private:
        DxuiWindow  & m_window;
    };

    void                SetTheme           (const IDxuiTheme * theme);
    const IDxuiTheme  * GetTheme           () const { return m_theme; }
    void                SetTitle           (const std::wstring & title, size_t markAt = std::wstring::npos);
    void                SetTitle           (const std::wstring & title, const std::vector<size_t> & marks);
    void                SetTitleChips      (const std::vector<DxuiTitleChip> & chips);

    //  The icon for the taskbar, Alt+Tab and the caption's top left corner.
    static constexpr int  kCaptionIconPx = 32;
    void                SetAppIcon         (HICON icon);

    int                    GetCaptionHeightPx () const { return m_source != nullptr ? m_source->GetCaptionHeightPx() : 0; }
    UINT                   GetDpi             () const { return m_source != nullptr ? m_source->GetScaler().GetDpi() : USER_DEFAULT_SCREEN_DPI; }
    const DxuiDpiScaler  * GetScaler          () const { return m_source != nullptr ? &m_source->GetScaler() : nullptr; }

    //
    //  Popup backend for DxuiPopupMenu / DxuiTooltip owned by content
    //  in this window (they render through the host's pooled popup
    //  surfaces) plus the shared text renderer used to size popups.
    //  Null before Create() / after Close().
    //
    DxuiHwndSource    *  GetPopupHost    () const { return m_source.get(); }
    IDxuiTextRenderer *  GetTextRenderer () const { return m_source != nullptr ? m_source->GetTextRenderer() : nullptr; }


protected:
    //
    //  THE TAB ORDER IS A SNAPSHOT of the visible, enabled subtree, taken when
    //  the dialog enters dialog mode. A subclass that later SHOWS OR HIDES part
    //  of that tree -- a property sheet switching pages, a group collapsing --
    //  must say so, or Tab keeps walking controls the user can no longer see
    //  and Space keeps operating them.
    //
    //  `fallback` receives focus when the control that had it is no longer
    //  visible; pass the thing the user's attention is on. A null fallback
    //  simply drops focus rather than leaving it somewhere invisible.
    //
    void  RefreshFocusOrder (IDxuiControl * fallback);

    //
    //  The focus manager, for a window that walks focus with Tab outside
    //  dialog mode and routes keys to the focused control itself.
    //
    DxuiFocusManager &  GetFocusManager () { return m_focus; }

    //
    //  The control the keyboard acts on, whose menu the Menu key and
    //  Shift+F10 open: the text box with the caret, or the focused control. A
    //  window that tracks its focus without the focus manager overrides this.
    //
    virtual IDxuiControl *  GetKeyboardControl () const;

    //
    //  Subclass hooks. OnCreate fires once the backend + HWND exist
    //  (populate children here). OnWindowClose fires on the caption
    //  close box / WM_CLOSE (default hides -- non-modal); override to
    //  destroy or prompt. OnWindowDestroy fires on WM_DESTROY.
    //
    virtual void  OnCreate        () {}
    virtual void  OnWindowClose   () { Hide(); }
    virtual void  OnWindowDestroy () {}

    //
    //  Dialog periodic hook. While a dialog (modal or modeless) is
    //  showing, the window drives a timer that repaints (so a focused
    //  caret blinks) and calls this each tick -- override for a poller
    //  (e.g. a download progress dialog). Default no-op.
    //
    virtual void  OnDialogTick    () {}

    //
    //  ShowModalDialog and ShowModelessDialog call this just before the
    //  window first appears, with its theme set and its content laid out,
    //  so a dialog can size itself to what its content measures. Default
    //  no-op.
    //
    virtual void  OnDialogShowing () {}

    //
    //  Ctrl+Tab / Ctrl+Shift+Tab while a dialog is showing. The dialog
    //  message pump detects the Ctrl chord and calls this (backward=true for
    //  Shift) so a tabbed window (e.g. DxuiPropertySheet) can cycle its pages;
    //  plain Tab still does focus traversal. Return true if consumed. Default
    //  no-op (a plain dialog has no page tabs).
    //
    bool  OnDialogTabSwitch (bool backward) override { UNREFERENCED_PARAMETER (backward); return false; }

    //
    //  A dialog key (Tab, an arrow, Enter) was consumed, and `focused` holds
    //  the keyboard focus afterward (null for none). A scrolling window
    //  brings it into view here. Default no-op.
    //
    void  OnDialogKeyHandled (IDxuiControl * focused) override { UNREFERENCED_PARAMETER (focused); }

    //
    //  The largest client size the user can drag a resizable window to, in
    //  pixels at the current DPI; false for no limit beyond the OS's. A
    //  window whose content has a natural size reports it here. Default none.
    //
    virtual bool  TryGetMaxClientSizePx (SIZE & outSizePx) const { UNREFERENCED_PARAMETER (outSizePx); return false; }

    //
    //  The drag limit, when it differs from the size the window opens at.
    //  Default TryGetMaxClientSizePx.
    //
    virtual bool  TryGetMaxTrackSizePx (SIZE & outSizePx) const { return TryGetMaxClientSizePx (outSizePx); }

    //
    //  The smallest client size at which nothing is clipped, above the fixed minimum.
    //  Default none.
    //
    virtual bool  TryGetMinClientSizePx (SIZE & outSizePx) const { UNREFERENCED_PARAMETER (outSizePx); return false; }

    //
    //  Modal in-content overlay (e.g. the Settings color picker). While
    //  HasModalOverlay() returns true the window paints PaintModalOverlay on
    //  top of the whole page every frame and routes ALL mouse / char / key
    //  input to the OnOverlay* hooks first -- so the overlay reads and behaves
    //  as a modal dialog floating above the page without a separate HWND
    //  (FR-129 preserves the bespoke Settings look). OnOverlayMouse returns
    //  true when it consumed the event; OnOverlayKey / OnOverlayChar likewise,
    //  though keys are swallowed either way so they never reach the page while
    //  the overlay is up. Defaults leave a plain window overlay-free.
    //
    virtual bool  HasModalOverlay   () const { return false; }
    virtual void  PaintModalOverlay (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme)
                  { UNREFERENCED_PARAMETER (painter); UNREFERENCED_PARAMETER (text); UNREFERENCED_PARAMETER (theme); }
    virtual bool  OnOverlayMouse    (const DxuiMouseEvent & ev) { UNREFERENCED_PARAMETER (ev); return false; }
    virtual bool  OnOverlayChar     (wchar_t ch)                { UNREFERENCED_PARAMETER (ch); return false; }
    virtual bool  OnOverlayKey      (WPARAM vk)                 { UNREFERENCED_PARAMETER (vk); return false; }

    //
    //  Tune the dialog repaint / tick cadence (ms). The default suits caret
    //  blink; a poller (e.g. download progress) sets a faster interval.
    //  Set while a dialog is showing, it takes effect at once.
    //
    static constexpr UINT  kDefaultDialogTickMs = DxuiDialogRunner::kDefaultDialogTickMs;

    void  SetDialogTickIntervalMs (UINT ms) { m_dialogRunner.SetTickIntervalMs (ms); }

    //
    //  Tear down the backend (HWND + swap chain). Safe to call from a
    //  subclass destructor when the subclass owns members that the
    //  backend teardown could otherwise reach; the base destructor
    //  calls it too (idempotent).
    //
    void  DestroyBackend ();

    //  The button handlers a window adds to, as for mouse capture around
    //  them.
    DxuiMessageResult  OnLButtonUp     (WPARAM wParam, LPARAM lParam) override;
    DxuiMessageResult  OnRButtonDown   (WPARAM wParam, LPARAM lParam) override;
    DxuiMessageResult  OnRButtonUp     (WPARAM wParam, LPARAM lParam) override;


private:
    DxuiMessageResult  OnLButtonDown   (WPARAM wParam, LPARAM lParam) override;
    DxuiMessageResult  OnXButtonUp     (WPARAM wParam, LPARAM lParam) override;
    DxuiMessageResult  OnMouseMove     (WPARAM wParam, LPARAM lParam) override;
    DxuiMessageResult  OnMouseLeave    () override;
    DxuiMessageResult  OnMouseWheel    (WPARAM wParam, LPARAM lParam, bool horizontal) override;
    DxuiMessageResult  OnKeyDown       (WPARAM vk, LPARAM lParam) override;
    DxuiMessageResult  OnChar          (WPARAM ch, LPARAM lParam) override;
    DxuiMessageResult  OnSetCursor     (WORD hitTest) override;
    DxuiMessageResult  OnGetMinMax     (MINMAXINFO * info) override;
    DxuiMessageResult  OnTimer         (UINT_PTR timerId) override;
    void               OnModalLoopTick () override;
    DxuiMessageResult  OnClose         () override;
    void               OnDestroy       () override;

    //  IDxuiMouseRouterHost
    IDxuiControl &     GetMouseRoot        () override                            { return *this; }
    HWND               GetMouseHwnd        () const override                      { return GetHwnd(); }
    bool               RouteOverlayMouse   (const DxuiMouseEvent & ev) override;
    void               FocusPressedControl (POINT clientPx) override;
    void               HideFocusCue        () override                            { ChangeFocusCue (false); }
    void               BeginMouseBatch     () override                            { BeginPaintBatch(); }
    void               EndMouseBatch       () override                            { EndPaintBatch(); }
    void               InvalidateForMouse  () override                            { Invalidate(); }
    void               ShowContextMenu     (std::vector<DxuiPopupMenuItem> items, POINT atPx) override;

    //  IDxuiKeyRouterHost
    HWND               GetKeyHwnd              () const override                  { return GetHwnd(); }
    bool               RouteOverlayKey         (WPARAM vk) override;
    bool               RouteOverlayChar        (wchar_t ch) override;
    DxuiPopupMenu *    GetOpenContextMenu      () override;
    bool               ShowKeyboardContextMenu () override;
    bool               RouteKeyToControls      (const DxuiKeyEvent & ev) override { return OnKey (ev); }
    void               ShowFocusCue            () override                        { ChangeFocusCue (true); }
    void               BeginKeyBatch           () override                        { BeginPaintBatch(); }
    void               EndKeyBatch             () override                        { EndPaintBatch(); }

    //  IDxuiDialogRunnerHost
    DxuiHwndSource    * GetDialogSource     () const override                      { return m_source.get(); }
    const IDxuiTheme  * GetDialogTheme      () const override                      { return m_theme; }
    void                ShowDialogWindow    (bool activate) override               { Show (activate); }
    void                HideDialogWindow    () override                            { Hide(); }
    void                NotifyDialogShowing () override                            { OnDialogShowing(); }
    void                NotifyDialogTick    () override                            { OnDialogTick(); Invalidate(); }

    //  IDxuiWindowSizerHost
    DxuiHwndSource *   GetSizerSource      () const override                      { return m_source.get(); }
    bool               GetMaxClientSizePx  (SIZE & outSizePx) const override      { return TryGetMaxClientSizePx (outSizePx); }
    bool               GetMaxTrackSizePx   (SIZE & outSizePx) const override      { return TryGetMaxTrackSizePx (outSizePx); }
    bool               GetMinClientSizePx  (SIZE & outSizePx) const override      { return TryGetMinClientSizePx (outSizePx); }

    void               ChangeFocusCue     (bool isVisible);

    std::unique_ptr<DxuiHwndSource>    m_source;
    HWND                               m_ownerHwnd       = nullptr;
    const IDxuiTheme                 * m_theme           = nullptr;
    DxuiFocusManager                   m_focus;
    DxuiDialogController               m_dialog          { *this, m_focus, *this };
    int                                m_batchDepth      = 0;   // paint batches open, nested ones included
    bool                               m_paintAfterBatch = false;   // invalidated during the open batch
    std::function<void ()>           m_onModalLoopTick;        // OS size/move-loop keep-alive tick
    DxuiMouseRouter                    m_mouse           { *this };
    DxuiKeyRouter                      m_keys            { *this, m_dialog, m_focus };
    DxuiDialogRunner                   m_dialogRunner    { *this, m_dialog, m_keys };
    DxuiWindowSizer                    m_sizer           { *this };
};
