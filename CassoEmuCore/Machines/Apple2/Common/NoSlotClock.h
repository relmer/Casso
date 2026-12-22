#pragma once

#include "Pch.h"
#include "Debugger/IDiagnosticsProvider.h"
#include "Core/IMachineState.h"
#include "Machines/Apple2/Apple2cPlus/MigChip.h"
#include "Machines/Apple2/Common/HostClock.h"

class HostInputGate;
class InputJournal;
struct InputRecord;





////////////////////////////////////////////////////////////////////////////////
//
//  NoSlotClock
//
//  A DS1216-style no-slot clock under the internal ROM at $C3xx and $C8xx.
//  It is locked until a program matches a 64-bit pattern with writes of
//  address bit 0 (address bit 2 clear). Once the pattern completes, 64
//  accesses read the clock registers one bit at a time in data bit 0 (address
//  bit 2 set), or write them (address bit 2 clear). Locked or not, every
//  access returns the ROM byte it was given, apart from data bit 0 of an
//  unlocked read.
//
//  Registers, BCD, bit 0 first: hundredths, seconds, minutes, hours, day of
//  week (1 is Sunday; bit 4 disables reset), day of month, month, year.
//
//  Each read of the host time is an input from outside the machine. With a
//  journal attached, the clock journals the time it read. Behind live, when
//  HostInputGate::IsHeld returns true, it reads the journaled time instead,
//  so a replay reads exactly what the live run read.
//
////////////////////////////////////////////////////////////////////////////////

class NoSlotClock : public IRomWindowHandler, public IDiagnosticsProvider, public IMachineState
{
public:
    using TimeSource = std::function<HostTime ()>;

    explicit NoSlotClock (TimeSource timeSource);

    // IRomWindowHandler. The ROM byte is not available here, so this takes no
    // access; the router calls OnInternalRomAccess.
    bool  OnRomWindowAccess (Word address, bool isWrite, Byte value, Byte & outValue) override;
    bool  HandlesPage       (int page) const override { return page == kSlot3Page || page == kExpansionPage; }

    Byte  OnInternalRomAccess (Word address, Byte romByte);

    void  SetTimeSource    (TimeSource timeSource)      { m_timeSource = std::move (timeSource); }
    void  SetInputJournal  (InputJournal * journal)     { m_inputJournal = journal; }
    void  SetHostInputGate (const HostInputGate * gate) { m_inputGate = gate; }
    bool  ApplyInput       (const InputRecord & record);
    void  Reset            ();
    void  PowerCycle       ();

    // IMachineState: the registers, the unlock progress and the offset from
    // host time. A load drops any journaled time not yet read.
    HRESULT  SaveState (StateWriter & writer) const override;
    HRESULT  LoadState (StateReader & reader) override;

    //  Drops any journaled time not yet read, for a load with no clock section.
    void     ClearReplay () { m_replayed.clear(); }

    static constexpr uint32_t  kStateTag     = IMachineState::MakeTag ('N', 'S', 'C', ' ');
    static constexpr uint16_t  kStateVersion = 1;

    bool     IsUnlocked      () const { return m_unlocked; }
    bool     IsResetDisabled () const { return m_resetDisable; }
    int      GetBitIndex     () const { return m_bitIndex; }
    int64_t  GetOffsetSeconds() const { return m_offsetSeconds; }

    //  IDiagnosticsProvider: the unlock pattern's progress, the bit the next access reads, and the time last read.
    std::string  GetDiagnosticsId    () const override { return "no-slot-clock"; }
    std::string  GetDiagnosticsTitle () const override { return "No-Slot Clock"; }
    void         GetDiagnostics      (DiagnosticsSnapshot & snapshot) const override;

private:
    static constexpr int   kSlot3Page           = 0xC3;
    static constexpr int   kExpansionPage       = 0xC8;
    static constexpr int   kBitsPerByte         = 8;
    static constexpr int   kRegisterCount       = 8;
    static constexpr int   kBitCount            = kRegisterCount * kBitsPerByte;
    static constexpr Word  kReadBit             = 0x04;
    static constexpr Word  kDataBit             = 0x01;
    static constexpr Byte  kResetDisableBit     = 0x10;
    static constexpr Byte  kDayOfWeekMask       = 0x07;
    static constexpr Byte  kTwelveHourBit       = 0x80;
    static constexpr Byte  kPmBit               = 0x20;
    static constexpr Byte  kTwelveHourMask      = 0x1F;
    static constexpr Byte  kTwentyFourHourMask  = 0x3F;
    static constexpr Byte  kNibbleMask          = 0x0F;
    static constexpr int   kHoursPerHalfDay     = 12;
    static constexpr int   kBcdBase             = 10;
    static constexpr int   kBcdShift            = 4;
    static constexpr int   kYearBase            = 2000;
    static constexpr int   kYearModulus         = 100;
    static constexpr int   kMonthsPerYear       = 12;
    static constexpr int   kMaxDayOfMonth       = 31;
    static constexpr int   kHundredthsPerSecond = 100;

    using Registers = std::array<Byte, kRegisterCount>;

    static constexpr Registers  kPattern = { 0xC5, 0x3A, 0xA3, 0x5C, 0xC5, 0x3A, 0xA3, 0x5C };

    enum Register
    {
        kHundredths,
        kSeconds,
        kMinutes,
        kHours,
        kDayOfWeek,
        kDayOfMonth,
        kMonth,
        kYear
    };

    static Byte      EncodeBcd       (int value);
    static int       DecodeBcd       (Byte value);
    static int       GetPatternBit   (int index);
    static HostTime  DecodeRegisters (const Registers & registers);
    static uint64_t  PackTime        (const HostTime & time);
    static HostTime  UnpackTime      (uint64_t packed);

    void      Lock           ();
    void      AccessLocked   (bool isRead, int bit);
    Byte      AccessUnlocked (bool isRead, int bit, Byte romByte);
    void      CaptureTime    ();
    void      CommitWrite    ();
    HostTime  ReadHostTime   ();

    TimeSource               m_timeSource;
    InputJournal           * m_inputJournal = nullptr;
    const HostInputGate    * m_inputGate    = nullptr;
    std::deque<uint64_t>     m_replayed;                 // journaled host times, packed, for a replay to read in order

    Registers   m_readBuffer    = {};
    Registers   m_writeBuffer   = {};
    int64_t     m_offsetSeconds = 0;
    int         m_bitIndex      = 0;
    int         m_writeCount    = 0;
    bool        m_unlocked      = false;
    bool        m_resetDisable  = false;
};