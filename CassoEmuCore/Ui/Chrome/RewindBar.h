#pragma once

#include "Pch.h"

#include "Debugger/Reverse/HistoryTimelineScrub.h"

class ShellHistory;
struct DxuiKeyEvent;
struct HistoryThumbnailCell;





////////////////////////////////////////////////////////////////////////////////
//
//  RewindBar
//
//  The emulator window's history timeline: a toolbar with a strip of
//  history's pictures over the bottom of the emulated screen, with where
//  history begins before them and Live after them. It opens when the pointer
//  enters a band kOpeningBandDip tall, scaled for the DPI, along the screen's
//  bottom edge, and closes when the pointer moves off it, or, once the
//  pointer moves into the strip's fork flyout, when the flyout closes. It
//  never opens while the pointer is captured or history is off, and covers
//  nothing while closed.
//
//  The keyboard focus opens the bar too, and closes it as it moves away, unless
//  the pointer is over the bar. The keys on it are the strip's.
//
//  A click on the strip seeks there and a drag of its playhead line scrubs,
//  through HistoryTimelineClick and HistoryTimelineScrub as the debugger's
//  timeline does; a running machine is paused first, and the machine is left
//  paused where it moved, for Run to replay from there. Every pointer event
//  over the bar goes to the bar, and none to the guest mouse.
//
//  All on the UI thread.
//
////////////////////////////////////////////////////////////////////////////////

class RewindBar
{
public:
    static constexpr float  kOpeningBandDip = 8.0f;
    static constexpr float  kLabelRoomDp    = 20.0f;
    static constexpr int    kLabelRooms     = 2;        // above the pictures and below them

    //  Whether the pointer opens the bar: in the bottom kOpeningBandDip of
    //  the screen at that DPI, with the pointer free and history on.
    static bool  IsInOpeningBand (POINT pointer, const RECT & screen, UINT dpi, bool isCaptured, bool isHistoryOn);

    //  Whether a point is on the emulated screen, for a screen drawn on the
    //  desk scene's curved tube, which no rectangle bounds exactly. With one,
    //  the opening band is the bottom kOpeningBandDip of the glass under the
    //  pointer, and the bar lies along the glass found around the pointer.
    using ScreenTestFn = std::function<bool (int x, int y)>;

    static bool  IsInOpeningBand (POINT pointer, const ScreenTestFn & isOnScreen, UINT dpi, bool isCaptured, bool isHistoryOn);
    static RECT  FindScreen      (POINT inside, const ScreenTestFn & isOnScreen);

                 RewindBar  ();

    void  Configure     (ShellHistory & history, IDxuiTextRenderer * text);
    void  SetPopupHost  (DxuiHwndSource * host);
    void  SetScreenTest (ScreenTestFn isOnScreen) { m_screenTest = std::move (isOnScreen); }
    void  Adopt         (DxuiPanel & root);

    //  Closes the bar and its popups, and removes its history and its window.
    //  For a shell shutting down, before it destroys either.
    void  Detach        ();

    //  The screen the bar lies along the bottom of. With a screen test, the
    //  rectangle is not the screen's, and the test finds it.
    void  Layout       (const RECT & screen, const DxuiDpiScaler & scaler);

    //  A pointer event, true when the bar takes it. A move into the opening
    //  band opens the bar and a move off it closes it; a press on it, and the
    //  drag and release that follow, go to the bar.
    bool  OfferMouse   (DxuiMouseEventKind kind, int x, int y, bool isCaptured, int64_t nowMs);
    void  Close        ();

    //  The window's keyboard focus on the bar: whether it can be there, as it
    //  moves on, over the screen as drawn, a key, false for one the bar has no
    //  use for, and as it moves off.
    bool  CanFocus       () const;
    void  OnFocusEntered (const RECT & screen, bool isForward);
    bool  OnKey          (const DxuiKeyEvent & ev);
    void  OnFocusLeft    ();
    bool  IsFocused      () const { return m_isFocused; }

    //  Once a frame: the pictures drawn only while the bar is open, the
    //  strip's preview, and the seek a drag is due.
    void  Sync         ();

    //  Hidden from a capture paint, as the other overlays about the
    //  application rather than the machine are.
    void  SetHidden    (bool isHidden);

    bool           IsOpen     () const { return m_isOpen; }
    RECT           GetBounds  () const { return m_bar.GetBounds(); }
    RECT           GetScreen  () const { return m_screen; }
    DxuiTooltip &  GetTooltip ()       { return m_tooltip; }
    bool           WantsTick  () const { return m_tooltip.WantsTick() || m_strip.GetFlyout().WantsTick(); }

    //  Where the strip's fork flyout is on the screen, in pixels; false while
    //  it is closed or the bar is.
    bool  TryGetFlyoutRect (RECT & outScreenPx) const { return m_isOpen && m_strip.GetFlyout().TryGetPlacedRect (outScreenPx); }

private:
    void  Open          ();
    void  PlaceBar      (const RECT & screen);
    void  OnSeek        (const HistoryThumbnailCell & cell);
    void  OnScrub       (uint64_t cycle, bool isFinal);
    void  ApplyScrub    (const HistoryTimelineScrubStep & step);
    void  ShowState     ();
    void  OnPointerOff  ();

    ShellHistory                  * m_history         = nullptr;
    DxuiToolbar                     m_bar;
    DxuiImageStrip                  m_strip;
    std::shared_ptr<DxuiCommand>    m_command;
    DxuiTooltip                     m_tooltip;
    HistoryTimelineScrub            m_scrub;
    ScreenTestFn                    m_screenTest;
    RECT                            m_screen          = {};
    DxuiDpiScaler                   m_scaler;
    bool                            m_isOpen          = false;
    bool                            m_isPressed       = false;   // a press on the bar, whose drag and release go to the bar too
    bool                            m_isHidden        = false;
    bool                            m_isLeftForFlyout = false;   // the pointer left the bar for the strip's flyout
    bool                            m_isFocused       = false;
    bool                            m_isPointerOver   = false;
};
