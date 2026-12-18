#include "Pch.h"

#include "Shell/AcceleratorSlowdownGovernor.h"





////////////////////////////////////////////////////////////////////////////////
//
//  AcceleratorSlowdownGovernor::Observe
//
////////////////////////////////////////////////////////////////////////////////

void AcceleratorSlowdownGovernor::Observe (bool isSlowFrame, SlowdownReason reason)
{
    int  slowFrames = 0;



    m_frames.set (m_next, isSlowFrame);
    m_next     = (m_next + 1) % kWindowFrames;
    slowFrames = (int) m_frames.count();

    if (isSlowFrame)
    {
        m_reason = reason;
    }

    if (!m_isShown)
    {
        m_isShown     = slowFrames >= kShowFrames;
        m_shownFrames = 0;

        return;
    }

    m_shownFrames++;

    if (slowFrames < kHideFrames && m_shownFrames >= kMinShownFrames)
    {
        m_isShown = false;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  AcceleratorSlowdownGovernor::Reset
//
////////////////////////////////////////////////////////////////////////////////

void AcceleratorSlowdownGovernor::Reset (SlowdownReason shown)
{
    *this     = AcceleratorSlowdownGovernor();
    m_reason  = shown;
    m_isShown = shown != SlowdownReason::None;
}
