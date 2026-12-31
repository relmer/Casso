#pragma once

#include "Pch.h"
#include "Debugger/Reverse/ReplayStackLevel.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Z80CallSearch
//
//  Finds where a step back over or a step back out in Z80 code lands, from the
//  Z80's instructions before the current one, newest first.
//
//  A step back over goes to the instruction before, or to the call when that
//  was the return from it, or to the first pass when it was a repeating block
//  instruction. A step back out goes to the newest call that hasn't returned.
//
//  CP/M's BDOS and many programs switch to another stack, so a higher stack
//  pointer alone doesn't end a call. One less than kSameStackBytes higher is
//  on the same stack and does. A RET can jump to an address that the program
//  pushed. That is a return with no call, and one instruction to step back over.
//
////////////////////////////////////////////////////////////////////////////////

class Z80CallSearch
{
public:
    enum class Result
    {
        Search,         // take the next earlier instruction
        Here,           // the instruction just taken is where the step lands
        Previous,       // the one taken before it is
        First,          // the first one taken is
    };

    void    BeginOver   (Word pc, Word sp);
    void    BeginOut    (Word sp);

    Result  TakeEarlier (const ReplayStackLevel & level);

    //  Whether every instruction taken is a pass of one repeating block
    //  instruction. The last one taken is then where the step lands if there
    //  are no more.
    bool    IsInBlock   () const { return m_isInBlock; }

private:
    static constexpr int  kReturnAddressBytes = 2;
    static constexpr int  kMaxInlineBytes     = 0x100;
    static constexpr int  kSameStackBytes     = 0x100;

    static int  GetDistance   (Word from, Word to) { return (int16_t) (Word) (to - from); }
    bool        IsTakenCall   (const ReplayStackLevel & level) const;
    bool        IsTakenReturn (const ReplayStackLevel & level) const;
    bool        IsCallerOf    (const ReplayStackLevel & level) const;
    bool        HasEnded      (Word sp) const;
    Result      TakeFirst     (const ReplayStackLevel & level);
    Result      TakeOver      (const ReplayStackLevel & level);
    Result      TakeOut       (const ReplayStackLevel & level);

    std::bitset<0x10000>  m_levels;                 // the stack pointers since, for a step out
    Word                  m_startPc   = 0;
    Word                  m_startSp   = 0;
    Word                  m_nextSp    = 0;          // after the instruction to take next
    Word                  m_blockPc   = 0;
    bool                  m_isOut     = false;
    bool                  m_isFirst   = false;
    bool                  m_isInBlock = false;
};
