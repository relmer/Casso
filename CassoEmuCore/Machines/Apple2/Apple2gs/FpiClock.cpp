#include "Pch.h"

#include "Core/StateReader.h"
#include "Core/StateWriter.h"
#include "Machines/Apple2/Apple2gs/FpiClock.h"





////////////////////////////////////////////////////////////////////////////////
//
//  FpiClock::FpiClock
//
////////////////////////////////////////////////////////////////////////////////

FpiClock::FpiClock (
    const Word  * instructionStart,
    uint32_t      busHz,
    Byte          resetValue,
    RomQuery      isRom)
    : m_instructionStart (instructionStart),
      m_busHz            (busHz),
      m_resetValue       (resetValue),
      m_isRom            (std::move (isRom)),
      m_register         (resetValue)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  FpiClock::OnIoAccess
//
//  Counts an access to the slow side, watches the disk motors, and takes the
//  accesses to the speed register.
//
////////////////////////////////////////////////////////////////////////////////

bool FpiClock::OnIoAccess (Word address, bool isWrite, Byte value, Byte & outValue)
{
    bool  isRegister = address == kSpeedRegister;



    m_slowAccesses += IsOnFastSide (address) ? 0 : 1;

    WatchMotors (address);

    if (isRegister && isWrite)
    {
        m_register = value;
        m_motors  &= value;
    }
    else if (isRegister)
    {
        outValue = m_register;
    }

    return isRegister;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FpiClock::IsOnFastSide
//
//  Apple's manual lists the FPI's registers and the interrupt ROM as accesses
//  that don't slow the machine.
//
////////////////////////////////////////////////////////////////////////////////

bool FpiClock::IsOnFastSide (Word address)
{
    constexpr Word  kFirstRegister     = 0xC035;
    constexpr Word  kLastRegister      = 0xC037;
    constexpr Word  kFirstInterruptRom = 0xC071;
    constexpr Word  kLastInterruptRom  = 0xC07F;



    return (address >= kFirstRegister && address <= kLastRegister) || (address >= kFirstInterruptRom && address <= kLastInterruptRom);
}





////////////////////////////////////////////////////////////////////////////////
//
//  FpiClock::WatchMotors
//
//  Slot n's registers are the 16 addresses from $C080 plus $10 times n, with the
//  drive's motor turned off at 8 and on at 9.
//
////////////////////////////////////////////////////////////////////////////////

void FpiClock::WatchMotors (Word address)
{
    constexpr Word  kFirstSlotIo   = 0xC0C0;
    constexpr Word  kLastSlotIo    = 0xC0FF;
    constexpr int   kSlotShift     = 4;
    constexpr Word  kSwitchMask    = 0x0F;
    constexpr Word  kMotorOff      = 0x08;
    constexpr Word  kMotorOn       = 0x09;
    Byte            detector       = 0;



    if (address < kFirstSlotIo || address > kLastSlotIo)
    {
        return;
    }

    detector = (Byte) (1 << ((address - kFirstSlotIo) >> kSlotShift));

    switch (address & kSwitchMask)
    {
    case kMotorOn:  m_motors |= m_register & detector; break;
    case kMotorOff: m_motors &= (Byte) ~detector;      break;
    default:                                           break;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  FpiClock::Scale
//
//  The speed is the one in force after the instruction, so an instruction that
//  changes it runs at the new speed.
//
////////////////////////////////////////////////////////////////////////////////

Byte FpiClock::Scale (Byte cpuCycles)
{
    int       slow      = (std::min) (std::exchange (m_slowAccesses, 0), (int) cpuCycles);
    uint64_t  fast      = (uint64_t) (cpuCycles - slow);
    uint64_t  perSecond = (uint64_t) kFastHz * kRomUnits;
    uint64_t  machine   = 0;
    bool      isRom     = false;



    if (!IsFast())
    {
        m_sample.cycles     += cpuCycles;
        m_sample.slowCycles += cpuCycles;
        m_sample.reason      = GetSlowdownReason();

        return cpuCycles;
    }

    isRom        = m_instructionStart != nullptr && m_isRom != nullptr && m_isRom (*m_instructionStart);
    m_remainder += fast * (isRom ? kRomUnits : kRamUnits) * m_busHz;
    machine      = m_remainder / perSecond;
    m_remainder %= perSecond;

    m_sample.cycles += machine + slow;

    return (Byte) (machine + slow);
}





////////////////////////////////////////////////////////////////////////////////
//
//  FpiClock::Reset
//
////////////////////////////////////////////////////////////////////////////////

void FpiClock::Reset()
{
    m_register     = m_resetValue;
    m_motors       = 0;
    m_slowAccesses = 0;
    m_remainder    = 0;
    m_sample       = {};
}





////////////////////////////////////////////////////////////////////////////////
//
//  FpiClock::GetSlowdownReason
//
////////////////////////////////////////////////////////////////////////////////

SlowdownReason FpiClock::GetSlowdownReason() const
{
    if ((m_register & kFastBit) == 0)
    {
        return SlowdownReason::Off;
    }

    return (m_motors != 0) ? SlowdownReason::Disk : SlowdownReason::None;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FpiClock::SaveState
//
////////////////////////////////////////////////////////////////////////////////

HRESULT FpiClock::SaveState (StateWriter & writer) const
{
    writer.BeginSection (kStateTag, kStateVersion);

    writer.WriteByte   (m_register);
    writer.WriteByte   (m_motors);
    writer.WriteUInt32 ((uint32_t) m_slowAccesses);
    writer.WriteUInt64 (m_remainder);

    return writer.EndSection();
}





////////////////////////////////////////////////////////////////////////////////
//
//  FpiClock::LoadState
//
////////////////////////////////////////////////////////////////////////////////

HRESULT FpiClock::LoadState (StateReader & reader)
{
    HRESULT   hr       = S_OK;
    uint16_t  version  = 0;
    uint32_t  accesses = 0;



    hr = reader.BeginSection (kStateTag, kStateVersion, version);
    CHR (hr);

    reader.ReadByte   (m_register);
    reader.ReadByte   (m_motors);
    reader.ReadUInt32 (accesses);
    reader.ReadUInt64 (m_remainder);

    m_slowAccesses = (int) (std::min) (accesses, (uint32_t) UINT8_MAX);

    hr = reader.EndSection();

Error:
    return hr;
}
