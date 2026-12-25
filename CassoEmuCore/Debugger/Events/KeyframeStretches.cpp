#include "Pch.h"

#include "Debugger/Events/KeyframeStretches.h"

#include "Debugger/Reverse/KeyframeStore.h"





////////////////////////////////////////////////////////////////////////////////
//
//  KeyframeStretches::Sync
//
//  Drops the stretches whose keyframe is gone from the oldest end, then the
//  ones at the newest end that no longer match the store after a trim, then
//  adds one for each keyframe since. A store whose oldest keyframe is not the
//  oldest stretch's start has been cleared and started over, and the list is
//  made again.
//
////////////////////////////////////////////////////////////////////////////////

void KeyframeStretches::Sync (const KeyframeStore * keyframes)
{
    size_t    count = (keyframes != nullptr) ? keyframes->GetArena().GetCount() : 0;
    uint64_t  first = 0;



    if (count < 2)
    {
        Clear();
        return;
    }

    first = keyframes->GetArena().GetInfo (0).position;

    while (!m_stretches.empty() && m_stretches.front().startPosition < first)
    {
        m_stretches.pop_front();
    }

    if (!m_stretches.empty() && m_stretches.front().startPosition != first)
    {
        Clear();
    }

    while (m_stretches.size() > count - 1)
    {
        m_stretches.pop_back();
    }

    while (!m_stretches.empty() && m_stretches.back() != MakeStretch (*keyframes, m_stretches.size() - 1))
    {
        m_stretches.pop_back();
    }

    while (m_stretches.size() < count - 1)
    {
        m_stretches.push_back (MakeStretch (*keyframes, m_stretches.size()));
        m_madeCount++;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  KeyframeStretches::Clear
//
////////////////////////////////////////////////////////////////////////////////

void KeyframeStretches::Clear()
{
    m_stretches.clear();
}





////////////////////////////////////////////////////////////////////////////////
//
//  KeyframeStretches::FindFirstEndingAfter
//
//  The index of the first stretch that ends after position, or the count
//  when none does. The stretches' ends rise with their starts.
//
////////////////////////////////////////////////////////////////////////////////

size_t KeyframeStretches::FindFirstEndingAfter (uint64_t position) const
{
    auto  at = std::ranges::partition_point (m_stretches, [position] (const DebugEventBounds & each) { return each.endPosition <= position; });



    return (size_t) (at - m_stretches.begin());
}





////////////////////////////////////////////////////////////////////////////////
//
//  KeyframeStretches::MakeStretch
//
//  From keyframe index to the next.
//
////////////////////////////////////////////////////////////////////////////////

DebugEventBounds KeyframeStretches::MakeStretch (
    const KeyframeStore  & keyframes,
    size_t                 index)
{
    const KeyframeInfo  & start = keyframes.GetArena().GetInfo (index);
    const KeyframeInfo  & next  = keyframes.GetArena().GetInfo (index + 1);



    return { start.position, next.position };
}





