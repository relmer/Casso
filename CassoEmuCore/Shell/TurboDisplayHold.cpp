#include "Pch.h"

#include "Shell/TurboDisplayHold.h"





////////////////////////////////////////////////////////////////////////////////
//
//  TurboDisplayHold::Observe
//
////////////////////////////////////////////////////////////////////////////////

void TurboDisplayHold::Observe (TurboReason reason)
{
    if (reason != TurboReason::None)
    {
        m_shown      = reason;
        m_idleFrames = 0;

        return;
    }

    if (m_shown != TurboReason::None && ++m_idleFrames >= kHoldFrames)
    {
        m_shown = TurboReason::None;
    }
}
