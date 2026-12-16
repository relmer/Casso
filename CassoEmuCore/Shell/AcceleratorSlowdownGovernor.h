#pragma once

#include "Pch.h"

#include "Ui/UiCommandTypes.h"





////////////////////////////////////////////////////////////////////////////////
//
//  AcceleratorSlowdownGovernor
//
//  Decides when the status bar shows that an accelerated CPU is slowed, so a
//  click or a joystick read doesn't make it flicker. It is fed one frame at a
//  time. The reason appears once most of the last kWindowFrames frames were
//  slow, and stays for at least kMinShownFrames.
//
////////////////////////////////////////////////////////////////////////////////

class AcceleratorSlowdownGovernor
{
public:
    static constexpr int  kWindowFrames   = 15;
    static constexpr int  kShowFrames     = 12;
    static constexpr int  kHideFrames     = 8;
    static constexpr int  kMinShownFrames = 30;

    void            Observe (bool isSlowFrame, SlowdownReason reason);
    // A reason given here is shown from the start.
    void            Reset   (SlowdownReason shown = SlowdownReason::None);

    SlowdownReason  GetShownReason () const { return m_isShown ? m_reason : SlowdownReason::None; }

private:
    std::bitset<kWindowFrames>  m_frames;
    size_t                      m_next        = 0;
    int                         m_shownFrames = 0;
    bool                        m_isShown     = false;
    SlowdownReason              m_reason      = SlowdownReason::None;
};
