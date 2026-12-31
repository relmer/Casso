#pragma once

#include "Pch.h"

#include "Core/IMachineState.h"
#include "Debugger/DiagnosticsSnapshot.h"
#include "Machines/Apple2/Common/HostClock.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Oki6242
//
//  The OKI MSM6242B clock chip: sixteen 4-bit registers, with the time in BCD
//  digits in 0 to C and control bits in D to F.
//
//  The time is the time source's, plus an offset that a program changes when
//  it sets the clock. While the HOLD, STOP, or REST bit is set, the time
//  registers don't change. The chip's interrupts aren't emulated, so the
//  interrupt flag is always 0. The BUSY bit is too.
//
//  The board changes a register on the third write in a row to it, and a read
//  starts the count again.
//
////////////////////////////////////////////////////////////////////////////////

class Oki6242 : public IMachineState
{
public:
    using TimeSource = std::function<HostTime ()>;

    static constexpr int  kTimeRegisterCount = 13;
    static constexpr int  kWritesToStore     = 3;

    explicit Oki6242 (TimeSource timeSource);

    // The register's four bits. The others are 0.
    Byte  Read  (int reg);
    void  Write (int reg, Byte value);

    // Power-off clears HOLD and REST. The time isn't lost.
    void  PowerCycle ();

    void  SetTimeSource (TimeSource timeSource) { m_timeSource = std::move (timeSource); }

    // The clock's rows for the board's panel, with the time source's time now.
    // They come from the caller, because a call of the time source is an input
    // of the machine.
    DiagnosticsGroup  MakeDiagnosticsGroup (const HostTime & sourceTime) const;

    // IMachineState: the registers, and the time's difference from the time
    // source's.
    HRESULT  SaveState (StateWriter & writer) const override;
    HRESULT  LoadState (StateReader & reader) override;

    static constexpr uint32_t  kStateTag     = IMachineState::MakeTag ('O', 'K', 'I', ' ');
    static constexpr uint16_t  kStateVersion = 1;

private:
    enum Register
    {
        kSeconds   = 0x0,
        kMinutes   = 0x2,
        kHours     = 0x4,
        kHourTens  = 0x5,
        kDay       = 0x6,
        kMonth     = 0x8,
        kYear      = 0xA,
        kWeekday   = 0xC,
        kControlD  = 0xD,
        kControlE  = 0xE,
        kControlF  = 0xF
    };

    using Registers = std::array<Byte, kTimeRegisterCount>;

    static constexpr Byte  kHold       = 0x01;    // control D
    static constexpr Byte  kAdjust     = 0x08;    // control D
    static constexpr Byte  kRest       = 0x01;    // control F
    static constexpr Byte  kStop       = 0x02;    // control F
    static constexpr Byte  k24Hour     = 0x04;    // control F
    static constexpr Byte  kPm         = 0x04;    // hour tens
    static constexpr Byte  kNibble     = 0x0F;
    static constexpr int   kYearBase   = 2000;

    // Two centuries, more than a program can set the clock from any host time.
    static constexpr int64_t  kMostOffsetSeconds = 200LL * 366 * 24 * 60 * 60;

    void       Store         (int reg, Byte value);
    void       StoreControlD (Byte value);
    void       StoreControlF (Byte value);
    void       Adjust        ();
    void       Freeze        ();
    void       Unfreeze      ();
    bool       IsFrozen      () const { return m_isHeld || (m_controlF & (kRest | kStop)) != 0; }
    HostTime   GetTime       (const HostTime & sourceTime) const;
    HostTime   AddSeconds    (const HostTime & time, int64_t seconds) const;
    void       SetTime       (const Registers & registers);
    Registers  Encode        (const HostTime & time) const;
    HostTime   Decode        (const Registers & registers) const;
    bool       IsStateValid  () const;

    TimeSource  m_timeSource;
    int64_t     m_offsetSeconds = 0;
    int         m_weekdayOffset = 0;

    // The time registers while the time is frozen, and whether the clock
    // continues from them.
    Registers   m_frozen     = {};
    bool        m_isTimeSet  = false;

    bool        m_isHeld     = false;
    Byte        m_controlE   = 0;
    Byte        m_controlF   = k24Hour;
    int         m_writeCount = 0;
    int         m_writeReg   = -1;
};
