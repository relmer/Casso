#pragma once

#include "Pch.h"

class PrinterStatusBand;
class PrinterToolbar;





////////////////////////////////////////////////////////////////////////////////
//
//  PrinterChromeFocus
//
//  The keyboard focus of the printer window's chrome. The stops are the
//  toolbar's enabled entries left to right, then the zoom control; Tab and
//  Shift+Tab move through them and wrap. Left and Right move along the
//  toolbar, and Enter or Space activates the focused entry. On the zoom
//  control Left zooms out, Right zooms in, and Enter or Space returns to
//  100%, since the control has no key handling.
//
//  Keys that do not move focus, such as Up, Down, Page Up, Page Down and the
//  Ctrl zoom chords, are left to the window. The ring appears once a key has
//  moved focus and is cleared by a mouse press.
//
////////////////////////////////////////////////////////////////////////////////

class PrinterChromeFocus
{
public:
    using ZoomStepFn = std::function<void (int steps)>;
    using ActionFn   = std::function<void ()>;

    PrinterChromeFocus (PrinterToolbar & toolbar, PrinterStatusBand & band, ZoomStepFn onZoomStep, ActionFn onZoomReset);

    // True when the key was used here.
    bool  OnKey (const DxuiKeyEvent & ev);

    // Drops focus from a stop that has become disabled. Called each frame.
    void  Refresh ();

    // A mouse press ends keyboard focus.
    void  Clear ();

    bool  IsZoomFocused () const;

private:
    std::vector<bool>  GetStops      () const;
    void               SetStop       (int stop);
    bool               HandleStopKey (const DxuiKeyEvent & ev);

    PrinterToolbar     & m_toolbar;
    PrinterStatusBand  & m_band;
    ZoomStepFn           m_onZoomStep;
    ActionFn             m_onZoomReset;
    int                  m_stop = -1;
};
