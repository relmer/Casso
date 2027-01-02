#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  HistorySpan
//
//  The machine's place in reverse execution's history: whether recording
//  is on, whether the machine is live (at the end of history) or behind
//  it, and where history ended when the machine left live.
//  Pure state: each query takes the machine's position or cycle now.
//
////////////////////////////////////////////////////////////////////////////////

class HistorySpan
{
public:
    void  Start ();
    void  Stop  ();

    //  A replay of history starts or ends.
    void  SetReplaying (bool isReplaying);

    //  The machine moves into history: history ends at position and cycle.
    //  False when it was already behind live.
    bool  Leave (uint64_t position, uint64_t cycle);

    //  The machine is at the end of history.
    void  BecomeLive ();

    //  A debugger edit or disk change while live, stored as a boundary before
    //  the next instruction; TakeEdit returns whether one was pending and
    //  clears it.
    void  MarkEdit () { m_isEditPending = true; }
    bool  TakeEdit ();

    //  The stretch the machine last ran an instruction in behind live.
    void  SetHere (uint64_t start, uint64_t end) { m_hereStart = start; m_hereEnd = end; }
    bool  IsHere  (uint64_t position) const      { return position >= m_hereStart && position < m_hereEnd; }

    //  The first position after that stretch.
    uint64_t  GetHereEnd         () const { return m_hereEnd; }

    bool      IsRecording        () const { return m_isRecording; }
    bool      IsLive             () const { return m_isLive; }
    bool      IsInHistory        () const { return m_isRecording && !m_isLive; }

    //  Whether the event logs add what the machine does now: always while
    //  history is off, and otherwise only while the machine is live and not
    //  replaying history. The event feed tests this on every event, so it is a
    //  flag, updated by each function here that changes it, and the feed has
    //  its address.
    bool          IsLogging      () const { return m_isLogging; }
    const bool *  GetLoggingPtr  () const { return &m_isLogging; }

    //  The newest position history has: the machine's while live, where it
    //  left live otherwise. The cycle likewise.
    uint64_t  GetLiveEndPosition (uint64_t position) const { return m_isLive ? position : m_liveEndPosition; }
    uint64_t  GetLiveEndCycle    (uint64_t cycle) const    { return m_isLive ? cycle : m_liveEndCycle; }

    //  Where history ended when the machine last left live.
    uint64_t  GetLeftAt          () const { return m_liveEndPosition; }
    uint64_t  GetLeftCycle       () const { return m_liveEndCycle; }

private:
    void  UpdateLogging ();

    bool      m_isRecording     = false;
    bool      m_isLive          = true;
    bool      m_isReplaying     = false;
    bool      m_isLogging       = true;
    bool      m_isEditPending   = false;
    uint64_t  m_liveEndPosition = 0;
    uint64_t  m_liveEndCycle    = 0;
    uint64_t  m_hereStart       = 0;
    uint64_t  m_hereEnd         = 0;
};
