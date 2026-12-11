#pragma once

#include "Pch.h"
#include "Core/IDxuiControl.h"
#include "Core/DxuiDpiScaler.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiProgressBar
//
//  A horizontal bar with a value from 0 to 1. Idle draws nothing.
//  Indeterminate moves a block across the track as the window ticks. Running
//  and Done fill the track to the value in the theme's accent color, and
//  Failed fills it in the theme's error color. No input and no focus.
//
////////////////////////////////////////////////////////////////////////////////

class DxuiProgressBar : public IDxuiControl
{
public:
    enum class State { Idle, Indeterminate, Running, Done, Failed };

    static constexpr float    kBlockFraction = 0.25f;   // the indeterminate block, of the track's width
    static constexpr int64_t  kSweepMs       = 1500;    // one indeterminate pass across the track

    void   SetState    (State state);
    State  GetState    () const { return m_state; }
    void   SetProgress (float zeroToOne);
    float  GetProgress () const { return m_progress; }

    //  Where the indeterminate block sits, `elapsedMs` into the animation:
    //  its left edge and width within a track at trackLeft, trackWidth wide.
    //  The block enters at the left and leaves at the right, clipped to the
    //  track.
    static void  GetBlockSpan (float     trackLeft,
                               float     trackWidth,
                               int64_t   elapsedMs,
                               float   & outLeft,
                               float   & outWidth);

    void  Layout (const RECT & boundsPx, const DxuiDpiScaler & scaler) override;
    void  Paint  (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme) override;
    void  Tick   (int64_t nowMs) override;


private:
    State          m_state     = State::Idle;
    float          m_progress  = 0.0f;
    int64_t        m_startMs   = -1;     // first tick after entering Indeterminate
    int64_t        m_nowMs     = 0;
    DxuiDpiScaler  m_scaler;
};
