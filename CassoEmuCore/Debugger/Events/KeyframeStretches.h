#pragma once

#include "Pch.h"

#include "Debugger/Events/DebugEventJob.h"

class KeyframeStore;





////////////////////////////////////////////////////////////////////////////////
//
//  KeyframeStretches
//
//  The stretches between a keyframe store's keyframes, oldest first. Each
//  begins where the one before it ends. Sync updates the list at both ends as
//  keyframes are added, dropped and trimmed, so a store of hundreds of
//  thousands of keyframes costs a few compares per call rather than a walk
//  over all of them.
//
//  Used on the thread that runs the machine.
//
////////////////////////////////////////////////////////////////////////////////

class KeyframeStretches
{
public:
    void      Sync                  (const KeyframeStore * keyframes);
    void      Clear                 ();

    const std::deque<DebugEventBounds> &  GetStretches () const { return m_stretches; }
    size_t                                GetMadeCount () const { return m_madeCount; }

    size_t    FindFirstEndingAfter  (uint64_t position) const;

    static DebugEventBounds  MakeStretch (const KeyframeStore & keyframes, size_t index);

private:
    std::deque<DebugEventBounds>  m_stretches;
    size_t                        m_madeCount = 0;      // stretches made since construction, for tests of the cost
};
