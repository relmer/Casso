#pragma once

#include "Pch.h"

#include "Core/IMachineState.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Apple3Access
//
//  What a CPU cycle accesses, for the 1 MHz rule. Fspace is the VIAs, the
//  6551 and the clock chip.
//
////////////////////////////////////////////////////////////////////////////////

enum class Apple3Access
{
    Ram,
    Rom,
    Io,
    Fspace,
};





////////////////////////////////////////////////////////////////////////////////
//
//  Apple3TimeBase
//
//  The Apple ///'s time, counted in ticks of the 2 MHz clock. A line is 130
//  ticks, the last one stretched by two master clock periods, so a line is
//  912 master clock periods; a frame is 262 scan lines. A CPU cycle costs one tick,
//  or two when the cycle runs at 1 MHz: with the 1 MHz mode selected, for an
//  access to the VIAs, the 6551 or the clock chip, and for a RAM access while
//  the display or a RAM refresh is under way. The video counter runs at
//  1 MHz, so each of a line's 65 states is two ticks; states 25 to 64 of
//  lines 0 to 191 are displayed.
//
//  Devices count time in master clock periods, which do not depend on the
//  CPU's speed.
//
////////////////////////////////////////////////////////////////////////////////

class Apple3TimeBase : public IMachineState
{
public:
    static constexpr uint32_t  kTicksPerLine         = 130;
    static constexpr uint32_t  kTicksPerState        = 2;
    static constexpr uint32_t  kStatesPerLine        = kTicksPerLine / kTicksPerState;
    static constexpr uint32_t  kFirstDisplayedState  = 25;
    static constexpr uint32_t  kLinesPerFrame        = 262;
    static constexpr uint32_t  kDisplayedLines       = 192;
    static constexpr uint32_t  kMasterPerTick        = 7;
    static constexpr uint32_t  kMasterPerLine        = 912;
    static constexpr uint32_t  kRefreshStatesPerLine = 16;
    static constexpr uint64_t  kMasterClockHz        = 14318180;
    static constexpr uint64_t  kMsPerSecond          = 1000;
    static constexpr uint64_t  kTicksPerFrame        = (uint64_t) kTicksPerLine * kLinesPerFrame;

    static constexpr uint32_t  kStateTag     = IMachineState::MakeTag ('A', '3', 'T', 'B');
    static constexpr uint16_t  kStateVersion = 1;

    void       SetOneMhz       (bool oneMhz)   { m_isOneMhz   = oneMhz; }
    void       SetScreenOn     (bool screenOn) { m_isScreenOn = screenOn; }
    bool       IsOneMhz        () const        { return m_isOneMhz; }
    bool       IsScreenOn      () const        { return m_isScreenOn; }

    uint32_t   ChargeCycle     (Apple3Access access);
    uint32_t   ChargeCycles    (uint32_t cycles, Apple3Access access);

    uint64_t   GetTicks        () const        { return m_ticks; }
    uint64_t   GetMasterClocks () const;
    uint32_t   GetLine         () const        { return m_line; }

    //  The first line whose displayed part has not started.
    uint32_t  GetFirstUndrawnLine () const        { return m_line + (GetStateInLine() < kFirstDisplayedState ? 0 : 1); }
    uint32_t  GetTickInLine       () const        { return m_tickInLine; }
    uint32_t  GetStateInLine      () const        { return m_tickInLine / kTicksPerState; }
    bool      IsDisplayActive     () const;
    bool      IsBlanked           () const        { return m_line >= kDisplayedLines || GetStateInLine() < kFirstDisplayedState; }

    //  The first tick count at which GetMasterClocks is at least `master`,
    //  which is not before the current line, and the tick count at which
    //  vertical blank next starts or ends.
    uint64_t   GetTicksAtMaster      (uint64_t master) const;
    uint64_t   GetTicksAtBlankChange () const;

    //  How many times BL has gone from high to low since power on, which is at
    //  the start of each displayed line, and the tick count at which it will
    //  have done so `count` more times.
    uint64_t   GetBlankingEnds       () const;
    uint64_t   GetTicksAtBlankingEnd (uint32_t count) const;

    //  The time in whole milliseconds, and the tick count at which it next
    //  changes.
    uint64_t   GetMilliseconds           () const { return GetMasterClocks() * kMsPerSecond / kMasterClockHz; }
    uint64_t   GetTicksAtNextMillisecond () const;

    //  Whether a state of the line is a RAM refresh state. The decode ROM that
    //  places them is not documented, so the refresh states are spread evenly
    //  through the line, and their count is calibrated to Apple's averages of
    //  1.8 MHz with the screen off and 1.4 MHz with it on. The state count and
    //  the refresh count have no common factor, so the product walks every
    //  residue once and exactly kRefreshStatesPerLine states qualify.
    static constexpr bool  IsRefreshState (uint32_t state) { return (state * kRefreshStatesPerLine) % kStatesPerLine < kRefreshStatesPerLine; }

    HRESULT    SaveState       (StateWriter & writer) const override;
    HRESULT    LoadState       (StateReader & reader) override;

private:
    void       Advance         (uint32_t ticks);

    uint64_t   m_ticks      = 0;
    uint64_t   m_lines      = 0;          // lines completed since power on
    uint32_t   m_line       = 0;          // line within the frame
    uint32_t   m_tickInLine = 0;
    bool       m_isOneMhz   = false;
    bool       m_isScreenOn = false;
};





////////////////////////////////////////////////////////////////////////////////
//
//  Advance
//
////////////////////////////////////////////////////////////////////////////////

__forceinline void Apple3TimeBase::Advance (uint32_t ticks)
{
    m_ticks      += ticks;
    m_tickInLine += ticks;

    while (m_tickInLine >= kTicksPerLine)
    {
        m_tickInLine -= kTicksPerLine;
        m_lines++;
        m_line = (m_line + 1) % kLinesPerFrame;
    }
}
