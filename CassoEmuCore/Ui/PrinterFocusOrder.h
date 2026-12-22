#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  PrinterFocusOrder
//
//  The keyboard focus order of the printer window's chrome: the toolbar's
//  enabled entries left to right, then the zoom control, then the scene
//  compass while the 3D printer is visible. A stop is an index into a list of
//  flags, one per stop, true for a stop that can take focus. A disabled or
//  hidden stop is skipped, as a disabled control is not a tab stop.
//
////////////////////////////////////////////////////////////////////////////////

class PrinterFocusOrder
{
public:
    static constexpr int  kNone = -1;

    // The stop list for toolbar entries with these enabled flags: the
    // entries, the zoom control, which can always take focus, and the
    // compass, which can while it is visible.
    static std::vector<bool>  MakeStops (const std::vector<bool> & entries, bool isCompassShown);

    static int  GetZoomStop    (int entryCount) { return entryCount; }
    static int  GetCompassStop (int entryCount) { return entryCount + 1; }

    // The stop after `current` among the first `count` stops, in the direction
    // given. With `doesWrap` the order continues past either end; without it,
    // `current` is returned at an end. From kNone the first stop (forward) or
    // last stop (backward) that can take focus is returned. kNone is returned
    // when no stop can take focus.
    static int  GetNext (const std::vector<bool> & canFocus,
                         int                       count,
                         int                       current,
                         bool                      isForward,
                         bool                      doesWrap);
};
