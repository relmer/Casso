#pragma once

#include "Pch.h"

#include "Machines/Apple2/Common/HostClock.h"

class HostInputGate;
class InputJournal;
struct InputRecord;





////////////////////////////////////////////////////////////////////////////////
//
//  HostTimeInput
//
//  The host time a clock in the machine reads, which is an input from outside
//  the machine. With a journal attached, each time read is journaled. Behind
//  live, when HostInputGate::IsHeld returns true, Read returns the journaled
//  time instead, so a replay reads exactly what the live run read.
//
//  A machine can have several clocks. The detail of a journal record is the id
//  of the clock that read it: kNoSlotClock, the slot of a clock card, or
//  kZRamClock.
//
////////////////////////////////////////////////////////////////////////////////

class HostTimeInput
{
public:
    using TimeSource = std::function<HostTime ()>;

    static constexpr uint16_t  kNoSlotClock = 0;
    static constexpr uint16_t  kZRamClock   = 8;      // after the slots, 1 to 7

    HostTimeInput (TimeSource timeSource, uint16_t clockId);

    void      SetTimeSource    (TimeSource timeSource)      { m_timeSource = std::move (timeSource); }
    void      SetInputJournal  (InputJournal * journal)     { m_inputJournal = journal; }
    void      SetHostInputGate (const HostInputGate * gate) { m_inputGate = gate; }

    HostTime  Read             ();

    //  The time Read would return, with nothing journaled and no time taken
    //  from a replay's queue, for a panel.
    HostTime  Peek             () const;
    bool      ApplyInput       (const InputRecord & record);

    //  Drops any journaled time not yet read, for a load of a saved state.
    void      ClearReplay      () { m_replayed.clear(); }

private:
    static constexpr int  kHundredthsPerSecond = 100;

    static uint64_t  PackTime   (const HostTime & time);
    static HostTime  UnpackTime (uint64_t packed);

    TimeSource               m_timeSource;
    uint16_t                 m_clockId      = kNoSlotClock;
    InputJournal           * m_inputJournal = nullptr;
    const HostInputGate    * m_inputGate    = nullptr;
    std::deque<uint64_t>     m_replayed;                 // journaled host times, packed, for a replay to read in order
};
