#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiColorFade
//
//  Fades the colors of a set of cells, such as a grid's, when they change. At
//  each paint the widget calls GetColor with a cell's index and the color it
//  should be, and draws the color returned. A cell's first color is drawn at
//  once, and a later one fades in from the color on screen. The widget has to be
//  repainted while IsActive is true. With Windows animations off, every color is
//  drawn at once.
//
////////////////////////////////////////////////////////////////////////////////

class DxuiColorFade
{
public:
    using NowFn = std::function<int64_t()>;

    static constexpr int  kFadeMs = 400;

    DxuiColorFade();

    uint32_t  GetColor (size_t index, uint32_t target, int durationMs = kFadeMs);

    //  Whether a color returned since the last call was partway through a fade.
    bool  IsActive ();

    //  The clock and the animation setting, for the tests.
    void  SetNowFn    (NowFn now)       { m_now = std::move (now); }
    void  SetAnimated (bool isAnimated) { m_isAnimated = isAnimated; }

private:
    struct Cell
    {
        uint32_t  from       = 0;
        uint32_t  to         = 0;
        int64_t   startMs    = 0;
        int       durationMs = 0;
        bool      isSet      = false;
    };

    int64_t   GetNow   () const { return m_now ? m_now() : (int64_t) GetTickCount64(); }
    uint32_t  GetFaded (const Cell & cell, int64_t now) const;

    std::vector<Cell>  m_cells;
    NowFn              m_now;
    bool               m_isAnimated = true;
    bool               m_isActive   = false;
};
