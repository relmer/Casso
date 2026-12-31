#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  WatchedFetch
//
//  One fetch of a watched opcode, or the fetch after one, as the CPU appends
//  it: the registers the instruction starts from, history's cycle count, and
//  for a JSR the watcher's key for the memory mapped at pc (0 for any other).
//
////////////////////////////////////////////////////////////////////////////////

struct WatchedFetch
{
    uint64_t  cycle  = 0;
    Word      pc     = 0;
    uint16_t  source = 0;
    Byte      sp     = 0;
    Byte      opcode = 0;
};





////////////////////////////////////////////////////////////////////////////////
//
//  FetchBuffer
//
//  The watched fetches a CPU appended and the watcher hasn't processed yet,
//  oldest first. An append is a few stores. The watcher processes the whole
//  buffer at a time: when it's full, or sooner when the watcher needs what it
//  adds up to.
//
////////////////////////////////////////////////////////////////////////////////

class FetchBuffer
{
public:
    static constexpr size_t  kCapacity = 256;

    //  The CPU's cycle count and the base added to it for history's count.
    void  SetClock (const uint64_t * cycles, const uint64_t * cycleBase) { m_cycles = cycles; m_cycleBase = cycleBase; }

    __forceinline void  Append (Word pc, Byte sp, Byte opcode, uint16_t source)
    {
        WatchedFetch  & fetch = m_fetches[m_count++];



        fetch.cycle  = GetCycle();
        fetch.pc     = pc;
        fetch.source = source;
        fetch.sp     = sp;
        fetch.opcode = opcode;
        m_lastSp     = sp;
    }

    void                           Clear     ()        { m_count = 0; }
    bool                           IsFull    () const  { return m_count == kCapacity; }
    std::span<const WatchedFetch>  Get       () const  { return { m_fetches.data(), m_count }; }
    uint64_t                       GetCycle  () const  { return *m_cycleBase + *m_cycles; }

    //  The stack pointer the last watched fetch started from, whether or not
    //  that fetch is in the buffer.
    void                           SetLastSp (Byte sp) { m_lastSp = sp; }
    Byte                           GetLastSp () const  { return m_lastSp; }

private:
    std::array<WatchedFetch, kCapacity>    m_fetches   = {};
    size_t                                 m_count     = 0;
    const uint64_t                       * m_cycles    = nullptr;
    const uint64_t                       * m_cycleBase = nullptr;
    Byte                                   m_lastSp    = 0;
};





