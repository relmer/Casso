#pragma once

#include "Pch.h"

struct DxuiMouseEvent;





////////////////////////////////////////////////////////////////////////////////
//
//  DoublePress
//
//  Finds the second press of a double-click, for a graph whose presses also
//  start drags.
//
////////////////////////////////////////////////////////////////////////////////

class DoublePress
{
public:
    //  Whether a press is a double-click's second. The next press after that
    //  one is a first press again.
    bool  Press (const DxuiMouseEvent & ev);
    void  Reset () { m_last.reset(); }

private:
    struct Last
    {
        ULONGLONG  time = 0;
        POINT      at   = {};
    };

    std::optional<Last>  m_last;
};
