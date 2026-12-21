#pragma once

#include "Pch.h"

class PrinterStatusBand;
class PrinterToolbar;





////////////////////////////////////////////////////////////////////////////////
//
//  PrinterChromeFocus
//
//  The keyboard focus of the printer window's chrome. The stops are the
//  toolbar's enabled entries left to right, the zoom control, and the scene
//  compass while it is visible; Tab and Shift+Tab move through them and wrap.
//  Left and Right move along the toolbar, and Enter or Space activates the
//  focused entry. On the zoom control Left zooms out, Right zooms in, and
//  Enter or Space returns to 100%, since the control has no key handling.
//  On the compass the arrow keys turn the camera, and Enter, Space or Home
//  resets the view.
//
//  Keys that do not move focus, such as Up, Down, Page Up, Page Down and the
//  Ctrl zoom chords, are left to the window. The ring appears once a key has
//  moved focus and is cleared by a mouse press.
//
////////////////////////////////////////////////////////////////////////////////

class PrinterChromeFocus
{
public:
    using ZoomStepFn    = std::function<void (int steps)>;
    using CompassStepFn = std::function<void (int dx, int dy)>;
    using ActionFn      = std::function<void ()>;

    // The compass callbacks: a step left (-1) or right (+1) in dx, or up (-1)
    // or down (+1) in dy, and the reset.
    struct CompassFns
    {
        CompassStepFn  onStep;
        ActionFn       onHome;
    };

    PrinterChromeFocus (PrinterToolbar & toolbar, PrinterStatusBand & band, ZoomStepFn onZoomStep, ActionFn onZoomReset,
                        CompassFns compass);

    // True when the key was used here.
    bool  OnKey (const DxuiKeyEvent & ev);

    // Drops focus from a stop that has become disabled. Called each frame.
    void  Refresh ();

    // A mouse press ends keyboard focus.
    void  Clear ();

    bool  IsZoomFocused    () const;
    bool  IsCompassFocused () const;

    // Whether the compass is a tab stop: it is while the 3D printer is visible.
    void  SetCompassShown  (bool isShown) { m_isCompassShown = isShown; }

private:
    std::vector<bool>  GetStops         () const;
    void               SetStop          (int stop);
    bool               HandleStopKey    (const DxuiKeyEvent & ev);
    bool               HandleCompassKey (const DxuiKeyEvent & ev);

    PrinterToolbar     & m_toolbar;
    PrinterStatusBand  & m_band;
    ZoomStepFn           m_onZoomStep;
    ActionFn             m_onZoomReset;
    CompassFns           m_compass;
    int                  m_stop           = -1;
    bool                 m_isCompassShown = false;
};
