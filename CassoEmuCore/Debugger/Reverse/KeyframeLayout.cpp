#include "Pch.h"

#include "Debugger/Reverse/KeyframeLayout.h"
#include "Debugger/Reverse/KeyframeStore.h"





////////////////////////////////////////////////////////////////////////////////
//
//  KeyframeLayout::GetStateRoom
//
////////////////////////////////////////////////////////////////////////////////

size_t KeyframeLayout::GetStateRoom (size_t stateBytes)
{
    return stateBytes + stateBytes / kStateGrowth;
}





////////////////////////////////////////////////////////////////////////////////
//
//  KeyframeLayout::GetPackedBound
//
////////////////////////////////////////////////////////////////////////////////

size_t KeyframeLayout::GetPackedBound (size_t stateBytes)
{
    size_t  stateRoom = GetStateRoom (stateBytes);



    return stateRoom + stateRoom / kPackOverhead + kPackSlack;
}





////////////////////////////////////////////////////////////////////////////////
//
//  KeyframeLayout::GetGroupSlots
//
////////////////////////////////////////////////////////////////////////////////

size_t KeyframeLayout::GetGroupSlots (const KeyframeSettings & settings)
{
    return static_cast<size_t> (settings.wholeEvery) + kInFlight;
}





////////////////////////////////////////////////////////////////////////////////
//
//  KeyframeLayout::GetLeastArena
//
//  A group ends when HasGroupRoom is false, so the arena doesn't need room for
//  wholeEvery keyframes at the packer's worst case. With a state of several
//  megabytes, that is more than the default budget.
//
////////////////////////////////////////////////////////////////////////////////

size_t KeyframeLayout::GetLeastArena (const KeyframeSettings & settings, size_t stateBytes, size_t groupBytes)
{
    size_t  bound      = GetPackedBound (stateBytes);
    size_t  leastGroup = std::min (static_cast<size_t> (settings.wholeEvery), kLeastGroup);



    return std::max (groupBytes, leastGroup * bound) + (kInFlight + kWrapRoom) * bound;
}





////////////////////////////////////////////////////////////////////////////////
//
//  KeyframeLayout::HasGroupRoom
//
//  The newest group is never dropped, so it ends while the arena has
//  room for every keyframe in flight, the next whole snapshot, and what is
//  lost where the arena wraps. Then the group can be dropped.
//
////////////////////////////////////////////////////////////////////////////////

bool KeyframeLayout::HasGroupRoom (size_t arenaBytes, size_t groupBytes, size_t stateBytes)
{
    return groupBytes + (kInFlight + kWrapRoom) * GetPackedBound (stateBytes) <= arenaBytes;
}





////////////////////////////////////////////////////////////////////////////////
//
//  KeyframeLayout::ComputeLayout
//
//  The table has one slot per kBudgetPerEntry bytes of budget, and room for
//  the newest group, however long, within half of it. The arena is the rest
//  of the budget after the table and the unpacked newest whole snapshot, and
//  never smaller than the least arena, so a store whose budget is too small
//  for that has more than its budget.
//
////////////////////////////////////////////////////////////////////////////////

void KeyframeLayout::ComputeLayout (
    const KeyframeSettings  & settings,
    size_t                    stateBytes,
    size_t                    groupLength,
    size_t                    groupBytes,
    size_t                    entryBytes,
    size_t                  & outSlotCount,
    size_t                  & outArenaBytes)
{
    size_t  groupSlots   = std::max (GetGroupSlots (settings), groupLength + kInFlight);
    size_t  minimumArena = GetLeastArena (settings, stateBytes, groupBytes);
    size_t  overhead     = 0;



    outSlotCount  = std::max (settings.budgetBytes / kBudgetPerEntry, 2 * groupSlots);
    overhead      = outSlotCount * entryBytes + stateBytes;
    outArenaBytes = (settings.budgetBytes > overhead) ? settings.budgetBytes - overhead : 0;
    outArenaBytes = std::max (outArenaBytes, minimumArena);
}





////////////////////////////////////////////////////////////////////////////////
//
//  KeyframeLayout::ComputeFitLayout
//
//  A slot for every keyframe of the average packed size the budget fits,
//  and the rest for the arena. Never fewer slots than slotCount, and never
//  an arena smaller than the least arena.
//
////////////////////////////////////////////////////////////////////////////////

void KeyframeLayout::ComputeFitLayout (
    const KeyframeSettings  & settings,
    size_t                    collected,
    size_t                    storedBytes,
    size_t                    wholeBytes,
    size_t                    groupBytes,
    size_t                    slotCount,
    size_t                    entryBytes,
    size_t                  & outSlotCount,
    size_t                  & outArenaBytes)
{
    size_t  average    = (collected > 0) ? storedBytes / collected : kBudgetPerEntry;
    size_t  usable     = (settings.budgetBytes > wholeBytes) ? settings.budgetBytes - wholeBytes : 0;
    size_t  leastArena = GetLeastArena (settings, wholeBytes, groupBytes);



    outSlotCount  = std::max (usable / (average + entryBytes), slotCount);
    outArenaBytes = (usable > outSlotCount * entryBytes) ? usable - outSlotCount * entryBytes : 0;
    outArenaBytes = std::max (outArenaBytes, leastArena);
}





////////////////////////////////////////////////////////////////////////////////
//
//  KeyframeLayout::IsGroupDone
//
//  The newest group has longestGroup keyframes, or it has wholeEvery and its
//  differences have grown: each recent one packs groupDrift bytes larger than
//  the group's first ones, and that growth over the group's length so far
//  costs at least its whole snapshot, so a new whole snapshot costs less than
//  going on. Differences that stay the same size end a group once they pack
//  to kMostWholes whole snapshots, which bounds the history one drop takes.
//  A group also ends before it fills half the table, so a full table always
//  has an older group to drop.
//
////////////////////////////////////////////////////////////////////////////////

bool KeyframeLayout::IsGroupDone (
    const KeyframeSettings  & settings,
    size_t                    groupLength,
    size_t                    slotCount,
    size_t                    groupDiffs,
    size_t                    groupDrift,
    size_t                    groupWhole)
{
    size_t  halfTable = slotCount / 2;
    bool    isLongest = groupLength >= settings.longestGroup || groupLength + kInFlight >= halfTable;
    bool    isLeast   = groupLength >= settings.wholeEvery;
    bool    isPaid    = groupDrift > 0 && groupDrift * groupLength >= groupWhole;
    bool    isLargest = groupDiffs >= groupWhole * kMostWholes;



    return isLongest || (isLeast && (isPaid || isLargest));
}
