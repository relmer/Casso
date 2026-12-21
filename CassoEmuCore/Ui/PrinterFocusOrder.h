#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  PrinterFocusOrder
//
//  The keyboard focus order of the printer window's chrome: the toolbar's
//  enabled entries left to right, then the zoom control. A stop is an index
//  into a list of flags, one per stop, true for a stop that can take focus.
//  A disabled stop is skipped, as a disabled control is not a tab stop.
//
////////////////////////////////////////////////////////////////////////////////

class PrinterFocusOrder
{
public:
    static constexpr int  kNone = -1;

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
