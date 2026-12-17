#pragma once

#include "Pch.h"

#include "Ui/UiCommandTypes.h"





////////////////////////////////////////////////////////////////////////////////
//
//  TurboDisplayHold
//
//  The turbo reason for the status bar. A load pauses its turbo between
//  reads, so the reason remains on the status bar for kHoldFrames after the
//  turbo ends, and the speed doesn't alternate between Max and the
//  machine's speed. It is fed one frame at a time.
//
////////////////////////////////////////////////////////////////////////////////

class TurboDisplayHold
{
public:
    static constexpr int  kHoldFrames = 30;

    void         Observe        (TurboReason reason);
    TurboReason  GetShownReason () const { return m_shown; }

private:
    TurboReason  m_shown      = TurboReason::None;
    int          m_idleFrames = 0;
};
