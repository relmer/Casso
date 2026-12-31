#include "Pch.h"

#include "Debugger/Reverse/Z80CallSearch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Z80CallSearch::BeginOver
//
////////////////////////////////////////////////////////////////////////////////

void Z80CallSearch::BeginOver (Word pc, Word sp)
{
    m_startPc   = pc;
    m_startSp   = sp;
    m_nextSp    = sp;
    m_isOut     = false;
    m_isFirst   = true;
    m_isInBlock = false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Z80CallSearch::BeginOut
//
////////////////////////////////////////////////////////////////////////////////

void Z80CallSearch::BeginOut (Word sp)
{
    m_levels.reset();
    m_levels[sp] = true;

    m_startSp   = sp;
    m_nextSp    = sp;
    m_isOut     = true;
    m_isFirst   = true;
    m_isInBlock = false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Z80CallSearch::TakeEarlier
//
////////////////////////////////////////////////////////////////////////////////

Z80CallSearch::Result Z80CallSearch::TakeEarlier (const ReplayStackLevel & level)
{
    Result  result = m_isOut ? TakeOut (level) : m_isFirst ? TakeFirst (level) : TakeOver (level);



    m_isFirst = false;
    m_nextSp  = level.sp;

    return result;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Z80CallSearch::TakeFirst
//
////////////////////////////////////////////////////////////////////////////////

Z80CallSearch::Result Z80CallSearch::TakeFirst (const ReplayStackLevel & level)
{
    m_isInBlock = level.kind == Z80FlowKind::RepeatingBlock;
    m_blockPc   = level.pc;

    return (m_isInBlock || IsTakenReturn (level)) ? Result::Search : Result::Here;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Z80CallSearch::TakeOver
//
//  The return was from the newest call at the level it returned to, unless the
//  routine around it began, or another call at that level ended, since.
//
////////////////////////////////////////////////////////////////////////////////

Z80CallSearch::Result Z80CallSearch::TakeOver (const ReplayStackLevel & level)
{
    int   above     = GetDistance (m_startSp, level.sp);
    bool  isAtLevel = above == 0;



    if (m_isInBlock)
    {
        return (level.pc == m_blockPc) ? Result::Search : Result::Previous;
    }

    if (isAtLevel && IsTakenCall (level))
    {
        return IsCallerOf (level) ? Result::Here : Result::First;
    }

    if ((above > 0 && above < kSameStackBytes) || (m_nextSp == m_startSp && IsTakenReturn (level)))
    {
        return Result::First;
    }

    return Result::Search;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Z80CallSearch::TakeOut
//
////////////////////////////////////////////////////////////////////////////////

Z80CallSearch::Result Z80CallSearch::TakeOut (const ReplayStackLevel & level)
{
    if (IsTakenCall (level) && !HasEnded (level.sp))
    {
        return Result::Here;
    }

    m_levels[level.sp] = true;

    return Result::Search;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Z80CallSearch::IsTakenCall
//
////////////////////////////////////////////////////////////////////////////////

bool Z80CallSearch::IsTakenCall (const ReplayStackLevel & level) const
{
    bool  isCall = level.kind == Z80FlowKind::Call || level.kind == Z80FlowKind::ConditionalCall || level.kind == Z80FlowKind::Restart;



    return isCall && GetDistance (m_nextSp, level.sp) == kReturnAddressBytes;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Z80CallSearch::IsTakenReturn
//
////////////////////////////////////////////////////////////////////////////////

bool Z80CallSearch::IsTakenReturn (const ReplayStackLevel & level) const
{
    bool  isReturn = level.kind == Z80FlowKind::Return || level.kind == Z80FlowKind::ConditionalReturn;



    return isReturn && GetDistance (level.sp, m_nextSp) == kReturnAddressBytes;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Z80CallSearch::IsCallerOf
//
//  Whether the call returns to where the search began, or to inline bytes just
//  before it.
//
////////////////////////////////////////////////////////////////////////////////

bool Z80CallSearch::IsCallerOf (const ReplayStackLevel & level) const
{
    static constexpr int  kCallBytes    = 3;
    static constexpr int  kRestartBytes = 1;
    int                   returnPc      = level.pc + (level.kind == Z80FlowKind::Restart ? kRestartBytes : kCallBytes);



    return m_startPc >= returnPc && m_startPc <= returnPc + kMaxInlineBytes;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Z80CallSearch::HasEnded
//
//  Whether the call made at a level has ended: the stack pointer has been at
//  that level or above it on the same stack since.
//
////////////////////////////////////////////////////////////////////////////////

bool Z80CallSearch::HasEnded (Word sp) const
{
    for (int above = 0; above < kSameStackBytes; above++)
    {
        if (m_levels[(Word) (sp + above)])
        {
            return true;
        }
    }

    return false;
}
